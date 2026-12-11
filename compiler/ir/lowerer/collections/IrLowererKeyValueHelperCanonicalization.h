#pragma once

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// `count`, `contains` and `tryAt` spelled with a path, a namespace or template arguments, when no stdlib definition
// of that path exists, are the builtin helpers: renames the call (and every call nested in it) to the bare name.
void canonicalizeExplicitBuiltinKeyValueHelpers(const StatementServices &s, Expr &expr);

} // namespace primec::ir_lowerer
