#pragma once

// `primec --test <file>`: compiles the program as a module (the way `--emit=outline` does), finds the `[test]`
// definitions of the program's own files (not the stdlib's), and runs each on the VM in sorted path order, compiling the
// program once per test with that test as the entry point. A test passes when it ends normally and fails when it faults
// (a failed `require(...)`, an out-of-range index, a stop) or returns a non-zero `i32`; the fault text follows the
// path. One line per test is written to `out` (`pass /path` or `fail /path: reason`), then a summary line. A program
// without tests says so and exits 0; the exit status is 1 when a test failed and 2 when the program does not compile.

#include "primec/backend/IrBackends.h"
#include "primec/runtime/VmTestRunner.h"
#include "primec/support/Options.h"

#include <functional>
#include <ostream>
#include <string>
#include <vector>

namespace primec {

// Runs a compiled test module on the VM (`runVmTest`); the command takes it as a parameter so this unit does not link
// the runtime.
using TestExecutor = std::function<VmTestRunResult(const IrModule &, bool collectCoverage)>;

int runTestCommand(const Options &options,
                   const IrBackend &vmBackend,
                   const TestExecutor &execute,
                   std::ostream &out,
                   std::ostream &err);

// Discovers `*_test.prime` files from files and/or directories in deterministic sorted order,
// deduplicating repeated paths. Returns false and sets `error` if an input does not exist or a
// directory contains no `*_test.prime` files.
bool discoverTestFiles(const std::vector<std::string> &inputs,
                       std::vector<std::string> &files,
                       std::string &error);

// Runs multiple test files in parallel using subprocess workers (`selfPath --test <file>` plus
// forwarded compiler flags), buffering each file's output so outputs never interleave.
// Prints deterministic per-file pass/fail lines, buffered failure diagnostics, and a summary line.
// Returns 0 iff all files passed, 1 if any failed, and 2 if launching workers fails.
int runParallelTestCommand(const std::string &selfPath,
                           const Options &options,
                           const std::vector<std::string> &files,
                           std::ostream &out,
                           std::ostream &err);

} // namespace primec
