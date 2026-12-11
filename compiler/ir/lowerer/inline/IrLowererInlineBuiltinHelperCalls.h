#pragma once

#include <optional>

#include "inline/IrLowererInlineCallContext.h"

namespace primec::ir_lowerer {

// The calls of a definition that lower to a few instructions around the receiver instead of an expansion: a
// builtin collection built by its constructor, the field accessors of a `Vector` record, and the
// internal soa metadata reads and writes. nullopt when the callee is none of them, else whether the lowering
// succeeded.
std::optional<bool> tryEmitInlineBuiltinHelperCall(const InlineCallContext &context);

} // namespace primec::ir_lowerer
