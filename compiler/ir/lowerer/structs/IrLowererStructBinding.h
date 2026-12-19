#pragma once

#include "statements/IrLowererStatementServices.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

// A binding of a value local with no declared struct type takes the struct of the initializer's callee, or of the
// first declared type that names a struct (or one of the stdlib error structs).
void inferBindingStructType(const StatementServices &s,
                            const HirExprView &stmt,
                            const HirExprView &init,
                            const HirExprView &bindingTypeExpr,
                            LocalInfo &info);

// Lowers the binding of a struct value local: resolves the surface of the initializer, then lowers a map-like
// initializer, a brace constructor or a copy of another struct into the local's slots.
bool lowerStructBinding(const StatementServices &s,
                        const HirExprView &stmt,
                        const HirExprView &init,
                        LocalInfo &info,
                        LocalMap &localsIn);

} // namespace primec::ir_lowerer
