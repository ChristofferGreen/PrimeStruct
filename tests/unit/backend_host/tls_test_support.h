// What the TLS tests share (test_tls.cpp, test_https.cpp): certificates made in memory when the tests run, an OpenSSL
// client, a listening socket made by the test (so no port is guessed) and a few file helpers.
#pragma once

#include "primec/ir/Ir.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/runtime/Vm.h"
#include "primec/runtime/VmHost.h"
#include "primec/support/Options.h"
#include "primec/support/ProgressBeat.h"
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <openssl/bn.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/pem.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

#include <arpa/inet.h>
#include <netdb.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <vector>

// The host side the programs are linked with (net_shim.cpp, tls_shim.cpp), called directly when the VM runs a server.
extern "C" {
int32_t net_listen(int32_t port, int32_t backlog, int32_t loopbackOnly);
int32_t net_port(int32_t socket);
int32_t net_accept(int32_t listener, int32_t timeoutMs);
int64_t net_recv(int32_t socket, uint8_t *buffer, uint64_t length, int32_t timeoutMs);
int64_t net_send(int32_t socket, uint8_t *data, uint64_t length, int32_t timeoutMs);
int32_t net_poll(uint8_t *interest, uint64_t length, int32_t timeoutMs);
int32_t net_close(int32_t fd);
int32_t net_connect(int32_t port, int32_t timeoutMs);
int32_t net_connect_host(uint8_t *host, uint64_t hostLength, int32_t port, int32_t timeoutMs);
void net_set_resolver_for_tests(
    int (*resolver)(const char *, const char *, const addrinfo *, addrinfo **));
int64_t net_wake_open();
int32_t net_wake(int32_t writer);
int32_t net_wake_drain(int32_t reader);
int32_t
tls_context_new(uint8_t *certificate, uint64_t certificateLength, uint8_t *key, uint64_t keyLength);
int32_t tls_context_replace(int32_t context,
                            uint8_t *certificate,
                            uint64_t certificateLength,
                            uint8_t *key,
                            uint64_t keyLength);
int32_t tls_context_free(int32_t context);
int32_t tls_begin(int32_t context, int32_t socket);
int32_t tls_handshake(int32_t connection, int32_t timeoutMs);
int32_t tls_accept(int32_t context, int32_t socket, int32_t timeoutMs);
int64_t tls_recv(int32_t connection, uint8_t *buffer, uint64_t length, int32_t timeoutMs);
int64_t tls_send(int32_t connection, uint8_t *data, uint64_t length, int32_t timeoutMs);
int32_t tls_pending(int32_t connection);
int32_t tls_socket(int32_t connection);
int32_t
tls_client_context_new(uint8_t *authorities, uint64_t authoritiesLength, int32_t systemRoots);
int32_t tls_connect(int32_t context,
                    int32_t socket,
                    uint8_t *serverName,
                    uint64_t serverNameLength,
                    int32_t timeoutMs);
int32_t tls_close(int32_t connection);
}

namespace tlstest {

using namespace primec;

inline void beat(const std::string &what) {
  primec::emitProgressBeat("tls test: " + what);
}

inline std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

// A file in this process's scratch folder (the same folder on every call).
inline std::string scratch(const std::string &name) {
  static const std::filesystem::path dir = primec::testing::testScratchDir("tls");
  return (dir / name).string();
}

inline std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// ---- certificates, made when the tests run ----

struct Credentials {
  std::string certificatePem;
  std::string keyPem;
  std::string fingerprint;
};

inline std::string pemOf(const std::function<int(BIO *)> &write) {
  BIO *bio = BIO_new(BIO_s_mem());
  write(bio);
  char *data = nullptr;
  const long length = BIO_get_mem_data(bio, &data);
  std::string text(data, static_cast<size_t>(length));
  BIO_free(bio);
  return text;
}

inline std::string hexOf(const unsigned char *bytes, unsigned int count) {
  static const char Digits[] = "0123456789abcdef";
  std::string text;
  for (unsigned int index = 0; index < count; ++index) {
    text += Digits[bytes[index] >> 4];
    text += Digits[bytes[index] & 15];
  }
  return text;
}

inline std::string fingerprintOf(X509 *certificate) {
  unsigned char digest[EVP_MAX_MD_SIZE];
  unsigned int length = 0;
  X509_digest(certificate, EVP_sha256(), digest, &length);
  return hexOf(digest, length);
}

// A self-signed ECDSA P-256 certificate for `name`, valid from yesterday for two days, with a random serial number.
// `alternativeNames` (an OpenSSL subjectAltName list such as "DNS:localhost") adds the names a verifying client checks.
inline Credentials makeCredentials(const char *name, const char *alternativeNames = nullptr) {
  EVP_PKEY *key = EVP_EC_gen("P-256");
  REQUIRE(key != nullptr);
  X509 *certificate = X509_new();
  REQUIRE(certificate != nullptr);
  X509_set_version(certificate, 2);
  unsigned char serial[16];
  RAND_bytes(serial, sizeof(serial));
  serial[0] &= 0x7f;
  BIGNUM *number = BN_bin2bn(serial, sizeof(serial), nullptr);
  BN_to_ASN1_INTEGER(number, X509_get_serialNumber(certificate));
  BN_free(number);
  // Both dates from one clock reading: two readings can fall in different seconds, and then the certificate is not
  // exactly two days long (test_acme.cpp checks that it is).
  time_t now = std::time(nullptr);
  X509_time_adj_ex(X509_getm_notBefore(certificate), -1, 0, &now);
  X509_time_adj_ex(X509_getm_notAfter(certificate), 1, 0, &now);
  X509_NAME *subject = X509_get_subject_name(certificate);
  X509_NAME_add_entry_by_txt(
      subject, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>(name), -1, -1, 0);
  X509_set_issuer_name(certificate, subject);
  X509_set_pubkey(certificate, key);
  if (alternativeNames != nullptr) {
    X509V3_CTX extensionContext;
    X509V3_set_ctx_nodb(&extensionContext);
    X509V3_set_ctx(&extensionContext, certificate, certificate, nullptr, nullptr, 0);
    X509_EXTENSION *names =
        X509V3_EXT_conf_nid(nullptr, &extensionContext, NID_subject_alt_name, alternativeNames);
    REQUIRE(names != nullptr);
    X509_add_ext(certificate, names, -1);
    X509_EXTENSION_free(names);
  }
  REQUIRE(X509_sign(certificate, key, EVP_sha256()) > 0);
  Credentials credentials;
  credentials.certificatePem =
      pemOf([&](BIO *bio) { return PEM_write_bio_X509(bio, certificate); });
  credentials.keyPem = pemOf([&](BIO *bio) {
    return PEM_write_bio_PrivateKey(bio, key, nullptr, nullptr, 0, nullptr, nullptr);
  });
  credentials.fingerprint = fingerprintOf(certificate);
  X509_free(certificate);
  EVP_PKEY_free(key);
  return credentials;
}

inline const Credentials &first() {
  static const Credentials credentials = makeCredentials("primestruct first");
  return credentials;
}

inline const Credentials &second() {
  static const Credentials credentials = makeCredentials("primestruct second");
  return credentials;
}

// ---- the client ----

// One TLS client connection. Every step reports what went wrong as text instead of throwing, so a test shows it.
class Client {
public:
  Client() {
    signal(SIGPIPE, SIG_IGN);
  }
  Client(const Client &) = delete;
  Client &operator=(const Client &) = delete;
  ~Client() {
    close();
  }

  // A TCP connection to 127.0.0.1:`port`; later reads and writes give up after 30 s (a hang guard, not a measure).
  bool connectTcp(int port) {
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) {
      error_ = "socket failed";
      return false;
    }
    timeval limit = {};
    limit.tv_sec = 30;
    setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
    setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd_, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0) {
      error_ = std::string("connect failed: ") + strerror(errno);
      return false;
    }
    return true;
  }

  // TLS over the connected socket; offers ALPN http/1.1 and no older version than 1.2. The certificate is not checked
  // (the tests compare fingerprints instead).
  bool handshake() {
    context_ = SSL_CTX_new(TLS_client_method());
    SSL_CTX_set_min_proto_version(context_, TLS1_2_VERSION);
    static const unsigned char Offered[] = {8, 'h', 't', 't', 'p', '/', '1', '.', '1'};
    SSL_CTX_set_alpn_protos(context_, Offered, sizeof(Offered));
    ssl_ = SSL_new(context_);
    SSL_set_fd(ssl_, fd_);
    ERR_clear_error();
    if (SSL_connect(ssl_) != 1) {
      error_ = "SSL_connect failed: " + lastOpenSslError();
      return false;
    }
    return true;
  }

  bool write(const std::string &bytes) {
    size_t sent = 0;
    while (sent < bytes.size()) {
      const int count = SSL_write(ssl_, bytes.data() + sent, static_cast<int>(bytes.size() - sent));
      if (count <= 0) {
        error_ = "SSL_write failed: " + lastOpenSslError();
        return false;
      }
      sent += static_cast<size_t>(count);
    }
    return true;
  }

  // Exactly `count` bytes, or fewer when the server closed first (the error says so).
  std::string read(size_t count) {
    std::string bytes(count, '\0');
    size_t got = 0;
    while (got < count) {
      const int result = SSL_read(ssl_, bytes.data() + got, static_cast<int>(count - got));
      if (result <= 0) {
        error_ = "SSL_read failed after " + std::to_string(got) + " bytes: " + lastOpenSslError();
        break;
      }
      got += static_cast<size_t>(result);
    }
    bytes.resize(got);
    return bytes;
  }

  // Sends `bytes` on the plain socket, without TLS.
  bool writePlain(const std::string &bytes) {
    return ::send(fd_, bytes.data(), bytes.size(), 0) == static_cast<ssize_t>(bytes.size());
  }

  // Reads the plain socket until the server closes it; returns how many bytes came, or -1 when it did not close in 30 s.
  long readPlainUntilClosed() {
    long total = 0;
    char buffer[512];
    for (;;) {
      const ssize_t count = ::recv(fd_, buffer, sizeof(buffer), 0);
      if (count == 0) {
        return total;
      }
      if (count < 0) {
        return errno == ECONNRESET ? total : -1;
      }
      total += count;
    }
  }

  // One HTTP response from the TLS connection: the head and as many body bytes as its Content-Length says. Bytes that
  // follow stay for the next call. An empty string (and `error()`) when the server closed first.
  std::string readResponse() {
    for (;;) {
      const size_t headEnd = inbox_.find("\r\n\r\n");
      if (headEnd != std::string::npos) {
        const size_t bodyStart = headEnd + 4;
        const size_t length = contentLengthOf(inbox_.substr(0, headEnd));
        if (inbox_.size() >= bodyStart + length) {
          std::string response = inbox_.substr(0, bodyStart + length);
          inbox_.erase(0, bodyStart + length);
          return response;
        }
      }
      char buffer[8192];
      const int count = SSL_read(ssl_, buffer, sizeof(buffer));
      if (count <= 0) {
        error_ = "SSL_read failed with " + std::to_string(inbox_.size()) +
                 " response bytes: " + lastOpenSslError();
        return "";
      }
      inbox_.append(buffer, static_cast<size_t>(count));
    }
  }

  // Sends `request` and reads its response.
  std::string request(const std::string &request) {
    if (!write(request)) {
      return "";
    }
    return readResponse();
  }

  // Reads the plain socket until the server closes it and returns everything that came.
  std::string readPlainAll() {
    std::string text;
    char buffer[512];
    for (;;) {
      const ssize_t count = ::recv(fd_, buffer, sizeof(buffer), 0);
      if (count <= 0) {
        return text;
      }
      text.append(buffer, static_cast<size_t>(count));
    }
  }

  std::string fingerprint() const {
    X509 *certificate = SSL_get1_peer_certificate(ssl_);
    if (certificate == nullptr) {
      return "";
    }
    const std::string text = fingerprintOf(certificate);
    X509_free(certificate);
    return text;
  }

  std::string protocol() const {
    const unsigned char *selected = nullptr;
    unsigned int length = 0;
    SSL_get0_alpn_selected(ssl_, &selected, &length);
    return selected == nullptr ? "" : std::string(reinterpret_cast<const char *>(selected), length);
  }

  int version() const {
    return SSL_version(ssl_);
  }

  void close() {
    if (ssl_ != nullptr) {
      SSL_free(ssl_);
      ssl_ = nullptr;
    }
    if (context_ != nullptr) {
      SSL_CTX_free(context_);
      context_ = nullptr;
    }
    if (fd_ >= 0) {
      ::close(fd_);
      fd_ = -1;
    }
  }

  const std::string &error() const {
    return error_;
  }

private:
  // The Content-Length of a response head, 0 when it has none.
  static size_t contentLengthOf(const std::string &head) {
    const std::string name = "\r\nContent-Length: ";
    const size_t at = head.find(name);
    return at == std::string::npos ? 0 : static_cast<size_t>(std::strtoull(head.c_str() + at + name.size(), nullptr, 10));
  }

  static std::string lastOpenSslError() {
    const unsigned long code = ERR_get_error();
    char text[256] = "no OpenSSL error (the peer closed or timed out)";
    if (code != 0) {
      ERR_error_string_n(code, text, sizeof(text));
    }
    return text;
  }

  int fd_ = -1;
  SSL_CTX *context_ = nullptr;
  SSL *ssl_ = nullptr;
  std::string error_;
  std::string inbox_;
};

// ---- the server: the fixture on the VM or as an optexe program ----

enum class Backend { Vm, Optexe };

struct Listener {
  int fd = -1;
  int port = 0;
  int error = 0;

  Listener() {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
      error = errno;
      return;
    }
    sockaddr_in address = {};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t length = sizeof(address);
    if (bind(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address)) != 0 ||
        listen(fd, 16) != 0 ||
        getsockname(fd, reinterpret_cast<sockaddr *>(&address), &length) != 0) {
      error = errno;
      ::close(fd);
      fd = -1;
      return;
    }
    port = ntohs(address.sin_port);
  }

  Listener(const Listener &) = delete;
  Listener &operator=(const Listener &) = delete;
  ~Listener() {
    if (fd >= 0) {
      ::close(fd);
    }
  }
};

// ---- the VM's host functions: the real shims, and enough of /std/os for a server ----

using Environment = std::map<std::string, std::string>;

constexpr IrHostValueKind I32 = IrHostValueKind::I32;
constexpr IrHostValueKind I64 = IrHostValueKind::I64;
constexpr IrHostValueKind U64 = IrHostValueKind::U64;
constexpr IrHostValueKind Buffer = IrHostValueKind::BytePointer;

inline uint64_t slot(int64_t value) {
  return static_cast<uint64_t>(value);
}
inline int32_t i32Of(uint64_t argument) {
  return static_cast<int32_t>(argument);
}
inline uint8_t *bytesOf(uint64_t argument) {
  return reinterpret_cast<uint8_t *>(static_cast<uintptr_t>(argument));
}
inline std::string_view textOf(uint64_t argument) {
  return *reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(argument));
}

inline void bindHost(VmHostFunctions &hosts,
                     const std::string &name,
                     std::vector<IrHostValueKind> parameters,
                     IrHostValueKind returnKind,
                     std::function<uint64_t(const uint64_t *)> body) {
  VmHostBinding binding;
  binding.parameters = std::move(parameters);
  binding.returnKind = returnKind;
  binding.invoke = [body = std::move(body)](const uint64_t *args, uint64_t &result, std::string &) {
    result = body(args);
    return true;
  };
  hosts.bind(name, std::move(binding));
}

// What the test and the program running on the VM tell each other.
struct HostState {
  // Set by the test to stop a server that waits for `stopRequested()`.
  std::atomic<bool> stop{false};
  std::mutex mutex;
  std::condition_variable changed;
  // The ports `net_port` has reported, in order (a server announces its listeners through it).
  std::vector<int> ports;
  // What the program logged through /std/os `logLine`.
  std::string log;
};

// The host functions a program that uses /std/net, /std/net/tls and /std/os calls, bound to the real shims, with
// `envOr` answered from `environment`. The two that matter to a test are `ps_os_stop_requested` (state.stop) and
// `net_port` (state.ports). `environment` and `state` must outlive the hosts.
inline VmHostFunctions makeHosts(const Environment &environment, HostState &state) {
  VmHostFunctions hosts;
  bindHost(hosts, "net_listen", {I32, I32, I32}, I32, [](const uint64_t *a) {
    return slot(net_listen(i32Of(a[0]), i32Of(a[1]), i32Of(a[2])));
  });
  bindHost(hosts, "net_port", {I32}, I32, [&state](const uint64_t *a) {
    const int32_t port = net_port(i32Of(a[0]));
    {
      std::lock_guard<std::mutex> lock(state.mutex);
      state.ports.push_back(port);
    }
    state.changed.notify_all();
    return slot(port);
  });
  bindHost(hosts, "net_accept", {I32, I32}, I32, [](const uint64_t *a) {
    return slot(net_accept(i32Of(a[0]), i32Of(a[1])));
  });
  bindHost(hosts, "net_recv", {I32, Buffer, U64, I32}, I64, [](const uint64_t *a) {
    return slot(net_recv(i32Of(a[0]), bytesOf(a[1]), a[2], i32Of(a[3])));
  });
  bindHost(hosts, "net_send", {I32, Buffer, U64, I32}, I64, [](const uint64_t *a) {
    return slot(net_send(i32Of(a[0]), bytesOf(a[1]), a[2], i32Of(a[3])));
  });
  bindHost(hosts, "net_poll", {Buffer, U64, I32}, I32, [](const uint64_t *a) {
    return slot(net_poll(bytesOf(a[0]), a[1], i32Of(a[2])));
  });
  bindHost(hosts, "net_close", {I32}, I32, [](const uint64_t *a) {
    return slot(net_close(i32Of(a[0])));
  });
  bindHost(hosts, "net_connect", {I32, I32}, I32, [](const uint64_t *a) {
    return slot(net_connect(i32Of(a[0]), i32Of(a[1])));
  });
  bindHost(hosts, "net_connect_host", {Buffer, U64, I32, I32}, I32, [](const uint64_t *a) {
    return slot(net_connect_host(bytesOf(a[0]), a[1], i32Of(a[2]), i32Of(a[3])));
  });
  bindHost(hosts, "net_wake_open", {}, I64, [](const uint64_t *) { return slot(net_wake_open()); });
  bindHost(hosts, "net_wake", {I32}, I32, [](const uint64_t *a) {
    return slot(net_wake(i32Of(a[0])));
  });
  bindHost(hosts, "net_wake_drain", {I32}, I32, [](const uint64_t *a) {
    return slot(net_wake_drain(i32Of(a[0])));
  });
  bindHost(hosts, "tls_context_new", {Buffer, U64, Buffer, U64}, I32, [](const uint64_t *a) {
    return slot(tls_context_new(bytesOf(a[0]), a[1], bytesOf(a[2]), a[3]));
  });
  bindHost(
      hosts, "tls_context_replace", {I32, Buffer, U64, Buffer, U64}, I32, [](const uint64_t *a) {
        return slot(tls_context_replace(i32Of(a[0]), bytesOf(a[1]), a[2], bytesOf(a[3]), a[4]));
      });
  bindHost(hosts, "tls_context_free", {I32}, I32, [](const uint64_t *a) {
    return slot(tls_context_free(i32Of(a[0])));
  });
  bindHost(hosts, "tls_begin", {I32, I32}, I32, [](const uint64_t *a) {
    return slot(tls_begin(i32Of(a[0]), i32Of(a[1])));
  });
  bindHost(hosts, "tls_handshake", {I32, I32}, I32, [](const uint64_t *a) {
    return slot(tls_handshake(i32Of(a[0]), i32Of(a[1])));
  });
  bindHost(hosts, "tls_accept", {I32, I32, I32}, I32, [](const uint64_t *a) {
    return slot(tls_accept(i32Of(a[0]), i32Of(a[1]), i32Of(a[2])));
  });
  bindHost(hosts, "tls_recv", {I32, Buffer, U64, I32}, I64, [](const uint64_t *a) {
    return slot(tls_recv(i32Of(a[0]), bytesOf(a[1]), a[2], i32Of(a[3])));
  });
  bindHost(hosts, "tls_send", {I32, Buffer, U64, I32}, I64, [](const uint64_t *a) {
    return slot(tls_send(i32Of(a[0]), bytesOf(a[1]), a[2], i32Of(a[3])));
  });
  bindHost(hosts, "tls_pending", {I32}, I32, [](const uint64_t *a) {
    return slot(tls_pending(i32Of(a[0])));
  });
  bindHost(hosts, "tls_socket", {I32}, I32, [](const uint64_t *a) {
    return slot(tls_socket(i32Of(a[0])));
  });
  bindHost(hosts, "tls_client_context_new", {Buffer, U64, I32}, I32, [](const uint64_t *a) {
    return slot(tls_client_context_new(bytesOf(a[0]), a[1], i32Of(a[2])));
  });
  bindHost(hosts, "tls_connect", {I32, I32, Buffer, U64, I32}, I32, [](const uint64_t *a) {
    return slot(tls_connect(i32Of(a[0]), i32Of(a[1]), bytesOf(a[2]), a[3], i32Of(a[4])));
  });
  bindHost(hosts, "tls_close", {I32}, I32, [](const uint64_t *a) {
    return slot(tls_close(i32Of(a[0])));
  });
  bindHost(hosts, "ps_os_monotonic_ms", {}, I64, [](const uint64_t *) {
    using namespace std::chrono;
    return slot(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
  });
  // The random source of session ids (`randomHex`): the bytes of a fresh random device each time.
  bindHost(hosts, "ps_os_random_bytes", {Buffer, U64}, I32, [](const uint64_t *a) {
    std::random_device device;
    uint8_t *bytes = bytesOf(a[0]);
    for (uint64_t index = 0; index < a[1]; ++index) {
      bytes[index] = static_cast<uint8_t>(device());
    }
    return slot(0);
  });
  bindHost(hosts, "ps_os_stop_requested", {}, IrHostValueKind::Bool, [&state](const uint64_t *) {
    return slot(state.stop.load() ? 1 : 0);
  });
  bindHost(hosts, "ps_os_stop_signal_fd", {}, I32, [](const uint64_t *) { return slot(-1); });
  bindHost(hosts, "ps_os_cpu_count", {}, I32, [](const uint64_t *) { return slot(2); });
  bindHost(hosts, "ps_os_block_stop_signals", {}, I32, [](const uint64_t *) { return slot(0); });
  bindHost(hosts, "ps_os_log_line", {IrHostValueKind::Text}, I32, [&state](const uint64_t *a) {
    std::lock_guard<std::mutex> lock(state.mutex);
    state.log += std::string(textOf(a[0])) + "\n";
    return slot(0);
  });
  bindHost(hosts, "ps_os_file_size", {IrHostValueKind::Text}, I64, [](const uint64_t *a) {
    std::error_code error;
    const auto size = std::filesystem::file_size(std::string(textOf(a[0])), error);
    return slot(error ? -100 - ENOENT : static_cast<int64_t>(size));
  });
  bindHost(
      hosts, "ps_os_read_file", {IrHostValueKind::Text, Buffer, U64}, I64, [](const uint64_t *a) {
        std::ifstream file(std::string(textOf(a[0])), std::ios::binary);
        file.read(reinterpret_cast<char *>(bytesOf(a[1])), static_cast<std::streamsize>(a[2]));
        return slot(static_cast<int64_t>(file.gcount()));
      });
  VmHostBinding envOr;
  envOr.parameters = {IrHostValueKind::Text, IrHostValueKind::Text};
  envOr.returnKind = IrHostValueKind::Text;
  envOr.invokeString = [&environment](const uint64_t *args, std::string &result, std::string &) {
    const auto found = environment.find(std::string(textOf(args[0])));
    result = found == environment.end() ? std::string(textOf(args[1])) : found->second;
    return true;
  };
  hosts.bind("ps_os_env_or", std::move(envOr));
  return hosts;
}

// `source` compiled for the VM with the stdlib; false and the message in `error` when it does not compile.
inline bool compileForVm(const std::string &source, IrModule &module, std::string &error) {
  Options options;
  options.emitKind = "vm";
  options.inputPath = source;
  options.entryPath = "/main";
  options.importPaths = {std::string(PRIMESTRUCT_SOURCE_DIR) + "/stdlib"};
  CompilePipelineOutput output;
  CompilePipelineErrorStage stage = CompilePipelineErrorStage::None;
  if (!runCompilePipeline(options, output, stage, error)) {
    return false;
  }
  IrPreparationFailure failure;
  const SemanticProgram *semanticProgram =
      output.hasSemanticProgram ? &output.semanticProgram : nullptr;
  if (!prepareIrModule(output.program,
                       semanticProgram,
                       options,
                       IrValidationTarget::Vm,
                       module,
                       failure,
                       &output.expandedSource)) {
    error = failure.message;
    return false;
  }
  return true;
}

// `source` built with optexe and the three shims (net, TLS, ACME), OpenSSL and /std/os (several seconds in a quiet gate; the web examples
// take minutes). Returns the executable's path; the test fails with the compiler's output when it does not build.
inline std::string buildWithTls(const std::string &source, const std::string &name) {
  const std::string exe = scratch(name);
  const std::string log = exe + ".log";
  const std::string sourceDir = PRIMESTRUCT_SOURCE_DIR;
  const std::string shims = sourceDir + "/stdlib/std/net/native/";
  const std::string openSslInclude = PRIMESTRUCT_OPENSSL_INCLUDE_DIR;
  const std::string openSslLibraries = PRIMESTRUCT_OPENSSL_LIBRARY_DIR;
  beat("building " + name + " with optexe");
  const std::string command =
      shellQuote(PRIMESTRUCT_PRIMEC_PATH) + " --emit=optexe " + shellQuote(source) + " -o " +
      shellQuote(exe) + " --link-arg " + shellQuote(shims + "net_shim.cpp") + " --link-arg " +
      shellQuote(shims + "tls_shim.cpp") + " --link-arg " + shellQuote(shims + "acme_shim.cpp") +
      " --link-arg " + shellQuote(sourceDir + "/stdlib/std/os/os_posix.cpp") +
      " --link-arg=" + shellQuote("-I" + openSslInclude) +
      " --link-arg=" + shellQuote("-L" + openSslLibraries) +
      " --link-arg=" + shellQuote("-Wl,-rpath," + openSslLibraries) +
      " --link-arg=-lssl --link-arg=-lcrypto > " + shellQuote(log) + " 2>&1";
  const int status = std::system(command.c_str());
  REQUIRE_MESSAGE(status == 0, readFile(log));
  return exe;
}

} // namespace tlstest
