#pragma once

#include "statements/IrLowererStatementServices.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

// A call statement that no earlier rule took: the calls the statement step lowers (path-space builtins, collection
// mutation, struct copies, destroys and the rest). Returns false with the error set on failure.
bool lowerCallStatement(const StatementServices &s,
                        const HirExprView &stmt,
                        const LocalMap &localsIn);

} // namespace primec::ir_lowerer
