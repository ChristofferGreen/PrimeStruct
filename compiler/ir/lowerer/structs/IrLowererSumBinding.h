#pragma once

#include <optional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// A `Reference<Sum>` or `Pointer<Sum>` binding whose target is the stdlib Result sum takes the Result's shape
// (`info`), so reads through it see the sum.
void applyWrappedStdlibResultSumBindingInfo(const StatementServices &s,
                                            const HirExprView &stmt,
                                            const HirExprView &bindingTypeExpr,
                                            LocalInfo &info);

// The sum definition a binding of a value local declares: from the local's struct type, the declared type, or what
// the semantic product recorded for the binding and its initializer. Null when the binding is not a sum.
HirDefinitionPtr resolveBindingSumDefinition(const StatementServices &s,
                                             const HirExprView &stmt,
                                             const HirExprView &init,
                                             const HirExprView &bindingTypeExpr,
                                             const LocalInfo &info);

// Lowers the binding of a sum local: the storage and header, the move or construction of the initializer into it,
// and the drop entry that destroys a payload that needs it.
bool lowerSumBinding(const StatementServices &s,
                     const HirExprView &stmt,
                     const HirExprView &init,
                     const HirDefinitionView &sumDef,
                     LocalInfo &info,
                     LocalMap &localsIn);

} // namespace primec::ir_lowerer
