// /std/http/writes (docs/spec/stdlib-reference.md): a handler queues a file write on a `FileWriter` under the app's
// write lock and the writer's task writes it after, in the order queued. The fixture tests/fixtures/http/file_writes.prime
// queues 80 writes of one file from two tasks under an `RwLock` write and one write into a missing folder; it is built
// with optexe and the /std/os shim and run in a scratch folder.
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.file_writes");

namespace {
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Fixture = SourceDir + "/tests/fixtures/http/file_writes.prime";

std::filesystem::path scratchDir() {
  const std::filesystem::path dir = primec::testing::testScratchDir("file_writes");
  std::filesystem::create_directories(dir);
  return dir;
}

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string shellQuote(const std::string &text) {
  return "'" + text + "'";
}

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
} // namespace

TEST_CASE("queued file writes land after the lock in queue order through optexe") {
  const std::filesystem::path dir = scratchDir() / "run";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  const std::string exe = (dir / "file_writes").string();
  const std::string log = exe + ".log";
  const std::string osShim = SourceDir + "/stdlib/std/os/os_posix.cpp";
  const int built =
      run(shellQuote(Primec) + " --emit=optexe " + shellQuote(Fixture) + " -o " + shellQuote(exe) +
          " --link-arg " + shellQuote(osShim) + " > " + shellQuote(log) + " 2>&1");
  REQUIRE_MESSAGE(built == 0, readFile(log));
  const std::filesystem::path out = dir / "out.txt";
  const std::filesystem::path err = dir / "err.txt";
  const int status =
      run("cd " + shellQuote(dir.string()) + " && ./file_writes > out.txt 2> err.txt");
  CHECK_MESSAGE(status == 0, readFile(err));
  // The last of the 80 queued writes is the file's contents, and the one write into a missing folder is counted and
  // reported by `failed` for its path only; the secret writer's one write succeeds; `unwritten` reads the newest
  // queued contents back until the writer has written them.
  CHECK(readFile(out) == "turn 80\n1\n1\n0\n0\n1\nsecond\n0\n0\n");
  CHECK(readFile(dir / "writes_out" / "later.txt") == "second");
  CHECK(readFile(dir / "writes_out" / "state.txt") == "turn 80");
  // A `secret` writer's file is readable by the owner only.
  const auto secretPerms = std::filesystem::status(dir / "writes_out" / "secret.txt").permissions();
  CHECK((secretPerms & (std::filesystem::perms::group_all | std::filesystem::perms::others_all)) ==
        std::filesystem::perms::none);
  // The failure is logged with the path and the -100 - errno code (ENOENT).
  CHECK_MESSAGE(readFile(err).find("cannot write writes_out/missing/state.txt: error -102") !=
                    std::string::npos,
                readFile(err));
}

TEST_CASE("queueing a file write needs the channel effect") {
  std::string source = readFile(Fixture);
  const std::string declared = "[effects(heap_alloc, lock, channel)]\nrecord_turn(";
  const size_t at = source.find(declared);
  REQUIRE(at != std::string::npos);
  source.replace(at, declared.size(), "[effects(heap_alloc, lock)]\nrecord_turn(");
  const std::filesystem::path path = scratchDir() / "no_channel_effect.prime";
  {
    std::ofstream file(path, std::ios::binary);
    file << source;
  }
  const std::string log = (scratchDir() / "no_channel_effect.log").string();
  const int status = run(shellQuote(Primec) + " --emit=vm --dump-stage ir_lowered " +
                         shellQuote(path.string()) + " > " + shellQuote(log) + " 2>&1");
  CHECK(status != 0);
  const std::string error = readFile(log);
  CHECK_MESSAGE(error.find("channel") != std::string::npos, error);
  CHECK_MESSAGE(error.find("record_turn") != std::string::npos, error);
}

TEST_SUITE_END();
