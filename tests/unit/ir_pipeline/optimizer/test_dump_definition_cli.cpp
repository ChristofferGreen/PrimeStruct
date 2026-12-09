#include "primec/testing/DumpNormalization.h"
#include "primec/testing/TestScratch.h"

#include "third_party/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.dump_definition_cli");

// `--dump-definition <path>` and `--dump-instance <n>` (docs/spec/integration-and-tooling.md, Dump one definition): a
// `--dump-stage ast-semantic` or `ir-lowered` listing limited to one definition. The tests run the primec binary from
// the build directory.

namespace {

struct RunResult {
  int exitCode = -1;
  std::string out;
  std::string err;
};

std::string readFile(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

RunResult runCommand(const std::string &command) {
  const std::filesystem::path outPath =
      primec::testing::testScratchPath("dump_definition_cli/stdout.txt");
  const std::filesystem::path errPath =
      primec::testing::testScratchPath("dump_definition_cli/stderr.txt");
  std::filesystem::create_directories(outPath.parent_path());
  const int status = std::system(
      (command + " > '" + outPath.string() + "' 2> '" + errPath.string() + "'").c_str());
  RunResult result;
#if defined(__unix__) || defined(__APPLE__)
  result.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
  result.exitCode = status;
#endif
  result.out = readFile(outPath);
  result.err = readFile(errPath);
  return result;
}

// Three definitions in a namespace (two plain functions and a template that is instantiated twice) and a main that
// reaches all of them.
std::string writeProgram() {
  const char *text = R"(namespace shop {
  [i32 effects(none)]
  double_it([i32] value) {
    return(value * 2)
  }

  [i32 effects(none)]
  plus_one([i32] value) {
    return(value + 1)
  }

  [i32 effects(none)]
  sum_to([i32] n) {
    if(n < 2) {
      return(n)
    }
    return(n + sum_to(n - 1))
  }

  [T effects(none)]
  larger<T>([T] first, [T] second) {
    if(first > second) {
      return(first)
    }
    return(second)
  }
}

[int effects(io_out)]
main() {
  [i32] bigger{/shop/larger(3, 4)}
  [f32] wide{/shop/larger(1.5, 0.5)}
  print_line(/shop/double_it(bigger))
  print_line(/shop/plus_one(bigger))
  print_line(/shop/sum_to(bigger))
  return(0)
}
)";
  const std::filesystem::path path =
      primec::testing::testScratchPath("dump_definition_cli/program.prime");
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path) << text;
  return path.string();
}

bool contains(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("an ast-semantic dump of one definition holds that definition and no other") {
  const std::string source = writeProgram();
  const RunResult all = runCommand("./primec --emit=vm --dump-stage ast-semantic " + source);
  const RunResult one = runCommand(
      "./primec --emit=vm --dump-stage ast-semantic --dump-definition /shop/double_it " + source);
  REQUIRE(all.exitCode == 0);
  REQUIRE(one.exitCode == 0);
  CHECK(contains(all.out, "plus_one"));
  CHECK(contains(all.out, "main"));
  CHECK(one.out.rfind("ast {", 0) == 0);
  CHECK(contains(one.out, "double_it"));
  CHECK_FALSE(contains(one.out, "plus_one"));
  CHECK_FALSE(contains(one.out, "main"));
  CHECK_FALSE(contains(one.out, "larger"));
  // The same flags give the same text again.
  const RunResult again = runCommand(
      "./primec --emit=vm --dump-stage ast-semantic --dump-definition /shop/double_it " + source);
  CHECK(primec::testing::stripDumpTimings(one.out) == primec::testing::stripDumpTimings(again.out));
  // The `=` spelling of the flag is the same flag.
  const RunResult equals = runCommand(
      "./primec --emit=vm --dump-stage=ast-semantic --dump-definition=/shop/double_it " + source);
  CHECK(primec::testing::stripDumpTimings(one.out) ==
        primec::testing::stripDumpTimings(equals.out));
}

TEST_CASE(
    "a template instance is selectable and the first is dumped and named without --dump-instance") {
  const std::string source = writeProgram();
  const std::string base =
      "./primec --emit=vm --dump-stage ast-semantic --dump-definition /shop/larger ";
  const RunResult first = runCommand(base + source);
  const RunResult zero = runCommand(base + "--dump-instance 0 " + source);
  const RunResult second = runCommand(base + "--dump-instance 1 " + source);
  REQUIRE(first.exitCode == 0);
  REQUIRE(zero.exitCode == 0);
  REQUIRE(second.exitCode == 0);
  CHECK(first.out.rfind("instance 0 of 2: /shop/larger__t", 0) == 0);
  CHECK(second.out.rfind("instance 1 of 2: /shop/larger__t", 0) == 0);
  CHECK(primec::testing::stripDumpTimings(first.out) ==
        primec::testing::stripDumpTimings(zero.out));
  CHECK(first.out != second.out);
  CHECK_FALSE(contains(first.out, "double_it"));
  // There are two instances, numbered from 0.
  const RunResult third = runCommand(base + "--dump-instance 2 " + source);
  CHECK(third.exitCode == 2);
  CHECK(contains(third.err, "/shop/larger has 2 instances"));
  // A definition that is no template has no instances.
  const RunResult plain = runCommand("./primec --emit=vm --dump-stage ast-semantic "
                                     "--dump-definition /shop/double_it --dump-instance 0 " +
                                     source);
  CHECK(plain.exitCode == 2);
  CHECK(contains(plain.err, "/shop/double_it is not a template"));
}

TEST_CASE("an unknown path is exit code 2 and names the path") {
  const std::string source = writeProgram();
  const RunResult unknown = runCommand(
      "./primec --emit=vm --dump-stage ast-semantic --dump-definition /shop/nothing " + source);
  CHECK(unknown.exitCode == 2);
  CHECK(unknown.out.empty());
  CHECK(contains(unknown.err, "/shop/nothing"));
  const RunResult unknownIr = runCommand(
      "./primec --emit=vm --dump-stage ir-lowered --dump-definition /shop/nothing " + source);
  CHECK(unknownIr.exitCode == 2);
  CHECK(contains(unknownIr.err, "/shop/nothing"));
}

TEST_CASE("a namespace path dumps what is beneath it") {
  const std::string source = writeProgram();
  const RunResult shop =
      runCommand("./primec --emit=vm --dump-stage ast-semantic --dump-definition /shop " + source);
  REQUIRE(shop.exitCode == 0);
  CHECK(contains(shop.out, "double_it"));
  CHECK(contains(shop.out, "plus_one"));
  CHECK_FALSE(contains(shop.out, "main"));
}

TEST_CASE("an ir-lowered dump of one definition holds the function it lowers to and no other") {
  const std::string source = writeProgram();
  const RunResult all = runCommand("./primec --emit=vm --dump-stage ir-lowered " + source);
  const RunResult one = runCommand(
      "./primec --emit=vm --dump-stage ir-lowered --dump-definition /shop/sum_to " + source);
  REQUIRE(all.exitCode == 0);
  REQUIRE(one.exitCode == 0);
  CHECK(contains(all.out, "ir_module_v1"));
  CHECK(contains(all.out, " /main "));
  CHECK(one.out.rfind("function ", 0) == 0);
  CHECK(contains(one.out, " /shop/sum_to "));
  CHECK_FALSE(contains(one.out, "/shop/double_it"));
  CHECK_FALSE(contains(one.out, "ir_module_v1"));
  // The listing is the one the whole dump prints for that function.
  CHECK(contains(all.out, one.out));
  // A definition inlined at every call has no function of its own.
  const RunResult inlined = runCommand(
      "./primec --emit=vm --dump-stage ir-lowered --dump-definition /shop/double_it " + source);
  CHECK(inlined.exitCode == 2);
  CHECK(contains(inlined.err, "/shop/double_it has no lowered function"));
  // So is a template instance that is inlined.
  const RunResult instance = runCommand("./primec --emit=vm --dump-stage ir-lowered "
                                        "--dump-definition /shop/larger --dump-instance 1 " +
                                        source);
  CHECK(instance.exitCode == 2);
  CHECK(contains(instance.err, "/shop/larger has no lowered function"));
}

TEST_CASE("the other stages and a missing --dump-stage refuse the flags") {
  const std::string source = writeProgram();
  const RunResult hir =
      runCommand("./primec --emit=vm --dump-stage hir --dump-definition /shop/double_it " + source);
  CHECK(hir.exitCode == 2);
  CHECK(contains(hir.err, "--dump-definition does not filter --dump-stage hir"));
  const RunResult optimized = runCommand(
      "./primec --emit=vm --dump-stage ir-optimized --dump-definition /shop/double_it " + source);
  CHECK(optimized.exitCode == 2);
  CHECK(contains(optimized.err, "--dump-definition does not filter --dump-stage ir-optimized"));
  const RunResult noStage =
      runCommand("./primec --emit=vm --dump-definition /shop/double_it " + source);
  CHECK(noStage.exitCode == 2);
  CHECK(contains(noStage.err, "--dump-definition requires --dump-stage"));
  const RunResult instanceOnly =
      runCommand("./primec --emit=vm --dump-stage ast-semantic --dump-instance 0 " + source);
  CHECK(instanceOnly.exitCode == 2);
  CHECK(contains(instanceOnly.err, "--dump-instance requires --dump-definition"));
  const RunResult notNumber = runCommand(
      "./primec --emit=vm --dump-stage ast-semantic --dump-definition /main --dump-instance x " +
      source);
  CHECK(notNumber.exitCode == 2);
  CHECK(contains(notNumber.err, "--dump-instance expects a number"));
}

TEST_CASE("the usage text lists the flags") {
  const RunResult usage = runCommand("./primec --help");
  const std::string text = usage.out + usage.err;
  CHECK(contains(text, "--dump-definition <path>"));
  CHECK(contains(text, "--dump-instance <n>"));
}

TEST_SUITE_END();
