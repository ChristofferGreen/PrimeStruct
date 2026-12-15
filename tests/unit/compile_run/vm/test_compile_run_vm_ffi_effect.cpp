#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.ffi_effect");

namespace {

const char *CalleeWithFfi = R"(
[effects(ffi), return<int>]
foreign_answer() {
  return(42)
}
)";

// Compiles `source` with `flags` and returns the exit code of the compiler (the VM exit code of a run is the result).
int runWith(const std::string &name, const std::string &source, const std::string &flags, std::string &stderrText) {
  const std::string srcPath = writeTemp("ffi_effect_" + name + ".prime", source);
  const std::string errPath = (testScratchPath("") / ("ffi_effect_" + name + ".err.txt")).string();
  const int code = runCommand("./primec --emit=vm " + flags + " " + quoteShellArg(srcPath) + " --entry /main 2> " +
                              quoteShellArg(errPath));
  stderrText = readFile(errPath);
  return code;
}

} // namespace

TEST_CASE("a definition with effects(ffi) runs when its caller names ffi") {
  std::string errors;
  CHECK(runWith("named", std::string(CalleeWithFfi) +
                             "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "", errors) == 42);
}

TEST_CASE("a caller without the ffi effect is rejected") {
  std::string errors;
  CHECK(runWith("missing", std::string(CalleeWithFfi) +
                               "\n[effects(io_out), return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "", errors) != 42);
  CHECK(errors.find("requires ffi effect") != std::string::npos);
}

TEST_CASE("ffi is not a default effect") {
  std::string errors;
  CHECK(runWith("default", std::string(CalleeWithFfi) + "\n[return<int>]\nmain() {\n  return(foreign_answer())\n}\n",
                "", errors) != 42);
  CHECK(errors.find("requires ffi effect") != std::string::npos);
}

TEST_CASE("the build profile does not allow the ffi effect") {
  std::string errors;
  const std::string source =
      std::string(CalleeWithFfi) + "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n";
  CHECK(runWith("build_profile", source, "--profile build", errors) != 42);
  CHECK(errors.find("effect ffi, outside the allowed effects") != std::string::npos);
}

TEST_CASE("--allow-effects accepts ffi by name and rejects a misspelling") {
  std::string errors;
  const std::string source =
      std::string(CalleeWithFfi) + "\n[effects(ffi), return<int>]\nmain() {\n  return(foreign_answer())\n}\n";
  CHECK(runWith("allow_ffi", source, "--allow-effects=ffi", errors) == 42);
  CHECK(runWith("allow_typo", source, "--allow-effects=fii", errors) != 42);
  CHECK(errors.find("unknown effect in --allow-effects: fii") != std::string::npos);
}

TEST_SUITE_END();
