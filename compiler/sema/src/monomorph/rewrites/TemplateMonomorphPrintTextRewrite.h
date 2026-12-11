#pragma once

#include <string>

#include "monomorph/rewrites/TemplateMonomorphExpectedTypeSites.h"

namespace primec {

// `print`, `print_line`, `print_error` and `print_line_error` of a stdlib `String` or `StringView` (docs/spec/
// host-and-core-library.md, print) write the text's bytes: the call becomes `/std/text/printString(text, newline)`
// (`printStringError` for the error forms) or `/std/text/view/printView(text, newline)` (`printViewError`), which
// require the same `io_out` or `io_err` effect as the builtin. Any other argument is left to the builtin.
void rewritePrintOfText(Expr &expr, const ExpectedTypeScope &scope);

} // namespace primec
