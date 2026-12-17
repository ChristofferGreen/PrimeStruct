#include "../test_compile_run_helpers.h"

#include "test_compile_run_smoke_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.smoke");

// Narrow integer struct fields, array elements and pointer targets (`i8`, `i16`, `u16`, `u32`) on the native and Wasm
// backends. `memory.prime` returns the number of the first wrong boundary answer, or 0; `out_of_range.prime` indexes
// past the end of an `array<i16>` and fails with the code 3.

namespace {

std::string narrowFixture(const std::string &name) {
  return std::string(PRIMESTRUCT_SOURCE_DIR) + "/tests/fixtures/narrow_memory/" + name;
}

// Compiles `name` to a native executable and returns its path.
std::string buildNative(const std::string &name) {
  const std::string program = (testScratchPath("") / ("primec_narrow_native_" + name)).string();
  REQUIRE(runCommand("./primec --emit=native " + quoteShellArg(narrowFixture(name + ".prime")) +
                     " -o " + quoteShellArg(program) + " --entry /main") == 0);
  return program;
}

// Compiles `name` for the browser profile (no host imports) and runs `main` under Node; false without Node.
bool runWasm(const std::string &name, std::string &result) {
  if (!hasNode()) {
    MESSAGE("SKIP: node is unavailable; the Wasm output was not run");
    return false;
  }
  const std::string wasmPath =
      (testScratchPath("") / ("primec_narrow_wasm_" + name + ".wasm")).string();
  REQUIRE(runCommand("./primec --emit=wasm --wasm-profile browser --default-effects=none " +
                     quoteShellArg(narrowFixture(name + ".prime")) + " -o " +
                     quoteShellArg(wasmPath) + " --entry /main") == 0);
  std::string error;
  REQUIRE_MESSAGE(runWasmMainViaNode(wasmPath, result, error), error);
  return true;
}

} // namespace

TEST_CASE("native stores and loads narrow integers at their boundaries") {
  CHECK(runCommand(quoteShellArg(buildNative("memory"))) == 0);
}

TEST_CASE("native faults on an index past the end of an array of i16") {
  const std::string program = buildNative("out_of_range");
  const std::string errPath = program + ".err";
  CHECK(runCommand(quoteShellArg(program) + " 2> " + quoteShellArg(errPath)) == 3);
  CHECK(readFile(errPath).find("array index out of bounds") != std::string::npos);
}

TEST_CASE("wasm stores and loads narrow integers at their boundaries") {
  std::string result;
  if (runWasm("memory", result)) {
    CHECK(result == "0");
  }
}

TEST_CASE("wasm returns the failure code for an index past the end of an array of i16") {
  std::string result;
  if (runWasm("out_of_range", result)) {
    CHECK(result == "3");
  }
}

TEST_SUITE_END();
