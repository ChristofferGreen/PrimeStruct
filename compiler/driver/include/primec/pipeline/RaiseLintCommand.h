#pragma once

// `primec --lint=raise <file>`: compiles the program as a module (the way `--emit=outline` does), runs the raise lint
// (RaiseLint.h) over the user's own source files and prints one warning per finding on stderr, as JSON with
// `--emit-diagnostics` (each carries the replacement as a fix) and as text otherwise. Nothing is written and the exit
// status is 0 when the program compiles, whatever the lint finds; a program that does not compile reports its error
// the way any compile does. With `--emit=outline` the findings are not printed: the program's outline (ProgramOutline.h)
// is written to `out` with the raisable and low-level counts of every definition and the findings listed.

#include "primec/pipeline/CompilePipeline.h"
#include "primec/pipeline/RaiseLint.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/Options.h"

#include <ostream>
#include <vector>

namespace primec {

// The finding as a diagnostic: severity `warning`, the code of the rule, the span of the original text and the
// replacement as a fix.
DiagnosticRecord raiseFindingDiagnostic(const RaiseFinding &finding);

// The user's own files of a compiled program: the primary file and the user files it imports, read from disk (the
// stdlib is left out). Shared with `--lint=format`.
std::vector<RaiseLintFile> userSourceFiles(const CompilePipelineOutput &output,
                                           const Options &options);

int runRaiseLintCommand(const Options &options, std::ostream &out, std::ostream &err);

} // namespace primec
