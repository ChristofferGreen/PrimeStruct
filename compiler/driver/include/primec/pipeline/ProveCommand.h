#pragma once

// `primec --prove <file>`: compiles the program as a module (the way `--emit=outline` and `--test` do), builds the
// verification conditions of every `[pure prove]` function of the program's own files (primec/pipeline/ProveVc.h), and
// asks an SMT solver to discharge them. The solver is found on `PATH` (`z3`, then `cvc5`; `--prove-solver` names
// another) and runs under a deterministic step budget (`--prove-rlimit`, never a wall-clock timeout).
//
// One line per obligation is written to `out`, in function and source order:
//   proved|failed|unknown|unsupported <function>: <kind>: <what> (<file>:<line>:<column>)
// then one summary line. `--emit-smt` writes the SMT-LIB2 scripts instead and needs no solver. With
// `--emit-diagnostics` each obligation that is not proved is also a diagnostic record on `err`.
//
// Exit status: 0 when every obligation is proved (or there is no `[prove]` function), 1 when one is not, 2 when the
// program does not compile or no solver is available.

#include "primec/support/Options.h"

#include <ostream>

namespace primec {

int runProveCommand(const Options &options, std::ostream &out, std::ostream &err);

} // namespace primec
