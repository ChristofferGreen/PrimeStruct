#pragma once

// Runs one parameterized `[test]` as a property (docs/spec/integration-and-tooling.md, Property tests): the program is
// compiled once with a generated entry function, and each trial patches the entry's input slots in the compiled module
// and runs it on the VM. A failing trial is shrunk to a minimal counterexample.

#include "PropertyValue.h"
#include "PropertyWrapper.h"

#include "primec/ast/Ast.h"
#include "primec/backend/IrBackends.h"
#include "primec/pipeline/TestCommand.h"
#include "primec/support/Options.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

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

// One run of a function on inputs the caller chose (the replay of a solver model in `primec --prove`).
enum class ReplayStatus {
  // The function was not run: `reason` says why (it does not compile as an entry, or the inputs do not fit its types).
  NotRun,
  // It ended normally.
  Passed,
  // A `require` of the function itself failed: the inputs are outside what it takes.
  Discarded,
  // It faulted, failed an `ensure`, or returned non-zero: `reason` holds the text.
  Failed,
};

// A place the run went through, in source terms.
struct ReplayStep {
  std::string function;
  int line = 0;
  int column = 0;
};

struct ReplayReport {
  ReplayStatus status = ReplayStatus::NotRun;
  std::string reason;
  std::vector<property::PropertyParameter> parameters;
  std::vector<property::Value> values;
  // The last places the run went through (consecutive repeats of one place are one step), oldest first, and the number
  // of instructions the run executed in all.
  std::vector<ReplayStep> trace;
  uint64_t instructions = 0;
};

// Fills the values of the parameters (it sees their resolved types); false with `error` set when it cannot.
using ReplayFill = std::function<bool(const std::vector<property::PropertyParameter> &parameters,
                                      std::vector<property::Value> &values,
                                      std::string &error)>;

// Compiles the program with a generated entry that calls `definition` with the values `fill` chose, and runs it on the
// VM. `traceWindow` bounds the instructions kept for the trace.
ReplayReport replayOnVm(const Options &options,
                        const IrBackend &vmBackend,
                        const Program &program,
                        const Definition &definition,
                        const ReplayFill &fill,
                        size_t traceWindow);

} // namespace primec
