// Server-side TLS of /std/net (docs/spec/stdlib-reference.md, Network): tests/fixtures/host_calls/tls_server.prime runs
// as the server, on the VM with the real shims bound as its host functions and as an optexe program linked with them,
// and this file is the client, over OpenSSL. Certificates are made here, in memory, when the tests run.
//
// Nothing waits for a time to pass. The test makes the listening socket (so no port is guessed), the server and the
// client take turns by the bytes they exchange, and every wait in either has a 30 s timeout that only guards against a
// hang. This binary exists only where OpenSSL 3 was found at configure time (scripts/dev/openssl3_flags.sh); elsewhere
// ctest reports the TLS entry as skipped with the reason.
#include "primec/ir/Ir.h"
#include "primec/ir/IrPreparation.h"
#include "primec/pipeline/CompilePipeline.h"
#include "primec/runtime/Vm.h"
#include "primec/runtime/VmHost.h"
#include "primec/support/Options.h"
#include "primec/support/ProgressBeat.h"
#include "tests/support/TestScratch.h"

#include "tests/unit/backend_host/tls_test_support.h"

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

using namespace primec;

TEST_SUITE_BEGIN("primestruct.backend.tls");

namespace {

using namespace tlstest;

const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Fixture = SourceDir + "/tests/fixtures/host_calls/tls_server.prime";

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

// The fixture compiled once for every VM case.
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

// The fixture built with optexe and the shims once for every optexe case.
const std::string &optexeProgram() {
  static std::string program;
  if (program.empty()) {
    program = buildWithTls(Fixture, "tls_server");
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
        HostState state;
        const VmHostFunctions hosts = makeHosts(environment_, state);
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
