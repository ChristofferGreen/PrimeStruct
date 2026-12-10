#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <vector>

// The file functions of /std/os and /std/text/view (`makeDirectories`, `writeText`, `readTextInto`) in programs that
// are compiled and linked with a UI backend: optexe against the headless backend and, on macOS/arm64, the native
// backend bound to the headless dylib (tests/fixtures/ui/os_files_probe.prime).
TEST_SUITE_BEGIN("primestruct.ui.os_files");

namespace {
std::vector<std::string> probes() {
  std::vector<std::string> out;
#ifdef PRIMESTRUCT_OS_FILES_PROBE
  out.push_back(PRIMESTRUCT_OS_FILES_PROBE);
#endif
#ifdef PRIMESTRUCT_OS_FILES_PROBE_NATIVE
  out.push_back(PRIMESTRUCT_OS_FILES_PROBE_NATIVE);
#endif
  return out;
}

int runIn(const std::filesystem::path &dir, const std::string &program) {
  const std::string command = "cd '" + dir.string() + "' && '" + program + "'";
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

std::filesystem::path freshFolder(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchPath(name);
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  return dir;
}
} // namespace

TEST_CASE("compiled programs make a folder, write a file and read it back") {
  const std::vector<std::string> programs = probes();
  REQUIRE_FALSE(programs.empty());
  for (const std::string &program : programs) {
    INFO(program);
    const std::filesystem::path dir = freshFolder("ui_os_files");
    CHECK(runIn(dir, program) == 0);
    std::ifstream in(dir / "os_files_probe_out" / "nested" / "a.txt", std::ios::binary);
    std::ostringstream text;
    text << in.rdbuf();
    CHECK(text.str() == "made\nand read");
  }
}

TEST_CASE("compiled programs report a folder that cannot be made") {
  const std::vector<std::string> programs = probes();
  REQUIRE_FALSE(programs.empty());
  for (const std::string &program : programs) {
    INFO(program);
    const std::filesystem::path dir = freshFolder("ui_os_files_blocked");
    // A file where the folder `os_files_probe_out` belongs: makeDirectories fails and the program exits with 10.
    std::ofstream(dir / "os_files_probe_out") << "in the way";
    CHECK(runIn(dir, program) == 10);
  }
}

TEST_SUITE_END();
