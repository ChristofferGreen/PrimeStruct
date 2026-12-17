#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <sys/wait.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

TEST_SUITE_BEGIN("primestruct.backend.cpp_narrow_memory");

namespace {
const std::string SourceDir = PRIMESTRUCT_SOURCE_DIR;
const std::string Primec = PRIMESTRUCT_PRIMEC_PATH;

std::string scratch(const std::string &name) {
  const std::filesystem::path dir = primec::testing::testScratchDir("cpp_narrow_memory");
  std::filesystem::create_directories(dir);
  return (dir / name).string();
}

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

std::string quoted(const std::string &text) {
  return "'" + text + "'";
}

int run(const std::string &command) {
  const int status = std::system(command.c_str());
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

std::string fixture(const std::string &name) {
  return SourceDir + "/tests/fixtures/narrow_memory/" + name;
}

// Compiles a fixture with optexe; returns the path of the program.
std::string build(const std::string &name) {
  const std::string program = scratch(name);
  const std::string log = program + ".log";
  const int status = run(quoted(Primec) + " --emit=optexe " + quoted(fixture(name + ".prime")) +
                         " -o " + quoted(program) + " > " + quoted(log) + " 2>&1");
  REQUIRE_MESSAGE(status == 0, readFile(log));
  return program;
}
} // namespace

TEST_CASE("optexe stores and loads narrow struct fields, array elements and pointer targets at the "
          "boundaries") {
  // The program returns the number of the first wrong answer, and 0 when every one is right.
  CHECK(run(quoted(build("memory"))) == 0);
}

TEST_CASE("optexe faults on an index past the end of an array of i16") {
  const std::string program = build("out_of_range");
  const std::string output = program + ".err";
  CHECK(run(quoted(program) + " > " + quoted(output) + " 2>&1") == 3);
  CHECK(readFile(output).find("array index out of bounds") != std::string::npos);
}

TEST_CASE("a plain literal takes the narrow type of an array element, a pointer target or a call "
          "result on the VM and optexe") {
  const std::string source = quoted(fixture("literals.prime"));
  CHECK(run(quoted(Primec) + " --emit=vm " + source) == 0);
  CHECK(run(quoted(build("literals"))) == 0);
}

TEST_CASE("a typed i32 operand still cannot be compared with a narrow array element") {
  const std::string log = scratch("literal_mix.log");
  CHECK(run(quoted(Primec) + " --emit=vm " + quoted(fixture("literal_mix.prime")) + " > " +
            quoted(log) + " 2>&1") != 0);
  CHECK(readFile(log).find("i8, i16, u16 and u32 operands cannot be mixed") != std::string::npos);
}

TEST_CASE("a plain literal takes the narrow type of a field of a namespaced struct field") {
  const std::string source = quoted(fixture("nested_field.prime"));
  CHECK(run(quoted(Primec) + " --emit=vm " + source) == 0);
  CHECK(run(quoted(build("nested_field"))) == 0);
}

TEST_SUITE_END();
