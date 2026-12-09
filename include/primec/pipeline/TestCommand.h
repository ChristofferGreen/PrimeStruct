#pragma once

// `primec --test <file>`: compiles the program as a module (the way `--emit=outline` does), finds the `[test]`
// definitions of the program's own files (not the stdlib's), and runs each on the VM in sorted path order, compiling the
// program once per test with that test as the entry point. A test passes when it ends normally and fails when it faults
// (a failed `require(...)`, an out-of-range index, a stop) or returns a non-zero `i32`; the fault text follows the
// path. One line per test is written to `out` (`pass /path` or `fail /path: reason`), then a summary line. A program
// without tests says so and exits 0; the exit status is 1 when a test failed and 2 when the program does not compile.

#include "primec/backend/IrBackends.h"
#include "primec/support/Options.h"

#include <ostream>

namespace primec {

int runTestCommand(const Options &options,
                   const IrBackend &vmBackend,
                   std::ostream &out,
                   std::ostream &err);

} // namespace primec
