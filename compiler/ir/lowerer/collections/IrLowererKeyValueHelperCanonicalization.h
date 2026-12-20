#pragma once

#include "core/IrLowererHirExprView.h"
#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// `count`, `contains` and `tryAt` spelled with a path, a namespace or template arguments, when no stdlib definition
// of that path exists, are the builtin helpers: renames the call (and every call nested in it) to the bare name.
// Whether some call of the expression has an explicit builtin key-value helper spelling to rewrite.
bool needsKeyValueHelperCanonicalization(const StatementServices &s, const HirExprView &exprIn);

void canonicalizeExplicitBuiltinKeyValueHelpers(const StatementServices &s, HirBuiltExpr &expr);

} // namespace primec::ir_lowerer
