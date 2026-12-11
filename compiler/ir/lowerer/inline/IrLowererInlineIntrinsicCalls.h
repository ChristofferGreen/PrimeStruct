#pragma once

#include <optional>

#include "inline/IrLowererInlineCallContext.h"

namespace primec::ir_lowerer {

// The calls of a definition that lower to one opcode instead of a call or an expansion: the atomic, mutex and
// channel operations of /std/sync. nullopt when the callee is none of them, else whether the lowering succeeded.
std::optional<bool> tryEmitInlineIntrinsicCall(const InlineCallContext &context);

} // namespace primec::ir_lowerer
