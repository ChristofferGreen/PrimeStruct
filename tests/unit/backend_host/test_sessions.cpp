// /std/http/sessions (docs/spec/stdlib-reference.md): the session store on the VM and optexe. The fixture
// tests/fixtures/http/sessions.prime passes the time to every check that depends on it. On the VM the random source
// and the clock are scripted host bindings (the VM has no entropy or clock of its own); through optexe the program
// links the /std/os shim, so the ids come from the operating system.
#include "primec/ir/Ir.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/runtime/Vm.h"
#include "primec/runtime/VmHost.h"
#include "primec/support/Options.h"
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

using namespace primec;

TEST_SUITE_BEGIN("primestruct.backend.sessions");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Fixture = SourceDir + "/tests/fixtures/http/sessions.prime";
const std::string HandlerFixture = SourceDir + "/tests/fixtures/http/session_handlers.prime";
const std::string ServerFixture = SourceDir + "/tests/fixtures/http/sessions_server.prime";

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("sessions");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) { return "'" + text + "'"; }

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

bool compileFixtureForVm(IrModule &module, std::string &error, const std::string &path = Fixture) {
  Options options;
  options.emitKind = "vm";
  options.inputPath = path;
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
  if (!prepareIrModule(output.program, semanticProgram, options, IrValidationTarget::Vm, module,
                       failure, &output.expandedSource)) {
    error = failure.message;
    return false;
  }
  return true;
}

// The clock stands still at this time.
constexpr int64_t ClockMs = 5000;

// The random source: every call writes bytes that differ from the call before, the same on every run.
VmHostFunctions scriptedHosts() {
  VmHostFunctions hosts;
  VmHostBinding random;
  random.parameters = {IrHostValueKind::BytePointer, IrHostValueKind::U64};
  random.returnKind = IrHostValueKind::I32;
  random.invoke = [calls = uint64_t{0}](const uint64_t *args, uint64_t &result,
                                        std::string &) mutable {
    uint8_t *buffer = reinterpret_cast<uint8_t *>(static_cast<uintptr_t>(args[0]));
    ++calls;
    for (uint64_t index = 0; index < args[1]; ++index) {
      buffer[index] = static_cast<uint8_t>(calls * 37 + index * 11 + (calls >> 3));
    }
    result = 0;
    return true;
  };
  hosts.bind("ps_os_random_bytes", std::move(random));
  VmHostBinding clock;
  clock.returnKind = IrHostValueKind::I64;
  clock.invoke = [](const uint64_t *, uint64_t &result, std::string &) {
    result = static_cast<uint64_t>(ClockMs);
    return true;
  };
  hosts.bind("ps_os_monotonic_ms", std::move(clock));
  return hosts;
}
} // namespace

TEST_CASE("the session store keeps data by id and drops idle sessions on the VM") {
  IrModule module;
  std::string error;
  REQUIRE_MESSAGE(compileFixtureForVm(module, error), error);
  Vm vm;
  uint64_t code = 0;
  const VmHostFunctions hosts = scriptedHosts();
  const bool ok = vm.execute(module, code, error, std::vector<std::string_view>{"prog"}, hosts);
  REQUIRE_MESSAGE(ok, error);
  CHECK_MESSAGE(code == 0, "sessions case " << code << " failed (tests/fixtures/http/sessions.prime)");
}

TEST_CASE("the session store keeps data by id and drops idle sessions through optexe") {
  const std::string exe = scratch("sessions");
  const std::string log = exe + ".log";
  const std::string osShim = SourceDir + "/stdlib/std/os/os_posix.cpp";
  const int status = run(shellQuote(Primec) + " --emit=optexe " + shellQuote(Fixture) + " -o " +
                         shellQuote(exe) + " --link-arg " + shellQuote(osShim) + " > " +
                         shellQuote(log) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  const int failed = run(shellQuote(exe));
  CHECK_MESSAGE(failed == 0,
                "sessions case " << failed << " failed (tests/fixtures/http/sessions.prime)");
}

namespace {
// Builds `source` with --emit=optexe and the net and os shims; returns the executable.
std::string buildWithShims(const std::string &source, const std::string &name) {
  const std::string exe = scratch(name);
  const std::string log = exe + ".log";
  const std::string netShim = SourceDir + "/stdlib/std/net/native/net_shim.cpp";
  const std::string osShim = SourceDir + "/stdlib/std/os/os_posix.cpp";
  const int status = run(shellQuote(Primec) + " --emit=optexe " + shellQuote(source) + " -o " +
                         shellQuote(exe) + " --link-arg " + shellQuote(netShim) + " --link-arg " +
                         shellQuote(osShim) + " > " + shellQuote(log) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  return exe;
}

bool socketsPermitted() {
  const int probe = socket(AF_INET, SOCK_STREAM, 0);
  if (probe < 0) {
    return !(errno == EPERM || errno == EACCES);
  }
  close(probe);
  return true;
}

struct Server {
  pid_t pid = -1;
  int port = 0;
  std::string errors;
};

// Starts `exe` with MODE and IDLE_MS set and waits for "listening on <port>".
Server startServer(const std::string &exe, const std::string &mode, const std::string &idleMs) {
  Server server;
  // A fresh file for each server: the port is read from it, and an old "listening on" line must not be taken for
  // this server's.
  static int started = 0;
  server.errors = exe + "." + std::to_string(++started) + ".err";
  {
    std::ofstream(server.errors, std::ios::binary | std::ios::trunc);
  }
  server.pid = fork();
  REQUIRE(server.pid >= 0);
  if (server.pid == 0) {
    const int errorFd = open(server.errors.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    dup2(errorFd, STDERR_FILENO);
    setenv("MODE", mode.c_str(), 1);
    setenv("IDLE_MS", idleMs.c_str(), 1);
    execl(exe.c_str(), exe.c_str(), static_cast<char *>(nullptr));
    _exit(127);
  }
  for (int attempt = 0; attempt < 400 && server.port == 0; ++attempt) {
    const std::string text = readFile(server.errors);
    const size_t at = text.find("listening on ");
    if (at != std::string::npos && text.find('\n', at) != std::string::npos) {
      server.port = std::atoi(text.c_str() + at + 13);
    } else {
      int status = 0;
      if (waitpid(server.pid, &status, WNOHANG) == server.pid) {
        server.pid = -1;
        server.port = -1;
        break;
      }
      usleep(25000);
    }
  }
  return server;
}

int stopServer(Server &server) {
  if (server.pid <= 0) {
    return 0;
  }
  kill(server.pid, SIGTERM);
  int status = 0;
  REQUIRE(waitpid(server.pid, &status, 0) == server.pid);
  server.pid = -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// A GET of `path` on a new connection, with the session cookie `cookie` when it is not empty; the whole response.
std::string get(int port, const std::string &path, const std::string &cookie) {
  const int client = socket(AF_INET, SOCK_STREAM, 0);
  if (client < 0) {
    return "socket failed";
  }
  timeval timeout = {};
  timeout.tv_sec = 5;
  setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
  setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));
  sockaddr_in address = {};
  address.sin_family = AF_INET;
  address.sin_port = htons(static_cast<uint16_t>(port));
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  if (connect(client, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
    close(client);
    return "connect failed";
  }
  std::string request = "GET " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n";
  if (!cookie.empty()) {
    request += "Cookie: sid=" + cookie + "\r\n";
  }
  request += "\r\n";
  send(client, request.data(), request.size(), 0);
  std::string response;
  char buffer[512];
  ssize_t count = 0;
  while ((count = recv(client, buffer, sizeof(buffer), 0)) > 0) {
    response.append(buffer, static_cast<size_t>(count));
  }
  close(client);
  return response;
}

std::string bodyOf(const std::string &response) {
  const size_t at = response.find("\r\n\r\n");
  return at == std::string::npos ? std::string("no body: ") + response : response.substr(at + 4);
}

// The id in the Set-Cookie header of `response`, or "".
std::string issuedId(const std::string &response) {
  const std::string prefix = "Set-Cookie: sid=";
  const size_t at = response.find(prefix);
  return at == std::string::npos ? std::string() : response.substr(at + prefix.size(), 32);
}

bool hasSessionFlags(const std::string &response, const std::string &id) {
  return response.find("Set-Cookie: sid=" + id + "; Path=/; HttpOnly; SameSite=Lax\r\n") !=
         std::string::npos;
}

const std::string &sessionsServerExe() {
  static const std::string exe = buildWithShims(ServerFixture, "sessions_server");
  return exe;
}

// The flow of a visitor under `mode`: a first request gets a cookie, later ones with it reach the same data.
void checkLiveFlow(const std::string &mode) {
  if (!socketsPermitted()) {
    MESSAGE("skipped: socket() is not permitted here (EPERM or EACCES)");
    return;
  }
  Server server = startServer(sessionsServerExe(), mode, "1800000");
  if (server.port < 0 && readFile(server.errors).find("not permitted") != std::string::npos) {
    MESSAGE("skipped: the server may not listen here");
    return;
  }
  REQUIRE_MESSAGE(server.port > 0, readFile(server.errors));
  const std::string first = get(server.port, "/visit", "");
  const std::string id = issuedId(first);
  CHECK_MESSAGE((id.size() == 32 && hasSessionFlags(first, id)), first);
  CHECK_MESSAGE(bodyOf(first) == "1", first);
  const std::string second = get(server.port, "/visit", id);
  CHECK_MESSAGE((bodyOf(second) == "2" && second.find("Set-Cookie") == std::string::npos), second);
  // A view sees the data, and sets no cookie.
  const std::string seen = get(server.port, "/peek", id);
  CHECK_MESSAGE((bodyOf(seen) == "2" && seen.find("Set-Cookie") == std::string::npos), seen);
  const std::string unseen = get(server.port, "/peek", "");
  CHECK_MESSAGE((bodyOf(unseen) == "none" && unseen.find("Set-Cookie") == std::string::npos),
                unseen);
  // A forged cookie gets a new session.
  const std::string forged = get(server.port, "/visit", "00000000000000000000000000000000");
  const std::string forgedId = issuedId(forged);
  CHECK_MESSAGE((bodyOf(forged) == "1" && forgedId.size() == 32 && forgedId != id &&
                 hasSessionFlags(forged, forgedId)),
                forged);
  CHECK_MESSAGE(bodyOf(get(server.port, "/visit", id)) == "3", "the first session is unchanged");
  CHECK(stopServer(server) == 0);
}
} // namespace

TEST_CASE("session handlers open and find sessions on the VM") {
  IrModule module;
  std::string error;
  REQUIRE_MESSAGE(compileFixtureForVm(module, error, HandlerFixture), error);
  Vm vm;
  uint64_t code = 0;
  const VmHostFunctions hosts = scriptedHosts();
  const bool ok = vm.execute(module, code, error, std::vector<std::string_view>{"prog"}, hosts);
  REQUIRE_MESSAGE(ok, error);
  CHECK_MESSAGE(code == 0,
                "case " << code << " failed (tests/fixtures/http/session_handlers.prime)");
}

TEST_CASE("session handlers open and find sessions through optexe") {
  const std::string exe = buildWithShims(HandlerFixture, "session_handlers");
  const int failed = run(shellQuote(exe));
  CHECK_MESSAGE(failed == 0,
                "case " << failed << " failed (tests/fixtures/http/session_handlers.prime)");
}

TEST_CASE("open in a read-only view is a compile error on the VM") {
  std::string source = readFile(HandlerFixture);
  const std::string find = "  [i32] slot{site.sessions.find(request)}\n";
  const size_t at = source.find(find);
  REQUIRE(at != std::string::npos);
  source.replace(at,
                 find.size(),
                 "  [Reference<Visits> mut] bad{site.sessions.open(request, response)}\n" + find);
  const std::string path = scratch("session_view_open.prime");
  {
    std::ofstream file(path, std::ios::binary);
    file << source;
  }
  IrModule module;
  std::string error;
  CHECK_FALSE(compileFixtureForVm(module, error, path));
  CHECK_MESSAGE((error.find("site.sessions.open") != std::string::npos &&
                 error.find("read-only parameter") != std::string::npos),
                error);
}

// A copy of the session's data bound as another struct type is refused in semantic validation, naming both types.
TEST_CASE("a view that binds the session's data as another struct is a compile error on the VM") {
  std::string source = readFile(ServerFixture);
  const std::string copyLine = "  [Visits] held{site.sessions.read(slot)}\n";
  const size_t at = source.find(copyLine);
  REQUIRE(at != std::string::npos);
  const size_t useEnd = source.find('\n', at + copyLine.size());
  REQUIRE(useEnd != std::string::npos);
  source.replace(at,
                 useEnd + 1 - at,
                 "  [SessionConfig] held{site.sessions.read(slot)}\n"
                 "  response.body.appendI64(held.idleMs)\n");
  const std::string path = scratch("session_view_copy_mismatch.prime");
  {
    std::ofstream file(path, std::ios::binary);
    file << source;
  }
  IrModule module;
  std::string error;
  CHECK_FALSE(compileFixtureForVm(module, error, path));
  CHECK_MESSAGE((error.find("binding initializer type mismatch") != std::string::npos &&
                 error.find("SessionConfig") != std::string::npos &&
                 error.find("Visits") != std::string::npos),
                error);
}

TEST_CASE("session cookies reach the same data over loopback through optexe under serve") {
  checkLiveFlow("serve");
}

TEST_CASE("session cookies reach the same data over loopback through optexe under serveWorkers") {
  checkLiveFlow("workers");
}

TEST_CASE("an expired session cookie gets a new session over loopback through optexe") {
  if (!socketsPermitted()) {
    MESSAGE("skipped: socket() is not permitted here (EPERM or EACCES)");
    return;
  }
  for (const char *mode : {"serve", "workers"}) {
    Server server = startServer(sessionsServerExe(), mode, "-1");
    if (server.port < 0 && readFile(server.errors).find("not permitted") != std::string::npos) {
      MESSAGE("skipped: the server may not listen here");
      return;
    }
    REQUIRE_MESSAGE(server.port > 0, readFile(server.errors));
    const std::string first = get(server.port, "/visit", "");
    const std::string id = issuedId(first);
    REQUIRE_MESSAGE(id.size() == 32,
                    mode << ": " << first << " port " << server.port << " "
                         << readFile(server.errors));
    const std::string second = get(server.port, "/visit", id);
    const std::string secondId = issuedId(second);
    CHECK_MESSAGE((bodyOf(second) == "1" && secondId.size() == 32 && secondId != id), second);
    CHECK_MESSAGE(bodyOf(get(server.port, "/peek", secondId)) == "none", mode);
    CHECK(stopServer(server) == 0);
  }
}

// A view that binds a copy of the session's data (`[Visits] held{site.sessions.read(slot)}`) copies a place: the
// session keeps its own String vector, so 80 copies (8 clients at once under 4 workers) all see it and the server
// stays up.
TEST_CASE(
    "views copy a session's data many at once over loopback through optexe under serveWorkers") {
  if (!socketsPermitted()) {
    MESSAGE("skipped: socket() is not permitted here (EPERM or EACCES)");
    return;
  }
  Server server = startServer(sessionsServerExe(), "workers", "1800000");
  if (server.port < 0 && readFile(server.errors).find("not permitted") != std::string::npos) {
    MESSAGE("skipped: the server may not listen here");
    return;
  }
  REQUIRE_MESSAGE(server.port > 0, readFile(server.errors));
  const std::string id = issuedId(get(server.port, "/visit", ""));
  REQUIRE(id.size() == 32);
  std::vector<std::string> answers(80);
  std::vector<std::thread> clients;
  for (size_t client = 0; client < 8; ++client) {
    clients.emplace_back([&answers, &id, client, port = server.port]() {
      for (size_t k = 0; k < 10; ++k) {
        answers[client * 10 + k] = bodyOf(get(port, "/copy", id));
      }
    });
  }
  for (std::thread &client : clients) {
    client.join();
  }
  for (const std::string &answer : answers) {
    CHECK_MESSAGE(answer == "6101", answer);
  }
  CHECK_MESSAGE(bodyOf(get(server.port, "/visit", id)) == "2", "the session's data is unchanged");
  CHECK_MESSAGE(stopServer(server) == 0, readFile(server.errors));
}

TEST_SUITE_END();
