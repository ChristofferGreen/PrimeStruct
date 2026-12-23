// The ACME client of /std/acme (docs/spec/stdlib-reference.md, ACME). Four kinds of case:
//  * the shim's cryptography, called directly and checked with OpenSSL;
//  * tests/fixtures/http/acme_units.prime, the pieces that need no authority, on the VM and as an optexe program;
//  * tests/fixtures/http/acme_nonce.prime against a scripted authority in this file that answers `badNonce`, on the VM
//    and as an optexe program: the retry with the rejection's nonce, and the give-up after the retries;
//  * tests/fixtures/http/acme_server.prime against Pebble (Let's Encrypt's test ACME server): a TLS server that gets its
//    certificate from Pebble over HTTP-01 (Pebble connects to a listening socket this test made, so no port is guessed),
//    is stopped and started again to reuse the stored certificate, renews at two thirds of the lifetime and swaps the new
//    certificate into the running context, and keeps the old one when a renewal fails.
// Pebble is found through the environment variable PEBBLE_BIN (scripts/dev/run_with_pebble.sh sets it, and ends the CTest entry
// with "skipped" when Pebble is not installed); run without it, the Pebble cases say so and pass.
//
// Nothing waits for a time to pass. The clock the fixture renews by is a file this test writes, the programs and Pebble
// are waited for by what they log or accept, and every wait has a hang guard that only fails a test that would hang. Pebble
// runs with PEBBLE_VA_NOSLEEP=1 and PEBBLE_WFE_NONCEREJECT=0 so that nothing in it is random. This binary exists only where
// OpenSSL 3 was found at configure time (scripts/dev/openssl3_flags.sh).
#include "tests/unit/backend_host/acme_test_support.h"

#include "third_party/doctest.h"

#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <thread>
#include <vector>

extern char **environ;

using namespace primec;

TEST_SUITE_BEGIN("primestruct.backend.acme");

namespace {

using namespace tlstest;

const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string UnitsFixture = SourceDir + "/tests/fixtures/http/acme_units.prime";
const std::string ServerFixture = SourceDir + "/tests/fixtures/http/acme_server.prime";

constexpr auto HangGuard = std::chrono::seconds(120);

// ---- helpers ----

std::string base64urlDecode(const std::string &text) {
  std::string padded = text;
  std::replace(padded.begin(), padded.end(), '-', '+');
  std::replace(padded.begin(), padded.end(), '_', '/');
  while (padded.size() % 4 != 0) {
    padded += '=';
  }
  std::string bytes(padded.size(), '\0');
  const int count = EVP_DecodeBlock(reinterpret_cast<unsigned char *>(bytes.data()),
                                    reinterpret_cast<const unsigned char *>(padded.data()),
                                    static_cast<int>(padded.size()));
  REQUIRE(count >= 0);
  size_t length = static_cast<size_t>(count);
  for (size_t index = 0; index < 2 && !padded.empty() && padded[padded.size() - 1 - index] == '=';
       ++index) {
    --length;
  }
  bytes.resize(length);
  return bytes;
}

std::string base64urlEncode(const std::string &bytes) {
  std::string text(((bytes.size() + 2) / 3) * 4 + 1, '\0');
  const int count = EVP_EncodeBlock(reinterpret_cast<unsigned char *>(text.data()),
                                    reinterpret_cast<const unsigned char *>(bytes.data()),
                                    static_cast<int>(bytes.size()));
  text.resize(static_cast<size_t>(count));
  std::replace(text.begin(), text.end(), '+', '-');
  std::replace(text.begin(), text.end(), '/', '_');
  while (!text.empty() && text.back() == '=') {
    text.pop_back();
  }
  return text;
}

// The text a shim function wrote, `length` bytes at the start of `buffer`; fails the test on a negative code.
std::string textOfResult(const std::vector<uint8_t> &buffer, int64_t length) {
  REQUIRE(length >= 0);
  return std::string(reinterpret_cast<const char *>(buffer.data()), static_cast<size_t>(length));
}

// An EVP_PKEY from PEM, or null.
EVP_PKEY *keyFromPem(const std::string &pem) {
  BIO *bio = BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size()));
  EVP_PKEY *key = PEM_read_bio_PrivateKey(bio, nullptr, nullptr, nullptr);
  BIO_free(bio);
  return key;
}

// The first certificate of PEM text, or null.
X509 *leafFromPem(const std::string &pem) {
  BIO *bio = BIO_new_mem_buf(pem.data(), static_cast<int>(pem.size()));
  X509 *certificate = PEM_read_bio_X509(bio, nullptr, nullptr, nullptr);
  BIO_free(bio);
  return certificate;
}

int64_t epochSecondsOf(const ASN1_TIME *moment) {
  tm parts = {};
  REQUIRE(ASN1_TIME_to_tm(moment, &parts) == 1);
  return static_cast<int64_t>(timegm(&parts));
}

struct StoredCertificate {
  std::string keyPem;
  std::string chainPem;
  std::string fingerprint;
  int64_t notBefore = 0;
  int64_t notAfter = 0;
  int certificates = 0;
};

// The `server.pem` of a state folder: the private key, then the chain.
StoredCertificate storedCertificate(const std::string &state) {
  const std::string pair = readFile(state + "/server.pem");
  const std::string marker = "-----BEGIN CERTIFICATE-----";
  const size_t at = pair.find(marker);
  REQUIRE_MESSAGE(at != std::string::npos, "no certificate in " << state << "/server.pem");
  StoredCertificate stored;
  stored.keyPem = pair.substr(0, at);
  stored.chainPem = pair.substr(at);
  X509 *leaf = leafFromPem(stored.chainPem);
  REQUIRE(leaf != nullptr);
  stored.fingerprint = fingerprintOf(leaf);
  stored.notBefore = epochSecondsOf(X509_get0_notBefore(leaf));
  stored.notAfter = epochSecondsOf(X509_get0_notAfter(leaf));
  X509_free(leaf);
  for (size_t found = stored.chainPem.find(marker); found != std::string::npos;
       found = stored.chainPem.find(marker, found + 1)) {
    ++stored.certificates;
  }
  return stored;
}

// A file written so that a reader sees none of it or all of it.
void writeAtomically(const std::string &path, const std::string &text) {
  const std::string temporary = path + ".tmp";
  std::ofstream(temporary, std::ios::binary | std::ios::trunc) << text;
  std::filesystem::rename(temporary, path);
}

// A TCP port nothing listens on now (another process may take it before it is used: a collision fails the test loudly).
int freePort() {
  Listener listener;
  REQUIRE(listener.fd >= 0);
  return listener.port;
}

// A fresh state folder for one scenario.
std::string stateFolder(const std::string &name) {
  const std::string path = scratch(name);
  std::filesystem::remove_all(path);
  return path;
}

// ---- the programs ----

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

const std::string &optexeOf(const std::string &path, const std::string &name) {
  static std::map<std::string, std::string> programs;
  auto found = programs.find(path);
  if (found == programs.end()) {
    found = programs.emplace(path, buildWithTls(path, name)).first;
  }
  return found->second;
}

bool socketsPermitted(const Listener &listener) {
  if (listener.fd >= 0) {
    return true;
  }
  MESSAGE("skipped: this environment does not allow sockets: " << strerror(listener.error));
  return false;
}

// A fixture program running on the VM (in a thread, with the real shims) or as an optexe process, with its log.
// `environment` is what the program reads with `envOr`.
class RunningProgram {
public:
  // `arguments` follow the program's name on an optexe program's command line (the VM runs without any).
  RunningProgram(Backend backend,
                 const std::string &program,
                 Environment environment,
                 const std::vector<std::string> &arguments = {})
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
        ended_ = true;
      });
      return;
    }
    int pipeEnds[2] = {-1, -1};
    REQUIRE(pipe(pipeEnds) == 0);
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
    std::vector<char *> command = {const_cast<char *>(program.c_str())};
    for (const std::string &argument : arguments) {
      command.push_back(const_cast<char *>(argument.c_str()));
    }
    command.push_back(nullptr);
    if (posix_spawn(&pid_, program.c_str(), &actions, nullptr, command.data(), pointers.data()) !=
        0) {
      pid_ = -1;
    }
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipeEnds[1]);
    errorFd_ = pipeEnds[0];
    REQUIRE(pid_ > 0);
    thread_ = std::thread([this] {
      char buffer[512];
      ssize_t got = 0;
      while ((got = ::read(errorFd_, buffer, sizeof(buffer))) > 0) {
        std::lock_guard<std::mutex> lock(mutex_);
        captured_.append(buffer, static_cast<size_t>(got));
      }
      ended_ = true;
    });
  }

  RunningProgram(const RunningProgram &) = delete;
  RunningProgram &operator=(const RunningProgram &) = delete;
  ~RunningProgram() {
    stop();
    if (errorFd_ >= 0) {
      ::close(errorFd_);
    }
  }

  // Everything the program has logged so far (/std/os `logLine`; stderr for optexe).
  std::string log() {
    if (backend_ == Backend::Vm) {
      std::lock_guard<std::mutex> lock(state_.mutex);
      return state_.log;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    return captured_;
  }

  int count(const std::string &text) {
    const std::string whole = log();
    int found = 0;
    for (size_t at = whole.find(text); at != std::string::npos; at = whole.find(text, at + 1)) {
      ++found;
    }
    return found;
  }

  // Waits until `text` has been logged `times` times; false when the program ended first or the hang guard ran out.
  bool waitFor(const std::string &text, int times = 1) {
    const auto deadline = std::chrono::steady_clock::now() + HangGuard;
    auto lastBeat = std::chrono::steady_clock::now();
    while (count(text) < times) {
      if (ended_ || std::chrono::steady_clock::now() > deadline) {
        return false;
      }
      if (std::chrono::steady_clock::now() - lastBeat > std::chrono::seconds(1)) {
        beat("waiting for \"" + text + "\"");
        lastBeat = std::chrono::steady_clock::now();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return true;
  }

  bool ended() const {
    return ended_;
  }

  // Stops the program (the stop flag on the VM, SIGTERM for optexe) and returns its exit code, or -1.
  int stop() {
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
    }
    if (thread_.joinable()) {
      thread_.join();
    }
    return exitCode_;
  }

  const std::string &vmError() const {
    return vmError_;
  }

private:
  Backend backend_;
  Environment environment_;
  HostState state_;
  std::thread thread_;
  std::mutex mutex_;
  std::atomic<bool> ended_{false};
  pid_t pid_ = -1;
  int errorFd_ = -1;
  std::atomic<int> exitCode_{-1};
  std::string captured_;
  std::string vmError_;
};

// ---- Pebble ----

// A Pebble process listening on loopback ports this test picked. It is started with the PID this class holds and stopped
// with it; nothing else is touched.
class Pebble {
public:
  // `challengePort`: where Pebble connects to validate HTTP-01 (the test's listening socket).
  Pebble(int challengePort, const std::string &binary) {
    const Credentials credentials =
        makeCredentials("pebble test server", "DNS:localhost,IP:127.0.0.1");
    port_ = freePort();
    const int management = freePort();
    const int alpn = freePort();
    certificatePath_ = scratch("pebble_server.pem");
    const std::string keyPath = scratch("pebble_server.key.pem");
    const std::string configPath = scratch("pebble.json");
    logPath_ = scratch("pebble.log");
    std::ofstream(certificatePath_, std::ios::binary) << credentials.certificatePem;
    std::ofstream(keyPath, std::ios::binary) << credentials.keyPem;
    std::ofstream(configPath, std::ios::binary)
        << "{\"pebble\":{\"listenAddress\":\"127.0.0.1:" << port_
        << "\",\"managementListenAddress\":\"127.0.0.1:" << management << "\",\"certificate\":\""
        << certificatePath_ << "\",\"privateKey\":\"" << keyPath
        << "\",\"httpPort\":" << challengePort << ",\"tlsPort\":" << alpn
        << ",\"ocspResponderURL\":\"\",\"externalAccountBindingRequired\":false,"
           "\"domainBlocklist\":[\"blocked-domain.example\"],\"retryAfter\":{\"authz\":1,\"order\":"
           "1},"
           "\"keyAlgorithm\":\"ecdsa\",\"profiles\":{\"default\":{\"description\":\"default\","
           "\"validityPeriod\":7776000}}}}";
    std::vector<std::string> variables;
    for (char **entry = environ; *entry != nullptr; ++entry) {
      variables.push_back(*entry);
    }
    variables.push_back("PEBBLE_VA_NOSLEEP=1");
    variables.push_back("PEBBLE_WFE_NONCEREJECT=0");
    variables.push_back("PEBBLE_AUTHZREUSE=0");
    std::vector<char *> pointers;
    for (std::string &variable : variables) {
      pointers.push_back(variable.data());
    }
    pointers.push_back(nullptr);
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_addopen(
        &actions, STDOUT_FILENO, logPath_.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&actions, STDOUT_FILENO, STDERR_FILENO);
    std::string program = binary;
    std::string flag = "-config";
    std::string config = configPath;
    char *arguments[] = {program.data(), flag.data(), config.data(), nullptr};
    if (posix_spawn(&pid_, binary.c_str(), &actions, nullptr, arguments, pointers.data()) != 0) {
      pid_ = -1;
    }
    posix_spawn_file_actions_destroy(&actions);
  }

  Pebble(const Pebble &) = delete;
  Pebble &operator=(const Pebble &) = delete;
  ~Pebble() {
    stop();
  }

  // Waits until Pebble completes a TLS handshake on its ACME port. False when it died or the hang guard ran out.
  bool waitUntilReady() {
    const auto deadline = std::chrono::steady_clock::now() + HangGuard;
    auto lastBeat = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() < deadline) {
      if (pid_ <= 0) {
        return false;
      }
      int status = 0;
      if (waitpid(pid_, &status, WNOHANG) == pid_) {
        pid_ = -1;
        return false;
      }
      // Ready is a finished TLS handshake, not an accepted connection: the kernel accepts a connection as soon as Pebble
      // listens, while a Pebble that a loaded machine has not scheduled yet answers nothing, and the first request of the
      // server under test would wait for that start-up inside its own time limit.
      Client probe;
      if (probe.connectTcp(port_) && probe.handshake()) {
        return true;
      }
      if (std::chrono::steady_clock::now() - lastBeat > std::chrono::seconds(1)) {
        beat("waiting for Pebble");
        lastBeat = std::chrono::steady_clock::now();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
  }

  void stop() {
    if (pid_ > 0) {
      kill(pid_, SIGTERM);
      int status = 0;
      waitpid(pid_, &status, 0);
      pid_ = -1;
    }
  }

  std::string directoryUrl() const {
    return "https://localhost:" + std::to_string(port_) + "/dir";
  }
  const std::string &authoritiesFile() const {
    return certificatePath_;
  }
  std::string log() const {
    return readFile(logPath_);
  }

private:
  pid_t pid_ = -1;
  int port_ = 0;
  std::string certificatePath_;
  std::string logPath_;
};

// The Pebble binary the environment names, or an empty string (after saying the case is skipped).
std::string pebbleBinary() {
  const char *path = std::getenv("PEBBLE_BIN");
  if (path == nullptr || *path == '\0' || !std::filesystem::exists(path)) {
    MESSAGE("skipped: Pebble is not installed (PEBBLE_BIN names no file; "
            "scripts/dev/run_with_pebble.sh looks for it)");
    return "";
  }
  return path;
}

// ---- the scenarios ----

// The certificate a TLS client sees on 127.0.0.1:`port`, as a SHA-256 fingerprint.
std::string servedFingerprint(int port) {
  Client client;
  REQUIRE_MESSAGE(client.connectTcp(port), client.error());
  REQUIRE_MESSAGE(client.handshake(), client.error());
  return client.fingerprint();
}

Environment serverEnvironment(const std::string &state,
                              const Pebble &pebble,
                              const Listener &tls,
                              const Listener &challenge) {
  return {{"DOMAINS", "localhost"},
          {"STATE", state},
          {"DIRECTORY", pebble.directoryUrl()},
          {"AUTHORITIES", pebble.authoritiesFile()},
          {"LISTENER", std::to_string(tls.fd)},
          {"CHALLENGE_LISTENER", std::to_string(challenge.fd)}};
}

// Whether the challenge folder holds no file (every challenge answer was withdrawn).
bool challengeFolderEmpty(const std::string &state) {
  const std::filesystem::path folder = state + "/challenges";
  return !std::filesystem::exists(folder) || std::filesystem::is_empty(folder);
}

void getsReusesRenewsAndSwaps(Backend backend) {
  const std::string binary = pebbleBinary();
  if (binary.empty()) {
    return;
  }
  Listener tls;
  Listener challenge;
  if (!socketsPermitted(tls) || !socketsPermitted(challenge)) {
    return;
  }
  // Compile or build first: the hang guards must not run while an optexe build waits for a loaded machine.
  if (backend == Backend::Vm) {
    (void)vmModuleOf(ServerFixture);
  } else {
    (void)optexeOf(ServerFixture, "acme_server");
  }
  const std::string program =
      backend == Backend::Vm ? ServerFixture : optexeOf(ServerFixture, "acme_server");
  const std::string state =
      stateFolder(backend == Backend::Vm ? "acme_state_vm" : "acme_state_optexe");
  Pebble pebble(challenge.port, binary);
  beat("starting Pebble");
  REQUIRE_MESSAGE(pebble.waitUntilReady(), "Pebble did not start:\n" << pebble.log());
  const Environment environment = serverEnvironment(state, pebble, tls, challenge);

  // 1. No state yet: the server orders a certificate from Pebble, which validates HTTP-01 against the challenge socket.
  std::string firstFingerprint;
  StoredCertificate first;
  {
    RunningProgram server(backend, program, environment);
    beat("first start: ordering");
    REQUIRE_MESSAGE(server.waitFor("serving"),
                    "the server did not start:\n"
                        << server.log() << server.vmError() << "\nPebble:\n"
                        << pebble.log());
    CHECK(server.count("acme: obtained a certificate") == 1);
    first = storedCertificate(state);
    CHECK(first.certificates >= 1);
    CHECK(std::filesystem::exists(state + "/account.key.pem"));
    CHECK(challengeFolderEmpty(state));
    firstFingerprint = servedFingerprint(tls.port);
    CHECK(firstFingerprint == first.fingerprint);
    X509 *leaf = leafFromPem(first.chainPem);
    REQUIRE(leaf != nullptr);
    CHECK(X509_check_host(leaf, "localhost", 9, 0, nullptr) == 1);
    X509_free(leaf);
    CHECK(pebble.log().find("/.well-known/acme-challenge/") != std::string::npos);
    CHECK(server.stop() == 0);
  }

  // 2. A restart reuses what the state folder holds: the same certificate, and no order.
  {
    RunningProgram server(backend, program, environment);
    beat("second start: reusing");
    REQUIRE_MESSAGE(server.waitFor("serving"),
                    "the server did not restart:\n"
                        << server.log() << server.vmError());
    CHECK(server.count("obtained a certificate") == 0);
    CHECK(servedFingerprint(tls.port) == firstFingerprint);
    CHECK(storedCertificate(state).fingerprint == firstFingerprint);
    CHECK(server.stop() == 0);
  }

  // 3. Renewal: the fixture calls `acme_renew_if_due` once for each time the test writes to its trigger file. Before two
  // thirds of the lifetime nothing changes; after it the certificate is replaced in the running context (the next
  // handshake sees it) and stored.
  {
    RunningProgram server(backend, program, environment);
    REQUIRE_MESSAGE(server.waitFor("serving"),
                    "the server did not restart:\n"
                        << server.log() << server.vmError());
    int checks = 0;
    auto check = [&](int64_t clock) {
      writeAtomically(state + "/trigger", std::to_string(clock));
      ++checks;
      REQUIRE_MESSAGE(server.waitFor("checked", checks),
                      "the renewal check did not finish:\n"
                          << server.log() << "\nPebble:\n"
                          << pebble.log());
    };
    const int64_t due = first.notBefore + (first.notAfter - first.notBefore) * 2 / 3;
    check(due - 100);
    CHECK(server.count("renewed") == 0);
    CHECK(server.count("renewal failed") == 0);
    CHECK(servedFingerprint(tls.port) == firstFingerprint);
    beat("advancing the clock past two thirds of the lifetime");
    check(due + 1);
    CHECK_MESSAGE(server.count("renewed") == 1,
                  "expected first renewal:\n"
                      << server.log() << "\nPebble:\n"
                      << pebble.log());
    const StoredCertificate second = storedCertificate(state);
    CHECK(second.fingerprint != firstFingerprint);
    const std::string swapped = servedFingerprint(tls.port);
    CHECK(swapped == second.fingerprint);
    CHECK(challengeFolderEmpty(state));

    // 4. A renewal that fails keeps the certificate in use and says so: while the directory is unreachable the fixture
    // asks a port that is closed. When it is back, the next renewal succeeds.
    const int64_t secondDue = second.notBefore + (second.notAfter - second.notBefore) * 2 / 3;
    std::ofstream(state + "/broken") << "1";
    check(secondDue + 1);
    CHECK_MESSAGE(server.count("renewal failed") == 1,
                  "expected failed renewal:\n"
                      << server.log() << "\nPebble:\n"
                      << pebble.log());
    CHECK(server.count("renewed") == 1);
    CHECK(servedFingerprint(tls.port) == swapped);
    CHECK(storedCertificate(state).fingerprint == swapped);
    std::filesystem::remove(state + "/broken");
    check(secondDue + 1);
    CHECK_MESSAGE(server.count("renewal failed") == 1,
                  "recovery renewal failed:\n"
                      << server.log() << "\nPebble:\n"
                      << pebble.log());
    CHECK_MESSAGE(server.count("renewed") == 2,
                  "expected second renewal:\n"
                      << server.log() << "\nPebble:\n"
                      << pebble.log());
    const StoredCertificate third = storedCertificate(state);
    CHECK_MESSAGE(third.fingerprint != swapped,
                  "expected a new certificate after renewal:\n"
                      << server.log() << "\nPebble:\n"
                      << pebble.log());
    CHECK(servedFingerprint(tls.port) == third.fingerprint);
    CHECK(server.stop() == 0);
  }
}

// `acme_renew_loop` against a directory that is not there: it logs the failure with its backoff and returns when it is
// asked to stop.
void renewalLoopLogsAndStops(Backend backend) {
  Listener unused;
  if (!socketsPermitted(unused)) {
    return;
  }
  const std::string state =
      stateFolder(backend == Backend::Vm ? "acme_loop_vm" : "acme_loop_optexe");
  const std::string program =
      backend == Backend::Vm ? ServerFixture : optexeOf(ServerFixture, "acme_server");
  if (backend == Backend::Vm) {
    (void)vmModuleOf(ServerFixture);
  }
  Environment environment = {{"MODE", "loop"}, {"DOMAINS", "localhost"}, {"STATE", state}};
  RunningProgram loop(backend, program, environment);
  REQUIRE_MESSAGE(loop.waitFor("acme: renewing the certificate failed"),
                  "nothing logged:\n"
                      << loop.log() << loop.vmError());
  CHECK(!loop.ended());
  CHECK(loop.stop() == 0);
}

// The fixture of the pieces that need no authority.
void runsUnits(Backend backend) {
  const std::string state =
      stateFolder(backend == Backend::Vm ? "acme_units_vm" : "acme_units_optexe");
  std::filesystem::create_directories(state);
  const Environment environment = {{"STATE", state}};
  if (backend == Backend::Vm) {
    const IrModule &module = vmModuleOf(UnitsFixture);
    HostState hostState;
    VmHostFunctions hosts = makeHosts(environment, hostState);
    addAcmeHosts(hosts);
    Vm vm;
    uint64_t raw = 0;
    std::string error;
    const bool ok = vm.execute(module, raw, error, std::vector<std::string_view>{"prog"}, hosts);
    CHECK_MESSAGE(ok, error);
    CHECK_MESSAGE(static_cast<int>(raw) == 0, "check number " << raw << " failed");
    return;
  }
  const std::string &program = optexeOf(UnitsFixture, "acme_units");
  RunningProgram run(backend, program, environment);
  // The program ends by itself; stop() collects its exit code.
  const auto deadline = std::chrono::steady_clock::now() + HangGuard;
  while (!run.ended() && std::chrono::steady_clock::now() < deadline) {
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  CHECK_MESSAGE(run.ended(), "the program did not end");
  CHECK_MESSAGE(run.stop() == 0, "check number " << run.stop() << " failed\n" << run.log());
}

// ---- the todo_web example ----

const std::string TodoWebExample = SourceDir + "/apps/todo_web/main.prime";

// The number after the first `marker` of the program's log ("listening on 40123"), or 0 while it has not been logged.
int loggedPort(RunningProgram &program, const std::string &marker) {
  const std::string text = program.log();
  const size_t at = text.find(marker);
  if (at == std::string::npos || text.find('\n', at) == std::string::npos) {
    return 0;
  }
  return std::atoi(text.c_str() + at + marker.size());
}

// One GET over a TLS connection to 127.0.0.1:`port`: the response.
std::string getOverTls(int port, const std::string &path) {
  Client client;
  REQUIRE_MESSAGE(client.connectTcp(port), client.error());
  REQUIRE_MESSAGE(client.handshake(), client.error());
  const std::string response =
      client.request("GET " + path + " HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n");
  client.close();
  return response;
}

// The plain-HTTP port answers 301 to the HTTPS address.
void checkRedirectToHttps(int plainPort, int httpsPort) {
  Client visitor;
  REQUIRE(visitor.connectTcp(plainPort));
  REQUIRE(visitor.writePlain(
      "GET /todos?x=1 HTTP/1.1\r\nHost: localhost:" + std::to_string(plainPort) + "\r\n\r\n"));
  const std::string answer = visitor.readPlainAll();
  CHECK_MESSAGE(answer.rfind("HTTP/1.1 301 Moved Permanently\r\n", 0) == 0, answer);
  CHECK_MESSAGE(answer.find("Location: https://localhost:" + std::to_string(httpsPort) +
                            "/todos?x=1\r\n") != std::string::npos,
                answer);
}

// The example with a domain: the domain and the state folder from its arguments, a certificate from Pebble over HTTP-01 on
// the plain-HTTP port (the authority's validation connects to the port this test gave Pebble), HTTPS on the other, a
// redirect from the plain port. A restart with the same two from the environment reuses the stored certificate. Without
// ACME_AGREE_TERMS=yes the program says so and exits with 1 before it contacts anyone.
void todoWebGetsACertificate() {
  const std::string binary = pebbleBinary();
  if (binary.empty()) {
    return;
  }
  Listener probe;
  if (!socketsPermitted(probe)) {
    return;
  }
  const std::string program = optexeOf(TodoWebExample, "todo_web_acme");
  const std::string state = stateFolder("todo_web_acme_state");
  const int plainPort = freePort();
  Pebble pebble(plainPort, binary);
  beat("starting Pebble");
  REQUIRE_MESSAGE(pebble.waitUntilReady(), "Pebble did not start:\n" << pebble.log());
  const Environment environment = {{"PORT", "0"},
                                   {"BIND", "loopback"},
                                   {"WORKERS", "2"},
                                   {"REDIRECT_PORT", std::to_string(plainPort)},
                                   {"ACME_DIRECTORY", pebble.directoryUrl()},
                                   {"ACME_AUTHORITIES", pebble.authoritiesFile()},
                                   {"ACME_AGREE_TERMS", "yes"}};

  // Arguments: the domain, then the state folder.
  std::string fingerprint;
  {
    RunningProgram server(Backend::Optexe, program, environment, {"localhost", state});
    beat("first start: ordering");
    REQUIRE_MESSAGE(server.waitFor("redirecting on"),
                    "the server did not start:\n"
                        << server.log() << "\nPebble:\n"
                        << pebble.log());
    CHECK(server.count("acme: obtained a certificate") == 1);
    const int httpsPort = loggedPort(server, "listening on ");
    REQUIRE_MESSAGE(httpsPort > 0, server.log());
    CHECK(loggedPort(server, "redirecting on ") == plainPort);
    fingerprint = storedCertificate(state).fingerprint;
    CHECK(servedFingerprint(httpsPort) == fingerprint);
    CHECK(challengeFolderEmpty(state));
    CHECK(pebble.log().find("/.well-known/acme-challenge/") != std::string::npos);
    const std::string page = getOverTls(httpsPort, "/");
    CHECK_MESSAGE(page.rfind("HTTP/1.1 200 OK\r\n", 0) == 0, page);
    CHECK_MESSAGE(page.find("<h1>Todos</h1>") != std::string::npos, page);
    checkRedirectToHttps(plainPort, httpsPort);
    CHECK_MESSAGE(server.stop() == 0, server.log());
  }

  // The environment: DOMAIN and STATE_FOLDER. The certificate in the folder is still good, so nothing is ordered.
  {
    Environment again = environment;
    again["DOMAIN"] = "localhost";
    again["STATE_FOLDER"] = state;
    RunningProgram server(Backend::Optexe, program, again);
    beat("second start: reusing");
    REQUIRE_MESSAGE(server.waitFor("redirecting on"),
                    "the server did not restart:\n"
                        << server.log());
    CHECK(server.count("obtained a certificate") == 0);
    const int httpsPort = loggedPort(server, "listening on ");
    REQUIRE_MESSAGE(httpsPort > 0, server.log());
    CHECK(servedFingerprint(httpsPort) == fingerprint);
    CHECK_MESSAGE(server.stop() == 0, server.log());
  }

  // Without agreeing to the terms it exits with 1 and says why, and the authority is not asked.
  {
    Environment unagreed = environment;
    for (auto &entry : unagreed) {
      if (entry.first == "ACME_AGREE_TERMS") {
        entry.second = "no";
      }
    }
    RunningProgram server(
        Backend::Optexe, program, unagreed, {"localhost", stateFolder("todo_web_acme_unagreed")});
    REQUIRE_MESSAGE(server.waitFor("ACME_AGREE_TERMS=yes"), server.log());
    CHECK(server.stop() == 1);
  }
}

} // namespace

TEST_CASE("the ACME shim makes keys, signatures and requests that OpenSSL accepts") {
  std::vector<uint8_t> buffer(4096);
  const int64_t keyLength = acme_key_new(buffer.data(), buffer.size());
  const std::string keyPem = textOfResult(buffer, keyLength);
  CHECK(keyPem.rfind("-----BEGIN PRIVATE KEY-----", 0) == 0);
  EVP_PKEY *key = keyFromPem(keyPem);
  REQUIRE(key != nullptr);
  CHECK(EVP_PKEY_get_base_id(key) == EVP_PKEY_EC);

  // The JWK holds the key's own coordinates, in the order RFC 7638 hashes them.
  const std::string jwk =
      textOfResult(buffer,
                   acme_jwk(reinterpret_cast<uint8_t *>(const_cast<char *>(keyPem.data())),
                            keyPem.size(),
                            buffer.data(),
                            buffer.size()));
  BIGNUM *x = nullptr;
  BIGNUM *y = nullptr;
  REQUIRE(EVP_PKEY_get_bn_param(key, "qx", &x) == 1);
  REQUIRE(EVP_PKEY_get_bn_param(key, "qy", &y) == 1);
  std::string xBytes(32, '\0');
  std::string yBytes(32, '\0');
  BN_bn2binpad(x, reinterpret_cast<unsigned char *>(xBytes.data()), 32);
  BN_bn2binpad(y, reinterpret_cast<unsigned char *>(yBytes.data()), 32);
  BN_free(x);
  BN_free(y);
  CHECK(jwk == "{\"crv\":\"P-256\",\"kty\":\"EC\",\"x\":\"" + base64urlEncode(xBytes) +
                   "\",\"y\":\"" + base64urlEncode(yBytes) + "\"}");

  // The thumbprint is the SHA-256 of the JWK, and base64url is unpadded.
  unsigned char digest[EVP_MAX_MD_SIZE];
  unsigned int digestLength = 0;
  REQUIRE(EVP_Digest(jwk.data(), jwk.size(), digest, &digestLength, EVP_sha256(), nullptr) == 1);
  CHECK(textOfResult(
            buffer,
            acme_sha256_base64url(reinterpret_cast<uint8_t *>(const_cast<char *>(jwk.data())),
                                  jwk.size(),
                                  buffer.data(),
                                  buffer.size())) ==
        base64urlEncode(std::string(reinterpret_cast<char *>(digest), digestLength)));
  const std::string sample = "any carnal pleas";
  CHECK(textOfResult(buffer,
                     acme_base64url(reinterpret_cast<uint8_t *>(const_cast<char *>(sample.data())),
                                    sample.size(),
                                    buffer.data(),
                                    buffer.size())) == "YW55IGNhcm5hbCBwbGVhcw");

  // An ES256 signature is the 64 bytes r and s, and verifies against the public key.
  const std::string signedText = "eyJhbGciOiJFUzI1NiJ9.eyJhIjoxfQ";
  const std::string signature =
      textOfResult(buffer,
                   acme_sign(reinterpret_cast<uint8_t *>(const_cast<char *>(keyPem.data())),
                             keyPem.size(),
                             reinterpret_cast<uint8_t *>(const_cast<char *>(signedText.data())),
                             signedText.size(),
                             buffer.data(),
                             buffer.size()));
  const std::string raw = base64urlDecode(signature);
  REQUIRE(raw.size() == 64);
  ECDSA_SIG *parts = ECDSA_SIG_new();
  ECDSA_SIG_set0(parts,
                 BN_bin2bn(reinterpret_cast<const unsigned char *>(raw.data()), 32, nullptr),
                 BN_bin2bn(reinterpret_cast<const unsigned char *>(raw.data()) + 32, 32, nullptr));
  unsigned char *der = nullptr;
  const int derLength = i2d_ECDSA_SIG(parts, &der);
  ECDSA_SIG_free(parts);
  REQUIRE(derLength > 0);
  EVP_MD_CTX *verify = EVP_MD_CTX_new();
  REQUIRE(EVP_DigestVerifyInit(verify, nullptr, EVP_sha256(), nullptr, key) == 1);
  CHECK(EVP_DigestVerify(verify,
                         der,
                         static_cast<size_t>(derLength),
                         reinterpret_cast<const unsigned char *>(signedText.data()),
                         signedText.size()) == 1);
  CHECK(EVP_DigestVerifyInit(verify, nullptr, EVP_sha256(), nullptr, key) == 1);
  CHECK(EVP_DigestVerify(verify,
                         der,
                         static_cast<size_t>(derLength),
                         reinterpret_cast<const unsigned char *>("other"),
                         5) != 1);
  EVP_MD_CTX_free(verify);
  OPENSSL_free(der);

  // A request for two names: signed by the key, common name the first, both names alternatives.
  std::string names = "a.example,*.b.example";
  const std::string request =
      textOfResult(buffer,
                   acme_csr(reinterpret_cast<uint8_t *>(const_cast<char *>(keyPem.data())),
                            keyPem.size(),
                            reinterpret_cast<uint8_t *>(names.data()),
                            names.size(),
                            buffer.data(),
                            buffer.size()));
  const std::string requestDer = base64urlDecode(request);
  const unsigned char *cursor = reinterpret_cast<const unsigned char *>(requestDer.data());
  X509_REQ *parsed = d2i_X509_REQ(nullptr, &cursor, static_cast<long>(requestDer.size()));
  REQUIRE(parsed != nullptr);
  CHECK(X509_REQ_verify(parsed, key) == 1);
  char common[64] = {};
  X509_NAME_get_text_by_NID(
      X509_REQ_get_subject_name(parsed), NID_commonName, common, sizeof(common));
  CHECK(std::string(common) == "a.example");
  STACK_OF(X509_EXTENSION) *extensions = X509_REQ_get_extensions(parsed);
  REQUIRE(extensions != nullptr);
  GENERAL_NAMES *alternatives = static_cast<GENERAL_NAMES *>(
      X509V3_get_d2i(extensions, NID_subject_alt_name, nullptr, nullptr));
  REQUIRE(alternatives != nullptr);
  std::vector<std::string> found;
  for (int index = 0; index < sk_GENERAL_NAME_num(alternatives); ++index) {
    const GENERAL_NAME *entry = sk_GENERAL_NAME_value(alternatives, index);
    REQUIRE(entry->type == GEN_DNS);
    found.emplace_back(reinterpret_cast<const char *>(ASN1_STRING_get0_data(entry->d.dNSName)),
                       static_cast<size_t>(ASN1_STRING_length(entry->d.dNSName)));
  }
  CHECK(found == std::vector<std::string>{"a.example", "*.b.example"});
  GENERAL_NAMES_free(alternatives);
  sk_X509_EXTENSION_pop_free(extensions, X509_EXTENSION_free);
  X509_REQ_free(parsed);

  // What is not usable is refused, not written: a name with a space, an empty name, a key that is not a key, a buffer
  // that is too small.
  std::string bad = "a b.example";
  CHECK(acme_csr(reinterpret_cast<uint8_t *>(const_cast<char *>(keyPem.data())),
                 keyPem.size(),
                 reinterpret_cast<uint8_t *>(bad.data()),
                 bad.size(),
                 buffer.data(),
                 buffer.size()) == -1);
  std::string empty = "a.example,";
  CHECK(acme_csr(reinterpret_cast<uint8_t *>(const_cast<char *>(keyPem.data())),
                 keyPem.size(),
                 reinterpret_cast<uint8_t *>(empty.data()),
                 empty.size(),
                 buffer.data(),
                 buffer.size()) == -1);
  std::string notKey = "not a key";
  CHECK(acme_jwk(reinterpret_cast<uint8_t *>(notKey.data()),
                 notKey.size(),
                 buffer.data(),
                 buffer.size()) == -1);
  CHECK(acme_sign(reinterpret_cast<uint8_t *>(notKey.data()),
                  notKey.size(),
                  reinterpret_cast<uint8_t *>(notKey.data()),
                  notKey.size(),
                  buffer.data(),
                  buffer.size()) == -1);
  CHECK(acme_jwk(reinterpret_cast<uint8_t *>(const_cast<char *>(keyPem.data())),
                 keyPem.size(),
                 buffer.data(),
                 10) == -2);
  EVP_PKEY_free(key);
}

TEST_CASE("the ACME shim reads the dates and names of a certificate") {
  const Credentials credentials = makeCredentials("acme dates", "DNS:localhost,DNS:*.example.com");
  std::vector<uint8_t> pem(credentials.certificatePem.begin(), credentials.certificatePem.end());
  const int64_t notBefore = acme_certificate_time(pem.data(), pem.size(), 0);
  const int64_t notAfter = acme_certificate_time(pem.data(), pem.size(), 1);
  X509 *leaf = leafFromPem(credentials.certificatePem);
  REQUIRE(leaf != nullptr);
  CHECK(notBefore == epochSecondsOf(X509_get0_notBefore(leaf)));
  CHECK(notAfter == epochSecondsOf(X509_get0_notAfter(leaf)));
  CHECK(notAfter - notBefore == 2 * 86400);
  X509_free(leaf);
  CHECK(acme_certificate_time(pem.data(), pem.size(), 2) == -1);
  std::string notPem = "not a certificate";
  CHECK(acme_certificate_time(reinterpret_cast<uint8_t *>(notPem.data()), notPem.size(), 0) == -1);

  auto covers = [&](std::string names) {
    return acme_certificate_covers(
        pem.data(), pem.size(), reinterpret_cast<uint8_t *>(names.data()), names.size());
  };
  CHECK(covers("localhost") == 1);
  CHECK(covers("localhost,www.example.com") == 1);
  CHECK(covers("example.com") == 0);
  CHECK(covers("localhost,other.example") == 0);
  CHECK(covers("a b") == -1);
  CHECK(covers("") == -1);
}

namespace {

// ---- the bad-nonce retry against a scripted authority ----

const std::string NonceFixture = SourceDir + "/tests/fixtures/http/acme_nonce.prime";

// A TLS authority in a thread that answers the directory, `HEAD /nonce` and `POST /account`, one request per connection,
// until stopped. Each answer carries a fresh `Replay-Nonce`. With `rejectAll` every account request is answered
// `badNonce`; otherwise only the first is, and the second makes the account. It records the nonce of each account
// request and the nonce it sent with each answer, so the test can check that a retry spends the nonce of the rejection.
class ScriptedAuthority {
public:
  ScriptedAuthority(const Listener &listener, const Credentials &credentials, bool rejectAll)
      : listener_(listener.fd), port_(listener.port), rejectAll_(rejectAll) {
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

  ScriptedAuthority(const ScriptedAuthority &) = delete;
  ScriptedAuthority &operator=(const ScriptedAuthority &) = delete;
  ~ScriptedAuthority() {
    finish();
    SSL_CTX_free(context_);
    ::close(stop_[0]);
    ::close(stop_[1]);
  }

  // Ends the authority once it has no connection in hand.
  void finish() {
    const char byte = 1;
    (void)!::write(stop_[1], &byte, 1);
    if (thread_.joinable()) {
      thread_.join();
    }
  }

  // After finish(): the nonce each account request was signed with, in order.
  std::vector<std::string> accountNonces() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return accountNonces_;
  }

  // After finish(): the nonce sent with the answer to each account request, in order.
  std::vector<std::string> answeredNonces() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return answeredNonces_;
  }

private:
  void run() {
    for (;;) {
      pollfd entries[2] = {};
      entries[0].fd = listener_;
      entries[0].events = POLLIN;
      entries[1].fd = stop_[0];
      entries[1].events = POLLIN;
      // A hang guard (not a measure): a client that never comes ends the authority instead of the test run.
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
      SSL_free(ssl);
      return;
    }
    const std::string response = answer(readRequest(ssl));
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

  // The value of the string member `name` in flat JSON text, or "".
  static std::string jsonString(const std::string &json, const std::string &name) {
    const std::string key = "\"" + name + "\":\"";
    const size_t at = json.find(key);
    if (at == std::string::npos) {
      return "";
    }
    const size_t start = at + key.size();
    return json.substr(start, json.find('"', start) - start);
  }

  std::string freshNonce() {
    return "nonce-" + std::to_string(++nonces_);
  }

  static std::string reply(const std::string &status,
                           const std::string &nonce,
                           const std::string &extraHeaders,
                           const std::string &body) {
    return "HTTP/1.1 " + status + "\r\nReplay-Nonce: " + nonce + "\r\n" + extraHeaders +
           "Content-Length: " + std::to_string(body.size()) + "\r\nConnection: close\r\n\r\n" +
           body;
  }

  std::string answer(const std::string &request) {
    const std::string line = request.substr(0, request.find("\r\n"));
    const std::string base = "https://localhost:" + std::to_string(port_);
    if (line == "GET /dir HTTP/1.1") {
      const std::string body = "{\"newNonce\":\"" + base + "/nonce\",\"newAccount\":\"" + base +
                               "/account\",\"newOrder\":\"" + base + "/order\"}";
      return reply("200 OK", freshNonce(), "Content-Type: application/json\r\n", body);
    }
    if (line == "HEAD /nonce HTTP/1.1") {
      return reply("200 OK", freshNonce(), "", "");
    }
    if (line == "POST /account HTTP/1.1") {
      const std::string body = request.substr(request.find("\r\n\r\n") + 4);
      const std::string header = base64urlDecode(jsonString(body, "protected"));
      const std::string nonce = freshNonce();
      std::lock_guard<std::mutex> lock(mutex_);
      accountNonces_.push_back(jsonString(header, "nonce"));
      answeredNonces_.push_back(nonce);
      if (rejectAll_ || accountNonces_.size() == 1) {
        return reply(
            "400 Bad Request",
            nonce,
            "Content-Type: application/problem+json\r\n",
            "{\"type\":\"urn:ietf:params:acme:error:badNonce\",\"detail\":\"the nonce is stale\"}");
      }
      return reply("201 Created",
                   nonce,
                   "Location: " + base + "/account/1\r\nContent-Type: application/json\r\n",
                   "{}");
    }
    return reply("404 Not Found", freshNonce(), "", "");
  }

  int listener_;
  int port_;
  bool rejectAll_;
  int stop_[2] = {-1, -1};
  int nonces_ = 0;
  SSL_CTX *context_ = nullptr;
  std::thread thread_;
  mutable std::mutex mutex_;
  std::vector<std::string> accountNonces_;
  std::vector<std::string> answeredNonces_;
};

const Credentials &authorityCredentials() {
  static const Credentials credentials = makeCredentials("primestruct acme test", "DNS:localhost");
  return credentials;
}

// registerAccount against the scripted authority on `backend`: the fixture's exit code (0: what `rejectAll` calls for
// happened), and what the authority saw.
void registersAfterBadNonce(Backend backend, bool rejectAll) {
  Listener listener;
  if (!socketsPermitted(listener)) {
    return;
  }
  const std::string authorities = scratch("acme_nonce_ca.pem");
  std::ofstream(authorities, std::ios::binary) << authorityCredentials().certificatePem;
  const Environment environment = {
      {"DIRECTORY", "https://localhost:" + std::to_string(listener.port) + "/dir"},
      {"AUTHORITIES", authorities},
      {"EXPECT", rejectAll ? "failed" : "ok"}};
  // Compile or build the program first: the authority's hang guard must not run while a build waits for a loaded
  // machine.
  const std::string program =
      backend == Backend::Vm ? NonceFixture : optexeOf(NonceFixture, "acme_nonce");
  if (backend == Backend::Vm) {
    (void)vmModuleOf(NonceFixture);
  }
  ScriptedAuthority authority(listener, authorityCredentials(), rejectAll);
  int exitCode = -1;
  std::string error;
  if (backend == Backend::Vm) {
    HostState hostState;
    VmHostFunctions hosts = makeHosts(environment, hostState);
    addAcmeHosts(hosts);
    Vm vm;
    uint64_t raw = 0;
    const bool ok = vm.execute(
        vmModuleOf(NonceFixture), raw, error, std::vector<std::string_view>{"prog"}, hosts);
    exitCode = ok ? static_cast<int>(raw) : -1;
  } else {
    RunningProgram run(backend, program, environment);
    const auto deadline = std::chrono::steady_clock::now() + HangGuard;
    while (!run.ended() && std::chrono::steady_clock::now() < deadline) {
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK_MESSAGE(run.ended(), "the program did not end");
    exitCode = run.stop();
    error = run.log();
  }
  authority.finish();
  CHECK_MESSAGE(exitCode == 0, "step " << exitCode << " went otherwise " << error);
  const std::vector<std::string> sent = authority.accountNonces();
  const std::vector<std::string> answered = authority.answeredNonces();
  // One request, then acmeNonceRetries() (3) repeats at most.
  REQUIRE(sent.size() == (rejectAll ? 4u : 2u));
  REQUIRE(answered.size() == sent.size());
  CHECK(!sent[0].empty());
  // Each repeat is signed with the nonce that came with the rejection before it.
  for (size_t index = 1; index < sent.size(); ++index) {
    CHECK(sent[index] == answered[index - 1]);
  }
}

} // namespace

TEST_CASE("the ACME client repeats a request after a bad nonce on the VM") {
  registersAfterBadNonce(Backend::Vm, false);
}

TEST_CASE("the ACME client gives up after the bad nonce retries on the VM") {
  registersAfterBadNonce(Backend::Vm, true);
}

TEST_CASE("the ACME client repeats a request after a bad nonce through optexe") {
  registersAfterBadNonce(Backend::Optexe, false);
}

TEST_CASE("the ACME client gives up after the bad nonce retries through optexe") {
  registersAfterBadNonce(Backend::Optexe, true);
}

TEST_CASE("the ACME client without an authority on the VM") {
  runsUnits(Backend::Vm);
}

TEST_CASE("the ACME renewal loop on the VM logs a failure and stops when asked") {
  renewalLoopLogsAndStops(Backend::Vm);
}

TEST_CASE(
    "an ACME server against Pebble on the VM gets, reuses, renews and swaps its certificate") {
  getsReusesRenewsAndSwaps(Backend::Vm);
}

TEST_CASE("the ACME client without an authority through optexe") {
  runsUnits(Backend::Optexe);
}

TEST_CASE("the ACME renewal loop through optexe logs a failure and stops when asked") {
  renewalLoopLogsAndStops(Backend::Optexe);
}

TEST_CASE(
    "an ACME server against Pebble through optexe gets, reuses, renews and swaps its certificate") {
  getsReusesRenewsAndSwaps(Backend::Optexe);
}

TEST_CASE("the todo_web example serves HTTPS with a Pebble certificate through optexe") {
  todoWebGetsACertificate();
}
