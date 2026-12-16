#pragma once

#include "inline/IrLowererInlineCallContext.h"

namespace primec::ir_lowerer {

// A call of an `[extern]` definition with a C ABI whose parameters and result are scalars (`i8` to `u64`, `f32`,
// `f64`, `bool`): the arguments on the stack in order, then CallForeign of the module's foreign import of it (added
// on the first call), then the narrow-integer cut of the result. Any other abi, parameter or result type is a named
// lowering error.
bool emitInlineForeignCall(const InlineCallContext &context);

} // namespace primec::ir_lowerer
