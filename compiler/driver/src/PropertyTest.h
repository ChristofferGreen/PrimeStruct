#pragma once

// Runs one parameterized `[test]` as a property (docs/spec/integration-and-tooling.md, Property tests): the program is
// compiled once with a generated entry function, and each trial patches the entry's input slots in the compiled module
// and runs it on the VM. A failing trial is shrunk to a minimal counterexample.

#include "primec/ast/Ast.h"
#include "primec/backend/IrBackends.h"
#include "primec/pipeline/TestCommand.h"
#include "primec/support/Options.h"

#include <cstdint>
#include <string>

namespace primec {

struct PropertyReport {
  bool passed = false;
  // Trials that ran the test body, and draws a `require(...)` precondition discarded.
  int trials = 0;
  int discarded = 0;
  // A failure: why the test failed, the minimal inputs (`n = 3, values = [1, 2]`), and where they came from.
  std::string reason;
  std::string counterexample;
  uint64_t seed = 0;
  int failingTrial = 0;
  int shrinkSteps = 0;
};

PropertyReport runPropertyTest(const Options &options,
                               const IrBackend &vmBackend,
                               const TestExecutor &execute,
                               const Program &program,
                               const Definition &test);

} // namespace primec
