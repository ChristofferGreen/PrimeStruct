// The TLS client of /std/net and the HTTPS client of /std/http (docs/spec/stdlib-reference.md, Network and HTTPS):
// tests/fixtures/http/https_client.prime runs on the VM with the real shims bound as its host functions and as an optexe
// program linked with them, and this file is the server, over OpenSSL, listening on 127.0.0.1. Certificates are made here,
// in memory, when the tests run. Nothing leaves the machine: the names resolved are "localhost" and one that cannot exist.
//
// Nothing waits for a time to pass. The test makes the listening socket (so no port is guessed), the server and the client
// take turns by the bytes they exchange, and every wait in either has a 30 s timeout that only guards against a hang.
// This binary exists only where OpenSSL 3 was found at configure time (scripts/dev/openssl3_flags.sh).
#include "tests/unit/backend_host/tls_test_support.h"

#include "third_party/doctest.h"

#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>

#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

extern char **environ;

using namespace primec;

TEST_SUITE_BEGIN("primestruct.backend.tls");

namespace {

using namespace tlstest;

const std::string Fixture =
    std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/http/https_client.prime";

// The certificate the test server presents: valid for "localhost" only (no IP entry), and its own authority.
const Credentials &localhostCredentials() {
  static const Credentials credentials =
      makeCredentials("primestruct client test", "DNS:localhost");
  return credentials;
}

// ---- the server ----

// A TLS server in a thread that serves `connections` connections, one request each: GET /hello, POST /echo and
// GET /chunked (the routes of the fixture). A connection whose handshake fails (the client refused the certificate) is
// counted and the server goes on to the next.
class LoopbackServer {
public:
  LoopbackServer(const Listener &listener, const Credentials &credentials, int connections)
      : listener_(listener.fd), connections_(connections) {
    context_ = SSL_CTX_new(TLS_server_method());
    REQUIRE(context_ != nullptr);
    BIO *certificate = BIO_new_mem_buf(credentials.certificatePem.data(),
                                       static_cast<int>(credentials.certificatePem.size()));
    X509 *leaf = PEM_read_bio_X509(certificate, nullptr, nullptr, nullptr);
    BIO_free(certificate);
    BIO *keyBio =
        BIO_new_mem_buf(credentials.keyPem.data(), static_cast<int>(credentials.keyPem.size()));
    EVP_PKEY *key = PEM_read_bio_PrivateKey(keyBio, nullptr, nullptr, nullptr);
    BIO_free(keyBio);
    REQUIRE(leaf != nullptr);
    REQUIRE(key != nullptr);
    REQUIRE(SSL_CTX_use_certificate(context_, leaf) == 1);
    REQUIRE(SSL_CTX_use_PrivateKey(context_, key) == 1);
    X509_free(leaf);
    EVP_PKEY_free(key);
    REQUIRE(pipe(stop_) == 0);
    thread_ = std::thread([this] { run(); });
  }

  LoopbackServer(const LoopbackServer &) = delete;
  LoopbackServer &operator=(const LoopbackServer &) = delete;
  ~LoopbackServer() {
    stopWhenIdle();
    finish();
    SSL_CTX_free(context_);
    ::close(stop_[0]);
    ::close(stop_[1]);
  }

  // Ends the server once it has no connection in hand: for a client that has finished (a program that stopped early
  // leaves connections that never come).
  void stopWhenIdle() {
    const char byte = 1;
    (void)!::write(stop_[1], &byte, 1);
  }

  void finish() {
    if (thread_.joinable()) {
      thread_.join();
    }
  }

  // After finish(): the requests that were served, whole, in order.
  std::vector<std::string> requests() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return requests_;
  }

  // After finish(): the server names the clients asked for (SNI), one per handshake that got that far.
  std::vector<std::string> serverNames() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return serverNames_;
  }

  int failedHandshakes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return failedHandshakes_;
  }

private:
  void run() {
    for (int served = 0; served < connections_; ++served) {
      pollfd entries[2] = {};
      entries[0].fd = listener_;
      entries[0].events = POLLIN;
      entries[1].fd = stop_[0];
      entries[1].events = POLLIN;
      // A hang guard (not a measure): a client that never comes ends the server instead of the test run.
      if (poll(entries, 2, 120000) <= 0 || (entries[0].revents & POLLIN) == 0) {
        return;
      }
      const int fd = accept(listener_, nullptr, nullptr);
      if (fd < 0) {
        return;
      }
      timeval limit = {};
      limit.tv_sec = 30;
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &limit, sizeof(limit));
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &limit, sizeof(limit));
      serve(fd);
      ::close(fd);
    }
  }

  void serve(int fd) {
    SSL *ssl = SSL_new(context_);
    SSL_set_fd(ssl, fd);
    ERR_clear_error();
    if (SSL_accept(ssl) != 1) {
      std::lock_guard<std::mutex> lock(mutex_);
      ++failedHandshakes_;
      SSL_free(ssl);
      return;
    }
    const char *name = SSL_get_servername(ssl, TLSEXT_NAMETYPE_host_name);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      serverNames_.push_back(name == nullptr ? "" : name);
    }
    const std::string request = readRequest(ssl);
    {
      std::lock_guard<std::mutex> lock(mutex_);
      requests_.push_back(request);
    }
    const std::string response = answer(request);
    size_t sent = 0;
    while (sent < response.size()) {
      const int count =
          SSL_write(ssl, response.data() + sent, static_cast<int>(response.size() - sent));
      if (count <= 0) {
        break;
      }
      sent += static_cast<size_t>(count);
    }
    SSL_shutdown(ssl);
    SSL_free(ssl);
  }

  // The head and the Content-Length bytes after it.
  static std::string readRequest(SSL *ssl) {
    std::string text;
    char buffer[4096];
    for (;;) {
      const size_t headEnd = text.find("\r\n\r\n");
      if (headEnd != std::string::npos) {
        const size_t at = text.find("\r\nContent-Length: ");
        const size_t length =
            at == std::string::npos || at > headEnd
                ? 0
                : static_cast<size_t>(std::strtoull(text.c_str() + at + 18, nullptr, 10));
        if (text.size() >= headEnd + 4 + length) {
          return text;
        }
      }
      const int count = SSL_read(ssl, buffer, sizeof(buffer));
      if (count <= 0) {
        return text;
      }
      text.append(buffer, static_cast<size_t>(count));
    }
  }

  static std::string headerOf(const std::string &request, const std::string &name) {
    const size_t at = request.find("\r\n" + name + ": ");
    if (at == std::string::npos) {
      return "";
    }
    const size_t start = at + name.size() + 4;
    return request.substr(start, request.find("\r\n", start) - start);
  }

  static std::string answer(const std::string &request) {
    const std::string line = request.substr(0, request.find("\r\n"));
    if (line == "GET /hello HTTP/1.1") {
      return "HTTP/1.1 200 OK\r\nX-Reply: yes\r\nContent-Length: 12\r\nConnection: "
             "close\r\n\r\nhello client";
    }
    if (line == "POST /echo HTTP/1.1") {
      const std::string body = "echo:" + headerOf(request, "Content-Type") + ":" +
                               request.substr(request.find("\r\n\r\n") + 4);
      return "HTTP/1.1 201 Created\r\nContent-Length: " + std::to_string(body.size()) +
             "\r\nConnection: close\r\n\r\n" + body;
    }
    if (line == "GET /chunked HTTP/1.1") {
      return "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
             "3\r\none\r\n5;ext=1\r\n two \r\n5\r\nthree\r\n0\r\nX-Trailer: done\r\n\r\n";
    }
    return "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
  }

  int listener_;
  int connections_;
  int stop_[2] = {-1, -1};
  SSL_CTX *context_ = nullptr;
  std::thread thread_;
  mutable std::mutex mutex_;
  std::vector<std::string> requests_;
  std::vector<std::string> serverNames_;
  int failedHandshakes_ = 0;
};

// ---- the client program ----

const IrModule &vmModule() {
  static IrModule module;
  static bool compiled = false;
  if (!compiled) {
    std::string error;
    REQUIRE_MESSAGE(compileForVm(Fixture, module, error), error);
    compiled = true;
  }
  return module;
}

const std::string &optexeProgram() {
  static std::string program;
  if (program.empty()) {
    program = buildWithTls(Fixture, "https_client");
  }
  return program;
}

// The client program running on `backend` with `environment`; returns its exit code (0: every step held; the fixture
// lists the others) and the VM's error text through `error`.
int runClient(Backend backend, const Environment &environment, std::string &error) {
  if (backend == Backend::Vm) {
    HostState state;
    const VmHostFunctions hosts = makeHosts(environment, state);
    Vm vm;
    uint64_t raw = 0;
    const bool ok =
        vm.execute(vmModule(), raw, error, std::vector<std::string_view>{"prog"}, hosts);
    return ok ? static_cast<int>(raw) : -1;
  }
  const std::string &program = optexeProgram();
  std::vector<std::string> variables;
  for (char **entry = environ; *entry != nullptr; ++entry) {
    variables.push_back(*entry);
  }
  for (const auto &[name, value] : environment) {
    variables.push_back(name + "=" + value);
  }
  std::vector<char *> pointers;
  for (std::string &variable : variables) {
    pointers.push_back(variable.data());
  }
  pointers.push_back(nullptr);
  char *arguments[] = {const_cast<char *>(program.c_str()), nullptr};
  pid_t pid = -1;
  if (posix_spawn(&pid, program.c_str(), nullptr, nullptr, arguments, pointers.data()) != 0) {
    error = "could not start the program";
    return -1;
  }
  int status = 0;
  if (waitpid(pid, &status, 0) != pid) {
    return -1;
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool socketsPermitted(const Listener &listener) {
  if (listener.fd >= 0) {
    return true;
  }
  MESSAGE("skipped: this environment does not allow sockets: " << strerror(listener.error));
  return false;
}

void writeAuthorities() {
  std::ofstream(scratch("client_ca.pem"), std::ios::binary)
      << localhostCredentials().certificatePem;
  std::ofstream(scratch("client_other.pem"), std::ios::binary) << second().certificatePem;
}

Environment clientEnvironment(const std::string &mode, int port) {
  return {{"CLIENT_MODE", mode},
          {"CLIENT_PORT", std::to_string(port)},
          {"CLIENT_CA", scratch("client_ca.pem")},
          {"CLIENT_OTHER", scratch("client_other.pem")}};
}

// ---- the scenarios, run on each backend ----

// One run of the client in `mode` against a server that serves `connections` connections.
struct Run {
  int exitCode = -1;
  std::string error;
  std::vector<std::string> requests;
  std::vector<std::string> serverNames;
  int failedHandshakes = 0;
};

bool runScenario(Backend backend, const std::string &mode, int connections, Run &run) {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return false;
  }
  writeAuthorities();
  // Compile or build the client first: the server's hang guard must not run while an optexe build waits for a loaded
  // machine.
  if (backend == Backend::Vm) {
    (void)vmModule();
  } else {
    (void)optexeProgram();
  }
  LoopbackServer server(listener, localhostCredentials(), connections);
  beat("client " + mode + ": running the client");
  run.exitCode = runClient(backend, clientEnvironment(mode, listener.port), run.error);
  server.stopWhenIdle();
  server.finish();
  run.requests = server.requests();
  run.serverNames = server.serverNames();
  run.failedHandshakes = server.failedHandshakes();
  return true;
}

void fetchesOverVerifiedConnection(Backend backend) {
  Run get;
  if (!runScenario(backend, "get", 1, get)) {
    return;
  }
  CHECK_MESSAGE(get.exitCode == 0, "exit " << get.exitCode << " " << get.error);
  REQUIRE(get.requests.size() == 1);
  CHECK(get.requests[0].rfind("GET /hello HTTP/1.1\r\nHost: localhost:", 0) == 0);
  CHECK(get.requests[0].find("\r\nConnection: close\r\n") != std::string::npos);
  CHECK(get.serverNames == std::vector<std::string>{"localhost"});
  Run post;
  if (!runScenario(backend, "post", 1, post)) {
    return;
  }
  CHECK_MESSAGE(post.exitCode == 0, "exit " << post.exitCode << " " << post.error);
  REQUIRE(post.requests.size() == 1);
  CHECK(post.requests[0].find("\r\nContent-Length: 10\r\n") != std::string::npos);
  CHECK(post.requests[0].find("\r\nContent-Type: text/plain\r\n") != std::string::npos);
  Run chunked;
  if (!runScenario(backend, "chunked", 1, chunked)) {
    return;
  }
  CHECK_MESSAGE(chunked.exitCode == 0, "exit " << chunked.exitCode << " " << chunked.error);
}

void refusesUnknownAuthority(Backend backend) {
  Run run;
  if (!runScenario(backend, "untrusted", 2, run)) {
    return;
  }
  CHECK_MESSAGE(run.exitCode == 0, "exit " << run.exitCode << " " << run.error);
  // The client refused both servers before sending a request.
  CHECK(run.requests.empty());
  CHECK(run.failedHandshakes == 2);
}

void refusesWrongHostname(Backend backend) {
  Run run;
  if (!runScenario(backend, "hostname", 2, run)) {
    return;
  }
  CHECK_MESSAGE(run.exitCode == 0, "exit " << run.exitCode << " " << run.error);
  CHECK(run.requests.empty());
  CHECK(run.failedHandshakes == 2);
  // The name asked for goes in the hello; an address does not (SNI carries names only).
  CHECK(run.serverNames.empty());
}

void reportsErrorsWithoutServer(Backend backend) {
  for (const char *mode : {"nxdomain", "contexts"}) {
    Run run;
    if (!runScenario(backend, mode, 0, run)) {
      return;
    }
    CHECK_MESSAGE(run.exitCode == 0, mode << ": exit " << run.exitCode << " " << run.error);
    CHECK(run.requests.empty());
  }
}

} // namespace

TEST_CASE("the HTTPS client on the VM fetches over a verified connection") {
  fetchesOverVerifiedConnection(Backend::Vm);
}

TEST_CASE("the TLS client on the VM refuses a server whose CA is not trusted") {
  refusesUnknownAuthority(Backend::Vm);
}

TEST_CASE("the TLS client on the VM refuses a certificate for another hostname") {
  refusesWrongHostname(Backend::Vm);
}

TEST_CASE("the TLS client on the VM reports resolver, request and context errors") {
  reportsErrorsWithoutServer(Backend::Vm);
}

TEST_CASE("the HTTPS client through optexe fetches over a verified connection") {
  fetchesOverVerifiedConnection(Backend::Optexe);
}

TEST_CASE("the TLS client through optexe refuses a server whose CA is not trusted") {
  refusesUnknownAuthority(Backend::Optexe);
}

TEST_CASE("the TLS client through optexe refuses a certificate for another hostname") {
  refusesWrongHostname(Backend::Optexe);
}

TEST_CASE("the TLS client through optexe reports resolver, request and context errors") {
  reportsErrorsWithoutServer(Backend::Optexe);
}

namespace {

// A resolver for net_connect_host that answers only when the test lets it, standing in for one that does not answer.
struct SilentResolver {
  std::mutex mutex;
  std::condition_variable changed;
  bool released = false;
  bool answered = false;
  int calls = 0;
};

SilentResolver silentResolver;

int silentResolve(const char *, const char *, const addrinfo *, addrinfo **found) {
  std::unique_lock<std::mutex> lock(silentResolver.mutex);
  ++silentResolver.calls;
  silentResolver.changed.notify_all();
  silentResolver.changed.wait(lock, [] { return silentResolver.released; });
  *found = nullptr;
  silentResolver.answered = true;
  silentResolver.changed.notify_all();
  return EAI_AGAIN;
}

int failingResolve(const char *, const char *, const addrinfo *, addrinfo **found) {
  *found = nullptr;
  return EAI_NONAME;
}

int32_t connectToName(const std::string &name, int32_t timeoutMs) {
  std::string bytes = name;
  return net_connect_host(reinterpret_cast<uint8_t *>(bytes.data()), bytes.size(), 443, timeoutMs);
}

} // namespace

// The resolver never answers while the call runs, so the call can only return through its own deadline.
TEST_CASE("a host name lookup that does not answer returns the timeout code") {
  net_set_resolver_for_tests(&silentResolve);
  const int32_t result = connectToName("silent.invalid", 50);
  CHECK(result == -1); // timeoutCode()
  {
    std::unique_lock<std::mutex> lock(silentResolver.mutex);
    CHECK(silentResolver.calls == 1);
    silentResolver.released = true;
    silentResolver.changed.notify_all();
    // The helper thread still holds the resolver; let it finish before the next case replaces it.
    silentResolver.changed.wait(lock, [] { return silentResolver.answered; });
  }
  net_set_resolver_for_tests(nullptr);
}

TEST_CASE("a host name lookup that fails returns the resolve-failed code, and an address needs no "
          "resolver") {
  net_set_resolver_for_tests(&failingResolve);
  CHECK(connectToName("missing.invalid", 1000) == -8); // resolveFailedCode()
  // An address literal is not given to the resolver: nothing listens on port 443 of 127.0.0.1 here, so the connect
  // itself fails, with a code other than the resolver's.
  const int32_t literal = connectToName("127.0.0.1", 1000);
  CHECK(literal != -8);
  if (literal >= 0) {
    close(literal);
  }
  net_set_resolver_for_tests(nullptr);
}

TEST_SUITE_END();
