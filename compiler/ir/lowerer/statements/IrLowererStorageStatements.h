#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// `init(slot, value)` and `drop(slot)` on uninitialized storage: the initialized storage owns the value now (the
// value's drop flag is released), and the value is copied into the slot, or the slot's value destroyed. Returns no
// value when `stmt` is neither, true when emitted and false with the error set on failure.
std::optional<bool> tryLowerUninitializedInitDropStatement(const StatementServices &s,
                                                           const HirExprView &stmt,
                                                           LocalMap &localsIn);

// `take(slot)` of uninitialized storage as a statement: the value is moved out and discarded.
std::optional<bool> tryLowerUninitializedTakeStatement(const StatementServices &s,
                                                       const HirExprView &stmt,
                                                       LocalMap &localsIn);

} // namespace primec::ir_lowerer
