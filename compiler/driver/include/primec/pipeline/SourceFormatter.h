#pragma once

// The layout of `primec --format` (docs/guides/CodeExamples.md, Formatter): the text of one source file written with one
// canonical layout. The formatter reads the file as tokens (including `//` and `/* */` comments as trivia) and rewrites
// only the whitespace between them, so it keeps every token, every comment, the order of every transform and every
// spelling the raise lint reports (`primec --lint=raise` is the tool for those, and `--format --lint=raise` applies
// both), and it cannot change what the program means; the command still compiles the result and compares the canonical
// form with the original's before it reports anything (FormatCommand.h).

#include <string>

namespace primec {

struct SourceFormatResult {
  // The formatted text; empty when `error` is set.
  std::string text;
  // Set when the file cannot be formatted (it does not lex).
  std::string error;
  // 1-based position of what `error` names (0 when it names no position).
  int line = 0;
  int column = 0;
};

// Formats `text`: indentation of two spaces per open bracket, one space after a comma and none before it or inside
// brackets, binary `+ - * /` between operands with one space each side, a call written without a space before its
// parenthesis, `//` and `/* */` comments kept in place as trivia (leading comments indented with their block, trailing
// same-line comments separated by one space), one blank line (never more) where the file has blank lines and exactly
// one between top-level definitions, no trailing whitespace, LF line ends and one final newline. Idempotent.
SourceFormatResult formatSourceText(const std::string &text);

} // namespace primec
