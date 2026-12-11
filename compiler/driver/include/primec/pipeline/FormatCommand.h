#pragma once

// `primec --format <file>` (docs/guides/CodeExamples.md, Formatter): compiles the program as a module, formats the named file
// (SourceFormatter.h) and prints the result on `out`; with `--write` the file is rewritten when its text changes and
// nothing is printed. Before it reports anything the command compiles the program again with the formatted text in
// place of the file and compares the canonical form (CanonicalProgramText.h) with the original's: a layout that changed
// the program is an error and nothing is printed or written. A program that does not compile, a file that does not lex
// and a file with comments are diagnostics (exit status 2). Only the named file is formatted, so files that
// docs/guides/CodeExamples.md classes as bridge or substrate code keep their layout unless they are named.

#include "primec/support/Options.h"

#include <ostream>

namespace primec {

int runFormatCommand(const Options &options, std::ostream &out, std::ostream &err);

} // namespace primec
