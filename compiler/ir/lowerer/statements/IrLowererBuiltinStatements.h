#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// The statements that lower through a builtin of their own. Each returns no value when `stmt` is not the statement
// it handles, true when emitted and false with the error set on failure.

// `print`, `print_line`, `print_error` and `print_line_error` written to a path-space receiver.
std::optional<bool> tryLowerPrintPathSpaceStatement(const StatementServices &s,
                                                    const HirExprView &stmt,
                                                    LocalMap &localsIn);

// `pick(value) { ... }` over a sum, as a statement.
std::optional<bool>
tryLowerPickStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn);

// `match(value) { ... }` as a statement: expanded to an `if` chain and lowered as one.
std::optional<bool>
tryLowerMatchIfStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn);

} // namespace primec::ir_lowerer
