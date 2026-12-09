#pragma once

// `primec --lint=format <file>` (docs/spec/integration-and-tooling.md, Formatter): compiles the program as a module,
// formats each of the user's own source files (SourceFormatter.h) and reports a file whose text differs from its
// formatted text as one warning (code `PSL0005`, rule `format`) that spans the whole file and carries the formatted text
// as its fix, so an AI applies it before a person reviews the change. Like `--format`, a file is reported only when the
// program compiled with the formatted text has the same canonical form; a file with comments, a file that does not lex
// and a file the raise lint exempts (bridge and substrate code) are left out. The warnings go to stderr, as JSON with
// `--emit-diagnostics`; the exit status is 0 whenever the program compiles. Off by default.

#include "primec/support/Diagnostics.h"
#include "primec/support/Options.h"

#include <ostream>
#include <string>

namespace primec {

// The warning of an unformatted file: `file` is the path, `text` the file's text and `formatted` its formatted text.
DiagnosticRecord formatFindingDiagnostic(const std::string &file,
                                         const std::string &text,
                                         const std::string &formatted);

int runFormatLintCommand(const Options &options, std::ostream &out, std::ostream &err);

} // namespace primec
