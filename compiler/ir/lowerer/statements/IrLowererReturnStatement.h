#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// A `return` statement. In order: an inferred-void definition forwarding a void call runs the call and returns; the
// locals the value hands on are released; a builtin vector held by a place is copied into a vector of its own; a
// Result sum is returned as sum storage and an aggregate is stabilized; then the value is emitted and the exits run.
// Returns no value when `stmt` is not a `return`, true when emitted and false with the error set on failure.
std::optional<bool>
tryLowerReturnStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn);

} // namespace primec::ir_lowerer
