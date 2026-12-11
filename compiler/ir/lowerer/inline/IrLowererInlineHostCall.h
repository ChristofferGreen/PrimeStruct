#pragma once

#include "inline/IrLowererInlineCallContext.h"

namespace primec::ir_lowerer {

// A call of a `[host]` definition: the arguments on the stack, then CallHost of the module's import of it (added
// on the first call). A String argument is passed as its data block; a String result is built around the text
// block the host returned.
bool emitInlineHostCall(const InlineCallContext &context);

} // namespace primec::ir_lowerer
