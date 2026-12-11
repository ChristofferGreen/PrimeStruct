// HTTPS in `serve` and `serveWorkers` (docs/spec/stdlib-reference.md, HTTPS): tests/fixtures/http/https_server.prime and
// the web examples run as the server, `serve` on the VM with the real shims bound as its host functions and both
// loops as optexe programs linked with them, and this file is the client, over OpenSSL. Certificates are made here, in
// memory, when the tests run, and the test makes the listening sockets of the fixture, so no port is guessed.
//
// Nothing waits for a time to pass: the server and the client take turns by the bytes they exchange, and every wait
// has a 30 s limit that only guards against a hang. The VM runs `serve` (single thread): its tasks are cooperative, so
// the worker loop of `serveWorkers` is covered through optexe, where it runs on real threads. This binary exists only
// where OpenSSL 3 was found at configure time (scripts/dev/openssl3_flags.sh).
#include "tests/unit/backend_host/acme_test_support.h"

#include "third_party/doctest.h"

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>

#include <algorithm>
#include <chrono>
#include <cstring>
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

const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Fixture = SourceDir + "/tests/fixtures/http/https_server.prime";

constexpr auto HangGuard = std::chrono::seconds(30);

// ---- the programs ----

// A VM module for the source at `path`, compiled once per path.
const IrModule &vmModuleOf(const std::string &path) {
  static std::map<std::string, std::unique_ptr<IrModule>> modules;
  auto found = modules.find(path);
  if (found == modules.end()) {
    auto module = std::make_unique<IrModule>();
    std::string error;
    REQUIRE_MESSAGE(compileForVm(path, *module, error), error);
    found = modules.emplace(path, std::move(module)).first;
  }
  return *found->second;
}

// An optexe program for the source at `path`, built once per path.
const std::string &optexeOf(const std::string &path, const std::string &name) {
  static std::map<std::string, std::string> programs;
  auto found = programs.find(path);
  if (found == programs.end()) {
    found = programs.emplace(path, buildWithTls(path, name)).first;
  }
  return found->second;
}

// The web example `name` for the VM: the same program with `serve` where it calls `serveWorkers`, because the VM's
// tasks run one at a time and a poller that waits on a real socket would never let a worker run.
std::string vmExampleOf(const std::string &name) {
  const std::string path = SourceDir + "/examples/apps/" + name + "/main.prime";
  std::string source = readFile(path);
  const std::string workers = "serveWorkers(";
  size_t at = source.find(workers);
  REQUIRE_MESSAGE(at != std::string::npos, path << " no longer calls serveWorkers");
  // Every call: an example with a domain starts the server in two places.
  for (; at != std::string::npos; at = source.find(workers, at)) {
    source.replace(at, workers.size(), "serve(");
  }
  const std::string copy = scratch(name + "_vm.prime");
  std::ofstream(copy, std::ios::binary) << source;
  return copy;
}

void writeCertificateFiles() {
  std::ofstream(scratch("first.crt.pem"), std::ios::binary) << first().certificatePem;
  std::ofstream(scratch("first.key.pem"), std::ios::binary) << first().keyPem;
}

bool socketsPermitted(const Listener &listener) {
  if (listener.fd >= 0) {
    return true;
  }
  MESSAGE("skipped: this environment does not allow sockets: " << strerror(listener.error));
  return false;
}

// ---- a running server ----

// A server program on the VM (in a thread, with the real shims) or as an optexe process. `environment` is what the
// program reads with `envOr`.
class RunningServer {
public:
  // `program` is the source on the VM and the built executable through optexe.
  RunningServer(Backend backend, const std::string &program, Environment environment)
      : backend_(backend), environment_(std::move(environment)) {
    if (backend == Backend::Vm) {
      const IrModule &module = vmModuleOf(program);
      thread_ = std::thread([this, &module] {
        VmHostFunctions hosts = makeHosts(environment_, state_);
        addAcmeHosts(hosts);
        Vm vm;
        uint64_t raw = 0;
        std::string error;
        const bool ok =
            vm.execute(module, raw, error, std::vector<std::string_view>{"prog"}, hosts);
        vmError_ = error;
        exitCode_ = ok ? static_cast<int>(raw) : -1;
        // A server that could not start must not leave the test waiting for its ports.
        std::lock_guard<std::mutex> lock(state_.mutex);
        ended_ = true;
        state_.changed.notify_all();
      });
      return;
    }
    int pipeEnds[2] = {-1, -1};
    if (pipe(pipeEnds) != 0) {
      return;
    }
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
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, pipeEnds[1], STDERR_FILENO);
    posix_spawn_file_actions_addclose(&actions, pipeEnds[0]);
    posix_spawn_file_actions_addclose(&actions, pipeEnds[1]);
    char *arguments[] = {const_cast<char *>(program.c_str()), nullptr};
    if (posix_spawn(&pid_, program.c_str(), &actions, nullptr, arguments, pointers.data()) != 0) {
      pid_ = -1;
    }
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipeEnds[1]);
    errorFd_ = pipeEnds[0];
  }

  RunningServer(const RunningServer &) = delete;
  RunningServer &operator=(const RunningServer &) = delete;
  ~RunningServer() {
    finish();
    if (errorFd_ >= 0) {
      ::close(errorFd_);
    }
  }

  // The ports the server announced, in order (the HTTPS port, then the redirect port): `count` of them, or fewer when
  // the server ended or nothing came within the hang guard. The server must announce (`PORT=0`).
  std::vector<int> announcedPorts(size_t count) {
    std::vector<int> ports;
    if (backend_ == Backend::Vm) {
      std::unique_lock<std::mutex> lock(state_.mutex);
      state_.changed.wait_for(lock, HangGuard, [&] { return state_.ports.size() >= count || ended_; });
      ports = state_.ports;
    } else {
      while (ports.size() < count) {
        pollfd entry = {};
        entry.fd = errorFd_;
        entry.events = POLLIN;
        if (poll(&entry, 1, 30000) <= 0) {
          break;
        }
        char buffer[512];
        const ssize_t got = ::read(errorFd_, buffer, sizeof(buffer));
        if (got <= 0) {
          break;
        }
        captured_.append(buffer, static_cast<size_t>(got));
        ports = portsIn(captured_);
      }
    }
    ports.resize(std::min(ports.size(), count));
    return ports;
  }

  // Stops the server and returns its exit code (0: it served until it was told to stop), or -1.
  int finish() {
    if (backend_ == Backend::Vm) {
      state_.stop = true;
      if (thread_.joinable()) {
        thread_.join();
      }
      return exitCode_;
    }
    if (pid_ > 0) {
      kill(pid_, SIGTERM);
      int status = 0;
      if (waitpid(pid_, &status, 0) == pid_) {
        exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
      }
      pid_ = -1;
      char buffer[512];
      ssize_t got = 0;
      while (errorFd_ >= 0 && (got = ::read(errorFd_, buffer, sizeof(buffer))) > 0) {
        captured_.append(buffer, static_cast<size_t>(got));
      }
    }
    return exitCode_;
  }

  // What the program logged through /std/os `logLine` (the VM) or wrote to stderr (optexe), after `finish()`.
  std::string log() {
    if (backend_ == Backend::Vm) {
      std::lock_guard<std::mutex> lock(state_.mutex);
      return state_.log;
    }
    return captured_;
  }

  const std::string &vmError() const {
    return vmError_;
  }

private:
  // The numbers after "listening on " and "redirecting on " in the program's stderr, in the order they appear.
  static std::vector<int> portsIn(const std::string &text) {
    std::vector<int> ports;
    for (const char *marker : {"listening on ", "redirecting on "}) {
      const size_t at = text.find(marker);
      if (at != std::string::npos && text.find('\n', at) != std::string::npos) {
        ports.push_back(std::atoi(text.c_str() + at + std::strlen(marker)));
      }
    }
    return ports;
  }

  Backend backend_;
  Environment environment_;
  HostState state_;
  std::thread thread_;
  bool ended_ = false;
  pid_t pid_ = -1;
  int errorFd_ = -1;
  int exitCode_ = -1;
  std::string captured_;
  std::string vmError_;
};

// ---- the fixture: one server, its two listeners, and the requests ----

struct FixtureOptions {
  std::string mode = "serve";
  std::string hstsSeconds = "0";
  std::string publicPort = "0";
  // The folder the redirect listener answers ACME challenges from; empty answers none.
  std::string challenges;
};

// The fixture on `backend`, serving on `https` and answering plain HTTP on `redirect` (the test's listening sockets,
// which the server closes on the VM and which the test closes after an optexe server has gone).
class FixtureServer {
public:
  FixtureServer(Backend backend, const FixtureOptions &options)
      : server_(backend,
                backend == Backend::Vm ? Fixture : optexeOf(Fixture, "https_server"),
                environmentFor(options)),
        backend_(backend) {
  }

  ~FixtureServer() {
    finish();
  }

  int finish() {
    const int code = server_.finish();
    if (backend_ == Backend::Vm) {
      // The VM's server closed both descriptors.
      https.fd = -1;
      redirect.fd = -1;
    }
    return code;
  }

  const std::string &vmError() const {
    return server_.vmError();
  }

  Listener https;
  Listener redirect;

private:
  Environment environmentFor(const FixtureOptions &options) {
    writeCertificateFiles();
    return {{"MODE", options.mode},
            {"LISTENER", std::to_string(https.fd)},
            {"REDIRECT_LISTENER", std::to_string(redirect.fd)},
            {"TLS_CERT_FILE", scratch("first.crt.pem")},
            {"TLS_KEY_FILE", scratch("first.key.pem")},
            {"HSTS_SECONDS", options.hstsSeconds},
            {"PUBLIC_PORT", options.publicPort},
            {"ACME_CHALLENGES", options.challenges}};
  }

  RunningServer server_;
  Backend backend_;
};

std::string get(const std::string &path) {
  return "GET " + path + " HTTP/1.1\r\nHost: localhost\r\n\r\n";
}

std::string post(const std::string &path, const std::string &body) {
  return "POST " + path + " HTTP/1.1\r\nHost: localhost\r\nContent-Length: " +
         std::to_string(body.size()) + "\r\n\r\n" + body;
}

std::string bodyOf(const std::string &response) {
  const size_t headEnd = response.find("\r\n\r\n");
  return headEnd == std::string::npos ? std::string() : response.substr(headEnd + 4);
}

// A TLS client connected to `port`; the test stops when it cannot be (the message says why).
void connectTls(Client &client, int port) {
  beat("tls client: connect");
  REQUIRE_MESSAGE(client.connectTcp(port), client.error());
  REQUIRE_MESSAGE(client.handshake(), client.error());
}

// ---- the scenarios, run on each backend ----

// Several requests over one kept TLS connection: a GET, a body of many TLS records, a cookie, and HSTS on each.
void answersOverAKeptConnection(Backend backend, const std::string &mode) {
  FixtureOptions options;
  options.mode = mode;
  options.hstsSeconds = "31536000";
  FixtureServer server(backend, options);
  if (!socketsPermitted(server.https)) {
    return;
  }
  Client client;
  connectTls(client, server.https.port);
  CHECK(client.protocol() == "http/1.1");
  CHECK(client.fingerprint() == first().fingerprint);
  const std::string hello = client.request(get("/hello"));
  CHECK_MESSAGE(hello.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, hello << client.error());
  CHECK(bodyOf(hello) == "hello over TLS");
  CHECK_MESSAGE(hello.find("Connection: keep-alive\r\n") != std::string::npos, hello);
  CHECK_MESSAGE(hello.find("Strict-Transport-Security: max-age=31536000\r\n") != std::string::npos, hello);
  // A request body of 40000 bytes arrives in several TLS records, some already decrypted when the server first looks.
  const std::string size = client.request(post("/size", std::string(40000, 'x')));
  CHECK_MESSAGE(bodyOf(size) == "40000", size << client.error());
  const std::string cookie = client.request(get("/cookie"));
  CHECK_MESSAGE(cookie.find("Set-Cookie: sid=abc123; Path=/; HttpOnly; SameSite=Lax; Secure; Max-Age=3600\r\n") !=
                    std::string::npos,
                cookie);
  CHECK(cookie.find("Strict-Transport-Security: ") != std::string::npos);
  // All of it on the one connection.
  const std::string count = client.request(get("/count"));
  CHECK_MESSAGE(bodyOf(count) == "3", count << client.error());
  // A second connection while the first is still open.
  Client other;
  connectTls(other, server.https.port);
  CHECK(bodyOf(other.request(get("/hello"))) == "hello over TLS");
  other.close();
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

// A server without `hstsSeconds` sends no HSTS header.
void sendsNoHstsByDefault(Backend backend) {
  FixtureServer server(backend, FixtureOptions{});
  if (!socketsPermitted(server.https)) {
    return;
  }
  Client client;
  connectTls(client, server.https.port);
  const std::string hello = client.request(get("/hello"));
  CHECK_MESSAGE(hello.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, hello << client.error());
  CHECK(hello.find("Strict-Transport-Security") == std::string::npos);
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

// The plain-HTTP listener answers every request with a 301 to the same target on HTTPS, and 400 without a `Host`.
void redirectsPlainHttp(Backend backend, const std::string &mode) {
  FixtureOptions options;
  options.mode = mode;
  FixtureServer server(backend, options);
  if (!socketsPermitted(server.https)) {
    return;
  }
  const std::string httpsPort = std::to_string(server.https.port);
  {
    Client visitor;
    beat("redirect: GET");
    REQUIRE(visitor.connectTcp(server.redirect.port));
    REQUIRE(visitor.writePlain("GET /a/b?c=d HTTP/1.1\r\nHost: shop.example:8080\r\n\r\n"));
    const std::string answer = visitor.readPlainAll();
    CHECK_MESSAGE(answer.rfind("HTTP/1.1 301 Moved Permanently\r\n", 0) == 0, answer);
    CHECK_MESSAGE(answer.find("Location: https://shop.example:" + httpsPort + "/a/b?c=d\r\n") != std::string::npos, answer);
    CHECK(answer.find("Content-Length: 0\r\n") != std::string::npos);
  }
  {
    Client visitor;
    beat("redirect: POST");
    REQUIRE(visitor.connectTcp(server.redirect.port));
    REQUIRE(visitor.writePlain("POST /form HTTP/1.1\r\nHost: [::1]:80\r\nContent-Length: 3\r\n\r\nabc"));
    const std::string answer = visitor.readPlainAll();
    CHECK_MESSAGE(answer.rfind("HTTP/1.1 301 Moved Permanently\r\n", 0) == 0, answer);
    CHECK_MESSAGE(answer.find("Location: https://[::1]:" + httpsPort + "/form\r\n") != std::string::npos, answer);
  }
  {
    Client visitor;
    beat("redirect: no Host");
    REQUIRE(visitor.connectTcp(server.redirect.port));
    REQUIRE(visitor.writePlain("GET / HTTP/1.0\r\n\r\n"));
    CHECK(visitor.readPlainAll().rfind("HTTP/1.1 400 Bad Request\r\n", 0) == 0);
  }
  // The HTTPS side is unaffected.
  Client client;
  connectTls(client, server.https.port);
  CHECK(bodyOf(client.request(get("/hello"))) == "hello over TLS");
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

// The redirect listener answers the ACME HTTP-01 challenge path from a folder, before it redirects: 200 with the file of a
// published token, 404 for a token that is not published or not valid, and the 301 for every other path. With no folder
// set (`redirectsPlainHttp`) the challenge path is redirected like any other.
void answersAcmeChallenges(Backend backend, const std::string &mode) {
  const std::string folder = scratch("acme_challenges_" + mode);
  std::filesystem::remove_all(folder);
  std::filesystem::create_directories(folder);
  std::ofstream(folder + "/token-1_A", std::ios::binary) << "token-1_A.thumbprint";
  FixtureOptions options;
  options.mode = mode;
  options.challenges = folder;
  FixtureServer server(backend, options);
  if (!socketsPermitted(server.https)) {
    return;
  }
  auto plainGet = [&](const std::string &target, const std::string &host = "shop.example") {
    Client visitor;
    REQUIRE(visitor.connectTcp(server.redirect.port));
    REQUIRE(visitor.writePlain("GET " + target + " HTTP/1.1\r\nHost: " + host + "\r\n\r\n"));
    return visitor.readPlainAll();
  };
  beat("acme: published token");
  const std::string answer = plainGet("/.well-known/acme-challenge/token-1_A");
  CHECK_MESSAGE(answer.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, answer);
  CHECK(bodyOf(answer) == "token-1_A.thumbprint");
  CHECK(answer.find("Content-Length: 20\r\n") != std::string::npos);
  beat("acme: unknown and invalid tokens");
  CHECK(plainGet("/.well-known/acme-challenge/other").rfind("HTTP/1.1 404 ", 0) == 0);
  CHECK(plainGet("/.well-known/acme-challenge/../token-1_A").rfind("HTTP/1.1 404 ", 0) == 0);
  CHECK(plainGet("/.well-known/acme-challenge/").rfind("HTTP/1.1 404 ", 0) == 0);
  CHECK(plainGet("/.well-known/acme-challenge/token-1_A?x=1").rfind("HTTP/1.1 404 ", 0) == 0);
  // Any other path is still redirected.
  const std::string redirected = plainGet("/index.html");
  CHECK_MESSAGE(redirected.rfind("HTTP/1.1 301 Moved Permanently\r\n", 0) == 0, redirected);
  CHECK_MESSAGE(
      redirected.find("Location: https://shop.example:" + std::to_string(server.https.port) +
                      "/index.html\r\n") != std::string::npos,
      redirected);
  // A token published while the server runs is answered at once, and one withdrawn is not.
  std::ofstream(folder + "/late-2", std::ios::binary) << "late-2.thumbprint";
  CHECK(bodyOf(plainGet("/.well-known/acme-challenge/late-2")) == "late-2.thumbprint");
  std::filesystem::remove(folder + "/late-2");
  CHECK(plainGet("/.well-known/acme-challenge/late-2").rfind("HTTP/1.1 404 ", 0) == 0);
  Client client;
  connectTls(client, server.https.port);
  CHECK(bodyOf(client.request(get("/hello"))) == "hello over TLS");
  client.close();
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

// `publicPort` is the port of the address in the redirect: 443 is left out.
void redirectsToThePublicPort(Backend backend) {
  FixtureOptions options;
  options.publicPort = "443";
  FixtureServer server(backend, options);
  if (!socketsPermitted(server.https)) {
    return;
  }
  Client visitor;
  REQUIRE(visitor.connectTcp(server.redirect.port));
  REQUIRE(visitor.writePlain("GET /x HTTP/1.1\r\nHost: shop.example\r\n\r\n"));
  const std::string answer = visitor.readPlainAll();
  CHECK_MESSAGE(answer.find("Location: https://shop.example/x\r\n") != std::string::npos, answer);
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
}

// A client that connects and says nothing, and one that speaks plain HTTP to the HTTPS port, do not keep a client
// that follows from being served: a handshake that cannot finish holds only its own connection.
void slowAndPlainClientsDoNotBlockOthers(Backend backend, const std::string &mode) {
  FixtureOptions options;
  options.mode = mode;
  FixtureServer server(backend, options);
  if (!socketsPermitted(server.https)) {
    return;
  }
  Client slow;
  Client mute;
  beat("slow: connect two");
  REQUIRE(slow.connectTcp(server.https.port));
  REQUIRE(mute.connectTcp(server.https.port));
  {
    Client plain;
    REQUIRE(plain.connectTcp(server.https.port));
    REQUIRE(plain.writePlain("GET / HTTP/1.1\r\nHost: localhost\r\n\r\n"));
    // The handshake fails and the server closes the connection: the end of the stream, not a hang.
    CHECK(plain.readPlainUntilClosed() >= 0);
  }
  // A client that connects now is served although two connections have not said a word.
  Client fast;
  connectTls(fast, server.https.port);
  CHECK(bodyOf(fast.request(get("/hello"))) == "hello over TLS");
  fast.close();
  // The slow client's handshake starts after the fast one's request was answered, and completes.
  REQUIRE_MESSAGE(slow.handshake(), slow.error());
  CHECK(bodyOf(slow.request(get("/hello"))) == "hello over TLS");
  slow.close();
  // The server's stop closes the mute client's connection.
  CHECK_MESSAGE(server.finish() == 0, server.vmError());
  mute.close();
}

// ---- the web examples over HTTPS ----

// The example `name` serving HTTPS and redirecting plain HTTP on the ports it announces.
class ExampleServer {
public:
  ExampleServer(Backend backend, const std::string &name)
      : server_(backend,
                backend == Backend::Vm ? vmExampleOf(name)
                                       : optexeOf(SourceDir + "/examples/apps/" + name + "/main.prime", name),
                environmentFor(name)) {
    const std::vector<int> ports = server_.announcedPorts(2);
    if (ports.size() == 2) {
      httpsPort = ports[0];
      redirectPort = ports[1];
    }
  }

  RunningServer &server() {
    return server_;
  }

  int httpsPort = 0;
  int redirectPort = 0;

private:
  static Environment environmentFor(const std::string &) {
    writeCertificateFiles();
    return {{"PORT", "0"},
            {"BIND", "loopback"},
            {"WORKERS", "2"},
            {"REDIRECT_PORT", "0"},
            {"TLS_CERT_FILE", scratch("first.crt.pem")},
            {"TLS_KEY_FILE", scratch("first.key.pem")}};
  }

  RunningServer server_;
};

// Whether this environment allows sockets; the examples listen on their own.
bool exampleCanRun() {
  const int probe = socket(AF_INET, SOCK_STREAM, 0);
  if (probe < 0 && (errno == EPERM || errno == EACCES)) {
    MESSAGE("skipped: socket() is not permitted here (EPERM or EACCES)");
    return false;
  }
  REQUIRE(probe >= 0);
  ::close(probe);
  return true;
}

std::string formPost(const std::string &path, const std::string &body) {
  return "POST " + path +
         " HTTP/1.1\r\nHost: x\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: " +
         std::to_string(body.size()) + "\r\n\r\n" + body;
}

// The <li> of the todo page for todo `id` titled `title` (escaped), done or not.
std::string todoItem(int id, const std::string &title, bool done) {
  const std::string route = "/todos/" + std::to_string(id);
  return std::string(done ? "<li class=\"done\">" : "<li>") + "<form method=\"post\" action=\"" + route +
         "/toggle\" data-ps-target=\"todos\"><button type=\"submit\">" + (done ? "Undo" : "Done") +
         "</button></form><span>" + title + "</span><form method=\"post\" action=\"" + route +
         "/delete\" data-ps-target=\"todos\"><button type=\"submit\">Delete</button></form></li>";
}

std::string todoList(const std::string &items) {
  return "<ul id=\"todos\">" + items + "</ul></body></html>";
}

// The redirect listener of an example answers 301 to its HTTPS port.
void checkRedirect(const ExampleServer &example) {
  Client visitor;
  REQUIRE(visitor.connectTcp(example.redirectPort));
  REQUIRE(visitor.writePlain("GET /todos?x=1 HTTP/1.1\r\nHost: localhost:" + std::to_string(example.redirectPort) +
                             "\r\n\r\n"));
  const std::string answer = visitor.readPlainAll();
  CHECK_MESSAGE(answer.rfind("HTTP/1.1 301 Moved Permanently\r\n", 0) == 0, answer);
  CHECK_MESSAGE(answer.find("Location: https://localhost:" + std::to_string(example.httpsPort) + "/todos?x=1\r\n") !=
                    std::string::npos,
                answer);
}

void todoWebOverHttps(Backend backend) {
  if (!exampleCanRun()) {
    return;
  }
  ExampleServer example(backend, "todo_web");
  if (example.httpsPort <= 0) {
    example.server().finish();
    FAIL("the server announced no ports: " << example.server().log() << example.server().vmError());
  }
  Client client;
  connectTls(client, example.httpsPort);
  const std::string empty = client.request(get("/"));
  CHECK_MESSAGE(empty.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, empty);
  CHECK_MESSAGE(empty.find("\r\nContent-Type: text/html; charset=utf-8\r\n") != std::string::npos,
                empty);
  CHECK_MESSAGE(bodyOf(empty).find(todoList("")) != std::string::npos, empty);
  const std::string added = client.request(formPost("/todos", "title=Buy+milk+%26+%3Ceggs%3E"));
  CHECK_MESSAGE(added.rfind("HTTP/1.1 303 See Other\r\nLocation: /\r\n", 0) == 0, added);
  client.request(formPost("/todos", "title=Walk"));
  const std::string first = todoItem(1, "Buy milk &amp; &lt;eggs&gt;", false);
  CHECK_MESSAGE(bodyOf(client.request(get("/"))).find(todoList(first + todoItem(2, "Walk", false))) != std::string::npos,
                client.error());
  client.request(formPost("/todos/1/toggle", ""));
  client.request(formPost("/todos/2/delete", ""));
  const std::string firstDone = todoItem(1, "Buy milk &amp; &lt;eggs&gt;", true);
  CHECK_MESSAGE(bodyOf(client.request(get("/"))).find(todoList(firstDone)) != std::string::npos, client.error());
  // Two visitors count their visits apart: the page sets a Secure session cookie, and a request with it goes on
  // counting that session.
  const std::string cookiePrefix = "Set-Cookie: sid=";
  const auto sessionOf = [&](const std::string &response) {
    const size_t at = response.find(cookiePrefix);
    return at == std::string::npos ? std::string() : response.substr(at + cookiePrefix.size(), 32);
  };
  const auto visit = [&](const std::string &id) {
    return client.request("GET / HTTP/1.1\r\nHost: localhost\r\n" +
                          (id.empty() ? std::string() : "Cookie: sid=" + id + "\r\n") + "\r\n");
  };
  const auto counted = [&](const std::string &response, int count) {
    return bodyOf(response).find("<p>Visits in this session: " + std::to_string(count) + "</p>") !=
           std::string::npos;
  };
  const std::string visitA1 = visit("");
  const std::string idA = sessionOf(visitA1);
  CHECK_MESSAGE(idA.size() == 32, visitA1);
  CHECK_MESSAGE(visitA1.find(cookiePrefix + idA + "; Path=/; HttpOnly; SameSite=Lax; Secure\r\n") !=
                    std::string::npos,
                visitA1);
  CHECK_MESSAGE(counted(visitA1, 1), visitA1);
  CHECK(counted(visit(idA), 2));
  const std::string visitB1 = visit("");
  const std::string idB = sessionOf(visitB1);
  CHECK_MESSAGE((idB.size() == 32 && idB != idA && counted(visitB1, 1)), visitB1);
  CHECK(counted(visit(idA), 3));
  CHECK(counted(visit(idB), 2));
  // The fragment script, a fixed asset of about 5 KB: several TLS records.
  const std::string script = client.request(get("/_web/app.js"));
  const std::string asset = readFile(SourceDir + "/stdlib/std/web/app.js");
  CHECK(!asset.empty());
  CHECK(bodyOf(script) == asset);
  // The script's fetch of a Done button: the list's items alone, replacing the old list in place.
  const std::string fragment = client.request(
      "POST /todos/1/toggle HTTP/1.1\r\nHost: x\r\nContent-Type: application/x-www-form-urlencoded;charset=UTF-8\r\n"
      "X-PrimeStruct-Fragment: todos\r\nContent-Length: 0\r\n\r\n");
  CHECK_MESSAGE(fragment.find("X-PrimeStruct-Fragment: todos\r\n") != std::string::npos, fragment);
  CHECK(bodyOf(fragment) == first);
  client.close();
  checkRedirect(example);
  CHECK_MESSAGE(example.server().finish() == 0, example.server().vmError());
  const std::string requestLog = example.server().log();
  CHECK_MESSAGE(requestLog.find("POST /todos/1/toggle 303 ") != std::string::npos, requestLog);
}

void helloButtonOverHttps(Backend backend) {
  if (!exampleCanRun()) {
    return;
  }
  ExampleServer example(backend, "hello_button");
  if (example.httpsPort <= 0) {
    example.server().finish();
    FAIL("the server announced no ports: " << example.server().log() << example.server().vmError());
  }
  Client client;
  connectTls(client, example.httpsPort);
  const std::string head =
      "<!doctype html><html><head><meta charset=\"utf-8\"><title>Hello</title></head><body><h1>Hello, button</h1>";
  const std::string button =
      "<form method=\"post\" action=\"/_on/hello/click\"><button type=\"submit\">Say hello</button></form></body></html>";
  const std::string click =
      "POST /_on/hello/click HTTP/1.1\r\nHost: x\r\nReferer: http://x/\r\nContent-Type: "
      "application/x-www-form-urlencoded\r\nContent-Length: 0\r\n\r\n";
  CHECK(bodyOf(client.request(get("/"))) == head + button);
  const std::string first = client.request(click);
  CHECK_MESSAGE(first.rfind("HTTP/1.1 303 See Other\r\nLocation: /\r\n", 0) == 0, first);
  CHECK(bodyOf(client.request(get("/"))) == head + "<p>Hello!</p>" + button);
  client.request(click);
  CHECK_MESSAGE(bodyOf(client.request(get("/"))) ==
                    head + "<p>Hello!</p><p>Hello again! That makes 2.</p>" + button,
                client.error());
  client.close();
  checkRedirect(example);
  CHECK_MESSAGE(example.server().finish() == 0, example.server().vmError());
}

} // namespace

TEST_CASE("serve on the VM answers HTTPS over a kept connection with HSTS and a Secure cookie") {
  answersOverAKeptConnection(Backend::Vm, "serve");
}

TEST_CASE("serve on the VM sends no HSTS header unless asked") {
  sendsNoHstsByDefault(Backend::Vm);
}

TEST_CASE("serve on the VM redirects plain HTTP to the HTTPS address") {
  redirectsPlainHttp(Backend::Vm, "serve");
}

TEST_CASE("serve on the VM answers ACME challenges on the redirect listener") {
  answersAcmeChallenges(Backend::Vm, "serve");
}

TEST_CASE("the redirect on the VM leaves out port 443 from the address") {
  redirectsToThePublicPort(Backend::Vm);
}

TEST_CASE("a silent or plain-HTTP client of serve does not block an HTTPS client on the VM") {
  slowAndPlainClientsDoNotBlockOthers(Backend::Vm, "serve");
}

TEST_CASE("the todo_web example serves HTTPS on the VM") {
  todoWebOverHttps(Backend::Vm);
}

TEST_CASE("the hello_button example serves HTTPS on the VM") {
  helloButtonOverHttps(Backend::Vm);
}

// The optexe cases share one build of the fixture with the shims and OpenSSL.
TEST_CASE("serve through optexe answers HTTPS over a kept connection with HSTS and a Secure cookie") {
  answersOverAKeptConnection(Backend::Optexe, "serve");
}

TEST_CASE("serveWorkers through optexe answers HTTPS over a kept connection with HSTS and a Secure cookie") {
  answersOverAKeptConnection(Backend::Optexe, "workers");
}

TEST_CASE("serveWorkers through optexe sends no HSTS header unless asked") {
  sendsNoHstsByDefault(Backend::Optexe);
}

TEST_CASE("serve through optexe redirects plain HTTP to the HTTPS address") {
  redirectsPlainHttp(Backend::Optexe, "serve");
}

TEST_CASE("serveWorkers through optexe redirects plain HTTP to the HTTPS address") {
  redirectsPlainHttp(Backend::Optexe, "workers");
}

TEST_CASE("serve through optexe answers ACME challenges on the redirect listener") {
  answersAcmeChallenges(Backend::Optexe, "serve");
}

TEST_CASE("serveWorkers through optexe answers ACME challenges on the redirect listener") {
  answersAcmeChallenges(Backend::Optexe, "workers");
}

TEST_CASE("the redirect through optexe leaves out port 443 from the address") {
  redirectsToThePublicPort(Backend::Optexe);
}

TEST_CASE("a silent or plain-HTTP client of serve does not block an HTTPS client through optexe") {
  slowAndPlainClientsDoNotBlockOthers(Backend::Optexe, "serve");
}

TEST_CASE("a silent or plain-HTTP client of serveWorkers does not block an HTTPS client through optexe") {
  slowAndPlainClientsDoNotBlockOthers(Backend::Optexe, "workers");
}

TEST_CASE("the todo_web example serves HTTPS through optexe") {
  todoWebOverHttps(Backend::Optexe);
}

TEST_CASE("the hello_button example serves HTTPS through optexe") {
  helloButtonOverHttps(Backend::Optexe);
}

TEST_SUITE_END();
