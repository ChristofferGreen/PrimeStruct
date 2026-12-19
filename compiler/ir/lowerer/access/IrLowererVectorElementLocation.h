#pragma once

#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

// `location(at(values, index))` (`location(values[i])`, `location(holder.items[i])`) on a vector place: pushes the
// address of that element in the vector's buffer, range checked for `at`. Sets `handled` only when `target` is such
// an element read; a `vector<u8>` element (packed bytes, no slot of its own) is an error.
bool emitVectorElementLocation(const HirExprView &target,
                               ConversionsAndCallsOperatorContext &context,
                               bool &handled);

} // namespace primec::ir_lowerer
