// Server-side TLS of /std/net (docs/spec/stdlib-reference.md, Network): tests/fixtures/host_calls/tls_server.prime runs
// as the server, on the VM with the real shims bound as its host functions and as an optexe program linked with them,
// and this file is the client, over OpenSSL. Certificates are made here, in memory, when the tests run.
//
// Nothing waits for a time to pass. The test makes the listening socket (so no port is guessed), the server and the
// client take turns by the bytes they exchange, and every wait in either has a 30 s timeout that only guards against a
// hang. This binary exists only where OpenSSL 3 was found at configure time (scripts/openssl3_flags.sh); elsewhere
// ctest reports the TLS entry as skipped with the reason.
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

#include <arpa/inet.h>
#include <netinet/in.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

extern char **environ;

// The host side the programs are linked with, called directly when the VM runs the server.
extern "C" {
int32_t net_accept(int32_t listener, int32_t timeoutMs);
int32_t net_close(int32_t fd);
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
int32_t tls_close(int32_t connection);
}

using namespace primec;

TEST_SUITE_BEGIN("primestruct.backend.tls");

namespace {

const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Fixture = SourceDir + "/tests/fixtures/host_calls/tls_server.prime";

void beat(const std::string &what) {
  primec::emitProgressBeat("tls test: " + what);
}

std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

// A file in this process's scratch folder (the same folder on every call).
std::string scratch(const std::string &name) {
  static const std::filesystem::path dir = primec::testing::testScratchDir("tls");
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

// ---- certificates, made when the tests run ----

struct Credentials {
  std::string certificatePem;
  std::string keyPem;
  std::string fingerprint;
};

std::string pemOf(const std::function<int(BIO *)> &write) {
  BIO *bio = BIO_new(BIO_s_mem());
  write(bio);
  char *data = nullptr;
  const long length = BIO_get_mem_data(bio, &data);
  std::string text(data, static_cast<size_t>(length));
  BIO_free(bio);
  return text;
}

std::string hexOf(const unsigned char *bytes, unsigned int count) {
  static const char Digits[] = "0123456789abcdef";
  std::string text;
  for (unsigned int index = 0; index < count; ++index) {
    text += Digits[bytes[index] >> 4];
    text += Digits[bytes[index] & 15];
  }
  return text;
}

std::string fingerprintOf(X509 *certificate) {
  unsigned char digest[EVP_MAX_MD_SIZE];
  unsigned int length = 0;
  X509_digest(certificate, EVP_sha256(), digest, &length);
  return hexOf(digest, length);
}

// A self-signed ECDSA P-256 certificate for `name`, valid from yesterday for two days, with a random serial number.
Credentials makeCredentials(const char *name) {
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
  X509_gmtime_adj(X509_getm_notBefore(certificate), -86400);
  X509_gmtime_adj(X509_getm_notAfter(certificate), 86400);
  X509_NAME *subject = X509_get_subject_name(certificate);
  X509_NAME_add_entry_by_txt(
      subject, "CN", MBSTRING_ASC, reinterpret_cast<const unsigned char *>(name), -1, -1, 0);
  X509_set_issuer_name(certificate, subject);
  X509_set_pubkey(certificate, key);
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

const Credentials &first() {
  static const Credentials credentials = makeCredentials("primestruct first");
  return credentials;
}

const Credentials &second() {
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

using Environment = std::map<std::string, std::string>;

Environment serverEnvironment(const std::string &mode, int listener) {
  const std::string certificateFile = scratch("first.crt.pem");
  const std::string keyFile = scratch("first.key.pem");
  return {{"TLS_MODE", mode},
          {"TLS_CERT_FILE", certificateFile},
          {"TLS_KEY_FILE", keyFile},
          {"TLS_LISTENER", std::to_string(listener)},
          {"TLS_CERT", first().certificatePem},
          {"TLS_KEY", first().keyPem},
          {"TLS_CERT2", second().certificatePem},
          {"TLS_KEY2", second().keyPem}};
}

constexpr IrHostValueKind I32 = IrHostValueKind::I32;
constexpr IrHostValueKind I64 = IrHostValueKind::I64;
constexpr IrHostValueKind U64 = IrHostValueKind::U64;
constexpr IrHostValueKind Buffer = IrHostValueKind::BytePointer;

uint64_t slot(int64_t value) {
  return static_cast<uint64_t>(value);
}
int32_t i32Of(uint64_t argument) {
  return static_cast<int32_t>(argument);
}
uint8_t *bytesOf(uint64_t argument) {
  return reinterpret_cast<uint8_t *>(static_cast<uintptr_t>(argument));
}

void bindHost(VmHostFunctions &hosts,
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

// The host functions the fixture calls: the real shims, and `envOr` over `environment`.
VmHostFunctions realHosts(const Environment &environment) {
  VmHostFunctions hosts;
  bindHost(hosts, "net_accept", {I32, I32}, I32, [](const uint64_t *a) {
    return slot(net_accept(i32Of(a[0]), i32Of(a[1])));
  });
  bindHost(hosts, "net_close", {I32}, I32, [](const uint64_t *a) {
    return slot(net_close(i32Of(a[0])));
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
  bindHost(hosts, "tls_close", {I32}, I32, [](const uint64_t *a) {
    return slot(tls_close(i32Of(a[0])));
  });
  bindHost(hosts, "ps_os_file_size", {IrHostValueKind::Text}, I64, [](const uint64_t *a) {
    const auto path = *reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(a[0]));
    std::error_code error;
    const auto size = std::filesystem::file_size(std::string(path), error);
    return slot(error ? -100 - ENOENT : static_cast<int64_t>(size));
  });
  bindHost(
      hosts, "ps_os_read_file", {IrHostValueKind::Text, Buffer, U64}, I64, [](const uint64_t *a) {
        const auto path = *reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(a[0]));
        std::ifstream file(std::string(path), std::ios::binary);
        file.read(reinterpret_cast<char *>(bytesOf(a[1])), static_cast<std::streamsize>(a[2]));
        return slot(static_cast<int64_t>(file.gcount()));
      });
  VmHostBinding envOr;
  envOr.parameters = {IrHostValueKind::Text, IrHostValueKind::Text};
  envOr.returnKind = IrHostValueKind::Text;
  envOr.invokeString = [&environment](const uint64_t *args, std::string &result, std::string &) {
    const auto name = *reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(args[0]));
    const auto fallback =
        *reinterpret_cast<const std::string_view *>(static_cast<uintptr_t>(args[1]));
    const auto found = environment.find(std::string(name));
    result = found == environment.end() ? std::string(fallback) : found->second;
    return true;
  };
  hosts.bind("ps_os_env_or", std::move(envOr));
  return hosts;
}

bool compileForVm(IrModule &module, std::string &error) {
  Options options;
  options.emitKind = "vm";
  options.inputPath = Fixture;
  options.entryPath = "/main";
  options.importPaths = {SourceDir + "/stdlib"};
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

// The fixture compiled once for every VM case.
const IrModule &vmModule() {
  static IrModule module;
  static bool compiled = false;
  if (!compiled) {
    std::string error;
    REQUIRE_MESSAGE(compileForVm(module, error), error);
    compiled = true;
  }
  return module;
}

// The fixture built with optexe and the shims once for every optexe case.
const std::string &optexeProgram() {
  static std::string program;
  if (program.empty()) {
    const std::string exe = scratch("tls_server");
    const std::string log = exe + ".log";
    const std::string shims = SourceDir + "/stdlib/std/net/native/";
    const std::string openSslInclude = PRIMESTRUCT_OPENSSL_INCLUDE_DIR;
    const std::string openSslLibraries = PRIMESTRUCT_OPENSSL_LIBRARY_DIR;
    beat("building the optexe server");
    const std::string command =
        shellQuote(PRIMESTRUCT_PRIMEC_PATH) + " --emit=optexe " + shellQuote(Fixture) + " -o " +
        shellQuote(exe) + " --link-arg " + shellQuote(shims + "net_shim.cpp") + " --link-arg " +
        shellQuote(shims + "tls_shim.cpp") + " --link-arg " +
        shellQuote(SourceDir + "/stdlib/std/os/os_posix.cpp") +
        " --link-arg=" + shellQuote("-I" + openSslInclude) +
        " --link-arg=" + shellQuote("-L" + openSslLibraries) +
        " --link-arg=" + shellQuote("-Wl,-rpath," + openSslLibraries) +
        " --link-arg=-lssl --link-arg=-lcrypto > " + shellQuote(log) + " 2>&1";
    const int status = std::system(command.c_str());
    REQUIRE_MESSAGE(status == 0, readFile(log));
    program = exe;
  }
  return program;
}

// A running server: finish() returns its exit code (0: every step held; the fixture lists the others), or -1 when it
// could not run.
class Server {
public:
  Server(Backend backend, const std::string &mode, const Listener &listener) {
    environment_ = serverEnvironment(mode, listener.fd);
    if (backend == Backend::Vm) {
      const IrModule &module = vmModule();
      thread_ = std::thread([this, &module] {
        const VmHostFunctions hosts = realHosts(environment_);
        Vm vm;
        uint64_t raw = 0;
        std::string error;
        const bool ok =
            vm.execute(module, raw, error, std::vector<std::string_view>{"prog"}, hosts);
        vmError_ = error;
        exitCode_ = ok ? static_cast<int>(raw) : -1;
      });
      return;
    }
    const std::string &program = optexeProgram();
    std::vector<std::string> variables;
    for (char **entry = environ; *entry != nullptr; ++entry) {
      variables.push_back(*entry);
    }
    for (const auto &[name, value] : environment_) {
      variables.push_back(name + "=" + value);
    }
    std::vector<char *> pointers;
    for (std::string &variable : variables) {
      pointers.push_back(variable.data());
    }
    pointers.push_back(nullptr);
    char *arguments[] = {const_cast<char *>(program.c_str()), nullptr};
    if (posix_spawn(&pid_, program.c_str(), nullptr, nullptr, arguments, pointers.data()) != 0) {
      pid_ = -1;
    }
  }

  Server(const Server &) = delete;
  Server &operator=(const Server &) = delete;
  ~Server() {
    finish();
  }

  int finish() {
    if (thread_.joinable()) {
      thread_.join();
    }
    if (pid_ > 0) {
      int status = 0;
      if (waitpid(pid_, &status, 0) == pid_) {
        exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
      }
      pid_ = -1;
    }
    return exitCode_;
  }

  const std::string &vmError() const {
    return vmError_;
  }

private:
  Environment environment_;
  std::thread thread_;
  pid_t pid_ = -1;
  int exitCode_ = -1;
  std::string vmError_;
};

// ---- the scenarios, run on each backend ----

bool socketsPermitted(const Listener &listener) {
  if (listener.fd >= 0) {
    return true;
  }
  MESSAGE("skipped: this environment does not allow sockets: " << strerror(listener.error));
  return false;
}

// `mode` is "echo" (a context from PEM bytes) or "files" (from PEM files that this writes first).
void echoRoundTrip(Backend backend, const std::string &mode = "echo") {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return;
  }
  std::ofstream(scratch("first.crt.pem"), std::ios::binary) << first().certificatePem;
  std::ofstream(scratch("first.key.pem"), std::ios::binary) << first().keyPem;
  Server server(backend, mode, listener);
  Client client;
  beat("echo: connect");
  REQUIRE_MESSAGE(client.connectTcp(listener.port), client.error());
  if (!client.handshake()) {
    // Say why the server went away: its exit code names the step it stopped at (tests/fixtures/host_calls/tls_server.prime).
    client.close();
    const int code = server.finish();
    FAIL(client.error() << " (the server exited with " << code << ": " << server.vmError() << ")");
  }
  CHECK(client.protocol() == "http/1.1");
  CHECK(client.version() >= TLS1_2_VERSION);
  CHECK(client.fingerprint() == first().fingerprint);
  REQUIRE_MESSAGE(client.write("hi there"), client.error());
  CHECK_MESSAGE(client.read(8) == "hi there", client.error());
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

void bulkRoundTrip(Backend backend) {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return;
  }
  Server server(backend, "bulk", listener);
  Client client;
  beat("bulk: connect");
  REQUIRE_MESSAGE(client.connectTcp(listener.port), client.error());
  REQUIRE_MESSAGE(client.handshake(), client.error());
  std::string pattern(200000, '\0');
  for (size_t at = 0; at < pattern.size(); ++at) {
    pattern[at] = static_cast<char>(at % 251);
  }
  REQUIRE_MESSAGE(client.write(pattern), client.error());
  const std::string back = client.read(pattern.size());
  CHECK_MESSAGE(back.size() == pattern.size(), client.error());
  // The server sends the same pattern back: byte `at` of the stream is `at % 251`.
  bool same = back.size() == pattern.size();
  for (size_t at = 0; same && at < back.size(); ++at) {
    same = back[at] == pattern[at];
  }
  CHECK(same);
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

void plainHttpToTlsPort(Backend backend) {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return;
  }
  Server server(backend, "plain", listener);
  {
    Client http;
    beat("plain: http client");
    REQUIRE(http.connectTcp(listener.port));
    REQUIRE(http.writePlain("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n"));
    // The server fails the handshake and closes: the client sees the end of the connection, not a hang (-1).
    CHECK(http.readPlainUntilClosed() >= 0);
  }
  {
    Client silent;
    beat("plain: silent client");
    REQUIRE(silent.connectTcp(listener.port));
  }
  Client client;
  beat("plain: tls client");
  REQUIRE_MESSAGE(client.connectTcp(listener.port), client.error());
  REQUIRE_MESSAGE(client.handshake(), client.error());
  REQUIRE_MESSAGE(client.write("still ok"), client.error());
  CHECK_MESSAGE(client.read(8) == "still ok", client.error());
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

void slowClientDoesNotBlockAnother(Backend backend) {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return;
  }
  Server server(backend, "slow", listener);
  Client slow;
  Client fast;
  Client mute;
  beat("slow: connect all three");
  REQUIRE(slow.connectTcp(listener.port));
  REQUIRE(fast.connectTcp(listener.port));
  REQUIRE(mute.connectTcp(listener.port));
  // The slow client has connected and says nothing; the fast one completes its handshake and exchange first.
  REQUIRE_MESSAGE(fast.handshake(), fast.error());
  REQUIRE_MESSAGE(fast.write("fast one"), fast.error());
  CHECK_MESSAGE(fast.read(8) == "fast one", fast.error());
  fast.close();
  beat("slow: the slow client starts");
  REQUIRE_MESSAGE(slow.handshake(), slow.error());
  REQUIRE_MESSAGE(slow.write("slow one"), slow.error());
  CHECK_MESSAGE(slow.read(8) == "slow one", slow.error());
  slow.close();
  // The server's last step is giving up on the mute client, which stays connected until then.
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
  mute.close();
}

void replacedCertificateIsSeenByTheNextHandshake(Backend backend) {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return;
  }
  Server server(backend, "replace", listener);
  Client early;
  beat("replace: first connection");
  REQUIRE(early.connectTcp(listener.port));
  REQUIRE_MESSAGE(early.handshake(), early.error());
  CHECK(early.fingerprint() == first().fingerprint);
  REQUIRE_MESSAGE(early.write("one-one!"), early.error());
  // The server answers this after it has replaced the certificate (and refused a pair that does not match).
  CHECK_MESSAGE(early.read(8) == "one-one!", early.error());
  {
    Client late;
    beat("replace: second connection");
    REQUIRE(late.connectTcp(listener.port));
    REQUIRE_MESSAGE(late.handshake(), late.error());
    CHECK(late.fingerprint() == second().fingerprint);
    CHECK(late.fingerprint() != first().fingerprint);
    REQUIRE_MESSAGE(late.write("two-two!"), late.error());
    CHECK_MESSAGE(late.read(8) == "two-two!", late.error());
  }
  // The connection that was open before the replacement still works.
  REQUIRE_MESSAGE(early.write("again..."), early.error());
  CHECK_MESSAGE(early.read(8) == "again...", early.error());
  early.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

} // namespace

TEST_CASE("the TLS server on the VM exchanges bytes with an OpenSSL client") {
  echoRoundTrip(Backend::Vm);
}

TEST_CASE("the TLS server on the VM takes its certificate from PEM files") {
  echoRoundTrip(Backend::Vm, "files");
}

TEST_CASE("the TLS server on the VM moves 200000 bytes each way") {
  bulkRoundTrip(Backend::Vm);
}

TEST_CASE("the TLS server on the VM answers plain HTTP with a handshake failure, not a hang") {
  plainHttpToTlsPort(Backend::Vm);
}

TEST_CASE("a slow TLS client does not block another's handshake on the VM") {
  slowClientDoesNotBlockAnother(Backend::Vm);
}

TEST_CASE("a replaced certificate is seen by the next handshake on the VM") {
  replacedCertificateIsSeenByTheNextHandshake(Backend::Vm);
}

// The optexe cases share one build of the fixture with the shims and OpenSSL (several seconds in a quiet gate).
TEST_CASE("the TLS server through optexe exchanges bytes with an OpenSSL client") {
  echoRoundTrip(Backend::Optexe);
}

TEST_CASE("the TLS server through optexe takes its certificate from PEM files") {
  echoRoundTrip(Backend::Optexe, "files");
}

TEST_CASE("the TLS server through optexe moves 200000 bytes each way") {
  bulkRoundTrip(Backend::Optexe);
}

TEST_CASE("the TLS server through optexe answers plain HTTP with a handshake failure, not a hang") {
  plainHttpToTlsPort(Backend::Optexe);
}

TEST_CASE("a slow TLS client does not block another's handshake through optexe") {
  slowClientDoesNotBlockAnother(Backend::Optexe);
}

TEST_CASE("a replaced certificate is seen by the next handshake through optexe") {
  replacedCertificateIsSeenByTheNextHandshake(Backend::Optexe);
}

TEST_SUITE_END();
