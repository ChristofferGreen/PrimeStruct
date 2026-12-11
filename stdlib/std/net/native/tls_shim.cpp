// TLS for /std/net (stdlib/std/net/tls.prime), over OpenSSL 3: server connections from a certificate and key, and client
// connections that verify the server. Link it with net_shim.cpp into an
// --emit=optexe program with --link-arg, together with the OpenSSL headers and libraries (docs/spec/stdlib-reference.md,
// Network; scripts/dev/openssl3_flags.sh prints them). TLS 1.2 and 1.3 only, OpenSSL's default ciphers, ALPN http/1.1.
//
// A context and a connection are small positive i32 handles into tables guarded by a mutex, so a handle that was closed
// is answered with an error instead of reaching freed memory. Different threads may use different connections at once;
// one connection has one user at a time. The shim installs no signal handlers and never raises SIGPIPE: the socket BIO
// below sends with MSG_NOSIGNAL (or SO_NOSIGPIPE, set on every socket the shim makes).
#include "net_common.h"

#if !__has_include(<openssl/ssl.h>)
// Missing headers: pass -I<openssl@3 prefix>/include (scripts/dev/openssl3_flags.sh prints it).
#error "tls_shim.cpp: OpenSSL 3 headers not found (Homebrew: brew install openssl@3; Debian: libssl-dev)"
#endif

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>
#include <openssl/x509v3.h>

#if OPENSSL_VERSION_NUMBER < 0x30000000L
#error "tls_shim.cpp: the OpenSSL headers found are older than 3; point -I at openssl@3"
#endif

#include <arpa/inet.h>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <climits>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

using namespace netshim;
using Clock = std::chrono::steady_clock;

// ---- handles ----

// Handles are `generation << 16 | (slot + 1)`: positive, and a closed handle stays invalid even when its slot is reused.
template <class T> class HandleTable {
public:
  // The handle of `value`, or 0 when the table is full.
  int32_t add(std::shared_ptr<T> value) {
    std::lock_guard<std::mutex> lock(mutex_);
    size_t index = 0;
    while (index < slots_.size() && slots_[index].value != nullptr) {
      ++index;
    }
    if (index == slots_.size()) {
      if (slots_.size() >= MaxSlots) {
        return 0;
      }
      slots_.push_back(Slot{});
    }
    slots_[index].value = std::move(value);
    return static_cast<int32_t>((static_cast<uint32_t>(slots_[index].generation) << 16) |
                                static_cast<uint32_t>(index + 1));
  }

  std::shared_ptr<T> find(int32_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);
    Slot *slot = slotOf(handle);
    return slot == nullptr ? nullptr : slot->value;
  }

  std::shared_ptr<T> remove(int32_t handle) {
    std::lock_guard<std::mutex> lock(mutex_);
    Slot *slot = slotOf(handle);
    if (slot == nullptr) {
      return nullptr;
    }
    std::shared_ptr<T> value = std::move(slot->value);
    slot->value = nullptr;
    slot->generation =
        slot->generation >= MaxGeneration ? 1 : static_cast<uint16_t>(slot->generation + 1);
    return value;
  }

private:
  static constexpr size_t MaxSlots = 0xFFFF;
  static constexpr uint16_t MaxGeneration = 0x7FFF;
  struct Slot {
    std::shared_ptr<T> value;
    uint16_t generation = 1;
  };

  Slot *slotOf(int32_t handle) {
    if (handle <= 0) {
      return nullptr;
    }
    const uint32_t bits = static_cast<uint32_t>(handle);
    const size_t index = static_cast<size_t>(bits & 0xFFFF);
    if (index == 0 || index > slots_.size()) {
      return nullptr;
    }
    Slot &slot = slots_[index - 1];
    return slot.value != nullptr && slot.generation == static_cast<uint16_t>(bits >> 16) ? &slot
                                                                                         : nullptr;
  }

  std::mutex mutex_;
  std::vector<Slot> slots_;
};

struct SslContextDeleter {
  void operator()(SSL_CTX *context) const {
    SSL_CTX_free(context);
  }
};
using SslContext = std::shared_ptr<SSL_CTX>;

// A TLS context: the OpenSSL context new handshakes start from. Replacing the certificate builds a new OpenSSL context
// and swaps it in, so connections that are open keep the one they began with.
struct Context {
  std::mutex mutex;
  SslContext current;
};

struct Connection {
  SSL *ssl = nullptr;
  int fd = -1;
  bool established = false;
  bool failed = false;
  bool client = false;

  ~Connection() {
    if (ssl != nullptr) {
      SSL_free(ssl);
    }
  }
};

HandleTable<Context> &contexts() {
  static HandleTable<Context> table;
  return table;
}

HandleTable<Connection> &connections() {
  static HandleTable<Connection> table;
  return table;
}

// ---- a socket BIO that never raises SIGPIPE ----

int socketWrite(BIO *bio, const char *data, int length) {
  BIO_clear_retry_flags(bio);
  const int fd = static_cast<int>(reinterpret_cast<intptr_t>(BIO_get_data(bio)));
  const ssize_t count = send(fd, data, static_cast<size_t>(length), SendFlags);
  if (count < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
      BIO_set_retry_write(bio);
    }
    return -1;
  }
  return static_cast<int>(count);
}

int socketRead(BIO *bio, char *buffer, int length) {
  BIO_clear_retry_flags(bio);
  const int fd = static_cast<int>(reinterpret_cast<intptr_t>(BIO_get_data(bio)));
  const ssize_t count = recv(fd, buffer, static_cast<size_t>(length), 0);
  if (count == 0) {
    // End of input is not a failed system call: no stale errno may be read as one.
    errno = 0;
  }
  if (count < 0) {
    if (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR) {
      BIO_set_retry_read(bio);
    }
    return -1;
  }
  return static_cast<int>(count);
}

long socketControl(BIO *, int command, long, void *) {
  return command == BIO_CTRL_FLUSH ? 1 : 0;
}

int socketCreate(BIO *bio) {
  BIO_set_init(bio, 1);
  return 1;
}

BIO *newSocketBio(int fd) {
  static BIO_METHOD *method = [] {
    BIO_METHOD *created =
        BIO_meth_new(BIO_get_new_index() | BIO_TYPE_SOURCE_SINK, "primestruct socket");
    if (created != nullptr) {
      BIO_meth_set_write(created, socketWrite);
      BIO_meth_set_read(created, socketRead);
      BIO_meth_set_ctrl(created, socketControl);
      BIO_meth_set_create(created, socketCreate);
    }
    return created;
  }();
  if (method == nullptr) {
    return nullptr;
  }
  BIO *bio = BIO_new(method);
  if (bio != nullptr) {
    BIO_set_data(bio, reinterpret_cast<void *>(static_cast<intptr_t>(fd)));
  }
  return bio;
}

// ---- contexts ----

// Offers http/1.1 only; a client that asks for nothing we speak gets no ALPN answer and the connection goes on.
int selectProtocol(SSL *,
                   const unsigned char **out,
                   unsigned char *outLength,
                   const unsigned char *in,
                   unsigned int inLength,
                   void *) {
  static const unsigned char Offered[] = {8, 'h', 't', 't', 'p', '/', '1', '.', '1'};
  unsigned char *chosen = nullptr;
  if (SSL_select_next_proto(&chosen, outLength, Offered, sizeof(Offered), in, inLength) !=
      OPENSSL_NPN_NEGOTIATED) {
    return SSL_TLSEXT_ERR_NOACK;
  }
  *out = chosen;
  return SSL_TLSEXT_ERR_OK;
}

// A key that needs a password is refused: nothing prompts.
int noPassword(char *, int, int, void *) {
  return 0;
}

struct BioDeleter {
  void operator()(BIO *bio) const {
    BIO_free(bio);
  }
};
using BioPtr = std::unique_ptr<BIO, BioDeleter>;

// An OpenSSL context holding the certificate chain and key in PEM text, or null with the reason in `code`.
SslContext buildContext(const uint8_t *certificate,
                        uint64_t certificateLength,
                        const uint8_t *key,
                        uint64_t keyLength,
                        int32_t &code) {
  code = CertificateRejectedCode;
  if (certificate == nullptr || key == nullptr || certificateLength == 0 || keyLength == 0 ||
      certificateLength > INT_MAX || keyLength > INT_MAX) {
    return nullptr;
  }
  ERR_clear_error();
  SslContext context(SSL_CTX_new(TLS_server_method()), SslContextDeleter());
  if (context == nullptr) {
    code = -100 - ENOMEM;
    return nullptr;
  }
  SSL_CTX *raw = context.get();
  SSL_CTX_set_min_proto_version(raw, TLS1_2_VERSION);
  SSL_CTX_set_options(raw,
                      SSL_OP_CIPHER_SERVER_PREFERENCE | SSL_OP_NO_RENEGOTIATION |
                          SSL_OP_NO_COMPRESSION | SSL_OP_IGNORE_UNEXPECTED_EOF);
  SSL_CTX_set_mode(raw, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
  SSL_CTX_set_alpn_select_cb(raw, selectProtocol, nullptr);

  BioPtr certificateBio(BIO_new_mem_buf(certificate, static_cast<int>(certificateLength)));
  BioPtr keyBio(BIO_new_mem_buf(key, static_cast<int>(keyLength)));
  if (certificateBio == nullptr || keyBio == nullptr) {
    return nullptr;
  }
  X509 *leaf = PEM_read_bio_X509(certificateBio.get(), nullptr, noPassword, nullptr);
  if (leaf == nullptr) {
    return nullptr;
  }
  const bool leafUsed = SSL_CTX_use_certificate(raw, leaf) == 1;
  X509_free(leaf);
  if (!leafUsed) {
    return nullptr;
  }
  // The rest of the chain: intermediate certificates the client needs to build its path.
  for (;;) {
    X509 *extra = PEM_read_bio_X509(certificateBio.get(), nullptr, noPassword, nullptr);
    if (extra == nullptr) {
      break;
    }
    if (SSL_CTX_add_extra_chain_cert(raw, extra) != 1) {
      X509_free(extra);
      return nullptr;
    }
  }
  ERR_clear_error();
  EVP_PKEY *privateKey = PEM_read_bio_PrivateKey(keyBio.get(), nullptr, noPassword, nullptr);
  if (privateKey == nullptr) {
    return nullptr;
  }
  const bool keyUsed = SSL_CTX_use_PrivateKey(raw, privateKey) == 1;
  EVP_PKEY_free(privateKey);
  if (!keyUsed || SSL_CTX_check_private_key(raw) != 1) {
    return nullptr;
  }
  ERR_clear_error();
  code = 0;
  return context;
}

// A client context that verifies the server: the system trust store when `systemRoots`, plus every certificate of the
// PEM text (extra CAs, for a test server or a private one), or null with the reason in `code`.
SslContext buildClientContext(const uint8_t *authorities,
                              uint64_t authoritiesLength,
                              bool systemRoots,
                              int32_t &code) {
  code = CertificateRejectedCode;
  if (authoritiesLength > INT_MAX || (authoritiesLength > 0 && authorities == nullptr)) {
    return nullptr;
  }
  ERR_clear_error();
  SslContext context(SSL_CTX_new(TLS_client_method()), SslContextDeleter());
  if (context == nullptr) {
    code = -100 - ENOMEM;
    return nullptr;
  }
  SSL_CTX *raw = context.get();
  SSL_CTX_set_min_proto_version(raw, TLS1_2_VERSION);
  SSL_CTX_set_options(
      raw, SSL_OP_NO_RENEGOTIATION | SSL_OP_NO_COMPRESSION | SSL_OP_IGNORE_UNEXPECTED_EOF);
  SSL_CTX_set_mode(raw, SSL_MODE_ENABLE_PARTIAL_WRITE | SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER);
  SSL_CTX_set_verify(raw, SSL_VERIFY_PEER, nullptr);
  static const unsigned char Offered[] = {8, 'h', 't', 't', 'p', '/', '1', '.', '1'};
  SSL_CTX_set_alpn_protos(raw, Offered, sizeof(Offered));
  if (systemRoots && SSL_CTX_set_default_verify_paths(raw) != 1) {
    ERR_clear_error();
  }
  if (authoritiesLength > 0) {
    BioPtr bio(BIO_new_mem_buf(authorities, static_cast<int>(authoritiesLength)));
    if (bio == nullptr) {
      return nullptr;
    }
    X509_STORE *store = SSL_CTX_get_cert_store(raw);
    int added = 0;
    for (;;) {
      X509 *authority = PEM_read_bio_X509(bio.get(), nullptr, noPassword, nullptr);
      if (authority == nullptr) {
        break;
      }
      const bool stored = X509_STORE_add_cert(store, authority) == 1;
      X509_free(authority);
      if (!stored) {
        return nullptr;
      }
      ++added;
    }
    if (added == 0) {
      return nullptr;
    }
  }
  ERR_clear_error();
  code = 0;
  return context;
}

// ---- waiting with a deadline ----

// The end of a call's time: a negative timeout never ends.
class Deadline {
public:
  explicit Deadline(int32_t timeoutMs)
      : forever_(timeoutMs < 0),
        end_(Clock::now() + std::chrono::milliseconds(timeoutMs < 0 ? 0 : timeoutMs)) {
  }

  // Milliseconds left for poll: -1 for forever, else rounded up so a nonzero remainder never becomes 0.
  int32_t remainingMs() const {
    if (forever_) {
      return -1;
    }
    const auto left =
        std::chrono::duration_cast<std::chrono::microseconds>(end_ - Clock::now()).count();
    return left <= 0 ? 0 : static_cast<int32_t>(std::min<int64_t>((left + 999) / 1000, INT32_MAX));
  }

private:
  bool forever_;
  Clock::time_point end_;
};

// What a failed OpenSSL call means for the caller: try again once the descriptor is ready for `events`, or the code to
// return.
struct Outcome {
  bool retry = false;
  short events = 0;
  int32_t code = 0;
};

Outcome outcomeOf(SSL *ssl, int result, bool handshake) {
  const int error = SSL_get_error(ssl, result);
  Outcome outcome;
  switch (error) {
  case SSL_ERROR_WANT_READ:
    outcome.retry = true;
    outcome.events = POLLIN;
    break;
  case SSL_ERROR_WANT_WRITE:
    outcome.retry = true;
    outcome.events = POLLOUT;
    break;
  case SSL_ERROR_ZERO_RETURN:
    outcome.code = ClosedCode;
    break;
  case SSL_ERROR_SYSCALL:
    outcome.code = errno == 0 ? ClosedCode : codeOf(errno);
    break;
  default: {
    // A peer that closed without finishing the handshake is a closed connection; one that spoke wrongly is a failure.
    const unsigned long last = ERR_peek_last_error();
    const bool endOfInput = ERR_GET_REASON(last) == SSL_R_UNEXPECTED_EOF_WHILE_READING;
    outcome.code = endOfInput ? ClosedCode : (handshake ? HandshakeFailedCode : ClosedCode);
    break;
  }
  }
  ERR_clear_error();
  return outcome;
}

// Runs `attempt` (an OpenSSL call that returns > 0 on success) until it succeeds, waiting on the descriptor when
// OpenSSL asks to, within `deadline`. Returns what the successful attempt returned, or a negative code.
template <class Attempt>
int64_t
runWithin(Connection &connection, const Deadline &deadline, bool handshake, Attempt attempt) {
  for (;;) {
    ERR_clear_error();
    const int result = attempt();
    if (result > 0) {
      return result;
    }
    const Outcome outcome = outcomeOf(connection.ssl, result, handshake);
    if (!outcome.retry) {
      return outcome.code;
    }
    const int32_t waited = waitFor(connection.fd, outcome.events, deadline.remainingMs());
    if (waited != 0) {
      return waited;
    }
  }
}

int32_t invalidHandle() {
  return -100 - EBADF;
}

// Starts a connection on `socket`. A client (`serverName` given) asks for that name in the hello and checks the
// certificate against it; a server waits for the hello.
int32_t
beginConnection(int32_t contextHandle, int32_t socket, const std::string *serverName = nullptr) {
  const std::shared_ptr<Context> context = contexts().find(contextHandle);
  if (context == nullptr || socket < 0) {
    return invalidHandle();
  }
  SslContext current;
  {
    std::lock_guard<std::mutex> lock(context->mutex);
    current = context->current;
  }
  ERR_clear_error();
  auto connection = std::make_shared<Connection>();
  connection->ssl = SSL_new(current.get());
  if (connection->ssl == nullptr) {
    return -100 - ENOMEM;
  }
  BIO *bio = newSocketBio(socket);
  if (bio == nullptr) {
    return -100 - ENOMEM;
  }
  SSL_set_bio(connection->ssl, bio, bio);
  if (serverName != nullptr) {
    connection->client = true;
    unsigned char address[sizeof(in6_addr)];
    const bool isAddress = inet_pton(AF_INET, serverName->c_str(), address) == 1 ||
                           inet_pton(AF_INET6, serverName->c_str(), address) == 1;
    // An address is checked against the certificate's IP entries and sent without SNI (RFC 6066 allows names only).
    const bool named = isAddress ? X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(connection->ssl),
                                                                 serverName->c_str()) == 1
                                 : SSL_set1_host(connection->ssl, serverName->c_str()) == 1;
    if (!named ||
        (!isAddress && SSL_set_tlsext_host_name(connection->ssl, serverName->c_str()) != 1)) {
      ERR_clear_error();
      return CertificateRejectedCode;
    }
    SSL_set_connect_state(connection->ssl);
  } else {
    SSL_set_accept_state(connection->ssl);
  }
  connection->fd = socket;
  noSigPipe(socket);
  fcntl(socket, F_SETFL, fcntl(socket, F_GETFL, 0) | O_NONBLOCK);
  const int32_t handle = connections().add(connection);
  return handle != 0 ? handle : -100 - EMFILE;
}

// A handshake that failed on a client: when the cause was the server's certificate, say so, and whether the name or the
// chain was at fault.
int32_t clientFailureCode(const Connection &connection, int32_t code) {
  if (code != HandshakeFailedCode) {
    return code;
  }
  const long verified = SSL_get_verify_result(connection.ssl);
  if (verified == X509_V_OK) {
    return code;
  }
  return verified == X509_V_ERR_HOSTNAME_MISMATCH || verified == X509_V_ERR_IP_ADDRESS_MISMATCH
             ? HostnameMismatchCode
             : CertificateUntrustedCode;
}

int32_t handshakeConnection(Connection &connection, int32_t timeoutMs) {
  if (connection.established) {
    return 0;
  }
  if (connection.failed) {
    return HandshakeFailedCode;
  }
  const Deadline deadline(timeoutMs);
  const int64_t result = runWithin(
      connection, deadline, true, [&connection] { return SSL_do_handshake(connection.ssl); });
  if (result > 0) {
    connection.established = true;
    return 0;
  }
  // A timeout leaves the handshake where it stood, so the caller may call again; any other result ends it.
  if (result != TimeoutCode && result != InterruptedCode) {
    connection.failed = true;
    if (connection.client) {
      return clientFailureCode(connection, static_cast<int32_t>(result));
    }
  }
  return static_cast<int32_t>(result);
}

// A connection that has done its handshake, or the failure with the socket handed back to the caller.
int32_t finishAtOnce(int32_t handle, int32_t timeoutMs) {
  if (handle < 0) {
    return handle;
  }
  const std::shared_ptr<Connection> connection = connections().find(handle);
  const int32_t result = handshakeConnection(*connection, timeoutMs);
  if (result != 0) {
    // Give the socket back: the caller still owns it and its state is whatever the handshake left.
    connection->fd = -1;
    connections().remove(handle);
    return result;
  }
  return handle;
}

} // namespace

extern "C" {

// A context from a PEM certificate chain (the certificate first) and a PEM private key without a password, given as
// bytes. Returns the context handle (> 0), or CertificateRejectedCode (-6) or another negative code.
int32_t tls_context_new(uint8_t *certificate,
                        uint64_t certificateLength,
                        uint8_t *key,
                        uint64_t keyLength) {
  int32_t code = 0;
  SslContext built = buildContext(certificate, certificateLength, key, keyLength, code);
  if (built == nullptr) {
    return code;
  }
  auto context = std::make_shared<Context>();
  context->current = std::move(built);
  const int32_t handle = contexts().add(context);
  return handle != 0 ? handle : -100 - EMFILE;
}

// Replaces the certificate and key of a context. Handshakes that begin later use the new ones; connections that are
// open keep theirs. A rejected pair leaves the context as it was.
int32_t tls_context_replace(int32_t handle,
                            uint8_t *certificate,
                            uint64_t certificateLength,
                            uint8_t *key,
                            uint64_t keyLength) {
  const std::shared_ptr<Context> context = contexts().find(handle);
  if (context == nullptr) {
    return invalidHandle();
  }
  int32_t code = 0;
  SslContext built = buildContext(certificate, certificateLength, key, keyLength, code);
  if (built == nullptr) {
    return code;
  }
  std::lock_guard<std::mutex> lock(context->mutex);
  context->current = std::move(built);
  return 0;
}

int32_t tls_context_free(int32_t handle) {
  return contexts().remove(handle) == nullptr ? invalidHandle() : 0;
}

// Starts TLS on an accepted socket without reading or writing: the connection owns the socket from now on (tls_close
// closes it) and sets it to non-blocking. Returns the connection handle or a negative code.
int32_t tls_begin(int32_t context, int32_t socket) {
  return beginConnection(context, socket);
}

// Runs the server handshake for at most `timeoutMs` (negative waits forever). Returns 0 when the connection is
// established, TimeoutCode when the peer has not finished yet (call again once the socket is readable: nothing is lost),
// HandshakeFailedCode when the handshake failed, ClosedCode when the peer went away, or another negative code. After a
// failure only tls_close is useful.
int32_t tls_handshake(int32_t handle, int32_t timeoutMs) {
  const std::shared_ptr<Connection> connection = connections().find(handle);
  return connection == nullptr ? invalidHandle() : handshakeConnection(*connection, timeoutMs);
}

// tls_begin and tls_handshake in one call. On success the connection owns the socket; on any failure the socket is
// still the caller's (and the connection is gone), so the caller closes it.
int32_t tls_accept(int32_t context, int32_t socket, int32_t timeoutMs) {
  return finishAtOnce(beginConnection(context, socket), timeoutMs);
}

// A client context from PEM text holding extra certificate authorities (empty for none), and the system trust store
// when `systemRoots` is nonzero. Returns the context handle (> 0), or CertificateRejectedCode when the text holds no
// certificate or is not PEM.
int32_t
tls_client_context_new(uint8_t *authorities, uint64_t authoritiesLength, int32_t systemRoots) {
  int32_t code = 0;
  SslContext built = buildClientContext(authorities, authoritiesLength, systemRoots != 0, code);
  if (built == nullptr) {
    return code;
  }
  auto context = std::make_shared<Context>();
  context->current = std::move(built);
  const int32_t handle = contexts().add(context);
  return handle != 0 ? handle : -100 - EMFILE;
}

// The client handshake on a connected socket, asking for `serverName` (a DNS name, or an IP address literal) and
// verifying the server's certificate against the context and that name. On success the connection owns the socket; on
// any failure the socket is still the caller's. Failures: CertificateUntrustedCode, HostnameMismatchCode,
// HandshakeFailedCode, ClosedCode, TimeoutCode (the server did not finish in time) or another negative code.
int32_t tls_connect(int32_t context,
                    int32_t socket,
                    uint8_t *serverName,
                    uint64_t serverNameLength,
                    int32_t timeoutMs) {
  if (serverName == nullptr || serverNameLength == 0 || serverNameLength > 255) {
    return CertificateRejectedCode;
  }
  const std::string name(reinterpret_cast<const char *>(serverName),
                         static_cast<size_t>(serverNameLength));
  return finishAtOnce(beginConnection(context, socket, &name), timeoutMs);
}

int64_t tls_recv(int32_t handle, uint8_t *buffer, uint64_t length, int32_t timeoutMs) {
  const std::shared_ptr<Connection> connection = connections().find(handle);
  if (connection == nullptr || !connection->established) {
    return invalidHandle();
  }
  if (length == 0) {
    return 0;
  }
  const int count = static_cast<int>(std::min<uint64_t>(length, INT_MAX));
  const Deadline deadline(timeoutMs);
  const int64_t result = runWithin(
      *connection, deadline, false, [&] { return SSL_read(connection->ssl, buffer, count); });
  // An orderly close (close_notify) reads as end of input, like a plain socket.
  return result == ClosedCode && SSL_get_shutdown(connection->ssl) != 0 ? 0 : result;
}

int64_t tls_send(int32_t handle, uint8_t *data, uint64_t length, int32_t timeoutMs) {
  const std::shared_ptr<Connection> connection = connections().find(handle);
  if (connection == nullptr || !connection->established) {
    return invalidHandle();
  }
  const Deadline deadline(timeoutMs);
  uint64_t sent = 0;
  while (sent < length) {
    const int count = static_cast<int>(std::min<uint64_t>(length - sent, INT_MAX));
    const int64_t result = runWithin(*connection, deadline, false, [&] {
      return SSL_write(connection->ssl, data + sent, count);
    });
    if (result < 0) {
      const bool stoppedEarly = result == TimeoutCode || result == InterruptedCode;
      return sent > 0 && stoppedEarly ? static_cast<int64_t>(sent) : result;
    }
    sent += static_cast<uint64_t>(result);
  }
  return static_cast<int64_t>(sent);
}

// 1 when tls_recv may return data without waiting for the socket, else 0. poll() on the socket does not see bytes OpenSSL
// has already read: a connection with data pending is readable even when its socket is not. (A partial record still
// waits for the rest.)
int32_t tls_pending(int32_t handle) {
  const std::shared_ptr<Connection> connection = connections().find(handle);
  if (connection == nullptr) {
    return invalidHandle();
  }
  return connection->established && SSL_has_pending(connection->ssl) ? 1 : 0;
}

// The descriptor under a connection, to watch with net_poll. Do not read, write or close it.
int32_t tls_socket(int32_t handle) {
  const std::shared_ptr<Connection> connection = connections().find(handle);
  return connection == nullptr ? invalidHandle() : connection->fd;
}

// Tells the peer the connection is ending (close_notify, without waiting for its answer) and closes the socket.
int32_t tls_close(int32_t handle) {
  const std::shared_ptr<Connection> connection = connections().remove(handle);
  if (connection == nullptr) {
    return invalidHandle();
  }
  if (connection->established && !connection->failed) {
    ERR_clear_error();
    SSL_shutdown(connection->ssl);
    ERR_clear_error();
  }
  const int fd = connection->fd;
  connection->fd = -1;
  return fd >= 0 && close(fd) != 0 ? codeOf(errno) : 0;
}
}
