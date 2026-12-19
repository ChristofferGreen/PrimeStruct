#pragma once

#include "statements/IrLowererStatementServices.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

// Lowers one statement: the rules in order (bindings, uninitialized storage, builtin statements, `return`, `match`,
// loops, expression statements) and then the call statements. Returns false with the error set on failure.
bool lowerStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn);

// Lowers a statement and destroys the hidden locals its expressions made (a vector temporary an element was read
// from) once it is lowered; a scope that ended inside the statement has destroyed its own already. A `return`
// leaves them to the scope: its exit path destroys them after the value is copied out.
bool emitStatementWithTemporaries(const StatementServices &s,
                                  const HirExprView &stmt,
                                  LocalMap &localsIn);

} // namespace primec::ir_lowerer
