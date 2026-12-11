#pragma once

#include "flow/IrLowererTryContext.h"

namespace primec::ir_lowerer {

// The Result type of the operand of a `try`: the semantic-product try fact first, then the operand's own
// type, a field of Result type, or the builtin combinator that produced it. False with `error` set when
// the operand is not a Result.
bool resolveTryOperandResultInfo(const TryContext &context, ResultExprInfo &resultInfo);

} // namespace primec::ir_lowerer
