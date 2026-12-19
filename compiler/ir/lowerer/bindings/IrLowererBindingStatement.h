#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// A binding statement `[type] name{initializer}`: declares the local and emits its initial value. The rules run in
// order: uninitialized storage, a task spawn, a sum local, a struct local, a string, a scalar struct copied from a
// place, and every other value (bindings of collections, references, pointers, files and scalars). Returns no value
// when `stmt` is not a binding, true when lowered and false with the error set on failure.
std::optional<bool>
tryLowerBindingStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn);

} // namespace primec::ir_lowerer
