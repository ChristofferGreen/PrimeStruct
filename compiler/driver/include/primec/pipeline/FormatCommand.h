#pragma once

// `primec --format <file>` (docs/guides/CodeExamples.md, Formatter): compiles the program as a module, formats the named file
// (SourceFormatter.h, keeping `//` and `/* */` comments in place as trivia) and prints the result on `out`; with `--write`
// the file is rewritten when its text changes and nothing is printed. With `--lint=raise`, verified raise-lint fixes for
// the named file are applied before layout formatting. Before it reports anything the command compiles the program again
// with the formatted text in place of the file and compares the canonical form (CanonicalProgramText.h) with the
// pre-format canonical form: a layout that changed the program is an error and nothing is printed or written. A program
// that does not compile and a file that does not lex are diagnostics (exit status 2). Only the named file is formatted,
// so files that docs/guides/CodeExamples.md classes as bridge or substrate code keep their layout unless they are named.

#include "primec/support/Options.h"

#include <ostream>

namespace primec {

int runFormatCommand(const Options &options, std::ostream &out, std::ostream &err);

} // namespace primec
