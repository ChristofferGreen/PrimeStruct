#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.quantifiers");

namespace {

std::string quantifierFixture() {
  return (std::filesystem::path(__FILE__).parent_path() /
          "../../../fixtures/quantifiers/bounded.prime")
      .lexically_normal()
      .string();
}

// Compiles `source` for the VM and returns the exit code; the diagnostics land in `errors`.
int compileOnVm(const std::string &name, const std::string &source, std::string &errors) {
  const std::string srcPath = writeTemp("quantifier_" + name + ".prime", source);
  const std::string errPath = (testScratchPath("") / ("quantifier_" + name + ".err.txt")).string();
  const int code = runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " > /dev/null 2> " +
                              quoteShellArg(errPath));
  errors = readFile(errPath);
  return code;
}

std::string program(const std::string &body) {
  return "[return<int>]\nmain() {\n  [bool] answer{" + body + "}\n  return(0)\n}\n";
}

} // namespace

TEST_CASE("bounded quantifiers and implication run on the VM") {
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(quantifierFixture())) == 0);
}

TEST_CASE("bounded quantifiers and implication run on optexe") {
  const std::string output = (testScratchPath("") / "quantifier_optexe").string();
  REQUIRE(runCommand("./primec --emit=optexe " + quoteShellArg(quantifierFixture()) + " -o " +
                     quoteShellArg(output)) == 0);
  CHECK(runCommand(quoteShellArg(output)) == 0);
}

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
TEST_CASE("bounded quantifiers and implication run on arm64 native") {
  const std::string output = (testScratchPath("") / "quantifier_native").string();
  REQUIRE(runCommand("./primec --emit=native " + quoteShellArg(quantifierFixture()) + " -o " +
                     quoteShellArg(output)) == 0);
  CHECK(runCommand(quoteShellArg(output)) == 0);
}
#endif

TEST_CASE("a quantifier over an empty range decides without running its predicate") {
  const std::string source =
      "[return<int>]\nmain() {\n  [i32] low{4}\n  [bool] every{forall(k in low..2) { false }}\n"
      "  [bool] some{exists(k in low..2) { true }}\n  if(!every || some) { return(1) }\n  "
      "return(0)\n}\n";
  std::string errors;
  CHECK(compileOnVm("empty_range", source, errors) == 0);
  CHECK_MESSAGE(errors.empty(), errors);
}

TEST_CASE("a quantifier whose predicate is not a bool is rejected") {
  std::string errors;
  CHECK(compileOnVm("not_bool", program("forall(k in 0..3) { k }"), errors) != 0);
  CHECK_MESSAGE(errors.find("expected bool, got i32") != std::string::npos, errors);
}

TEST_CASE("a quantifier with a malformed range or body is rejected") {
  std::string errors;
  CHECK(compileOnVm("no_range", program("forall(0..3) { true }"), errors) != 0);
  CHECK(compileOnVm("two_bodies", program("exists(k in 0..3) { true false }"), errors) != 0);
  CHECK_MESSAGE(errors.find("exists takes a range and one predicate") != std::string::npos, errors);
}
