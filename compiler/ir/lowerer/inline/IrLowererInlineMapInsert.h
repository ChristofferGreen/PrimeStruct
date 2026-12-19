#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <vector>

#include "inline/IrLowererInlineCallContext.h"

namespace primec::ir_lowerer {

// The generated canonical map insert helpers (`insertImpl` and `insertRefImpl`) are lowered as one builtin
// overwrite-or-grow sequence on the flat map storage instead of expanding their bodies.
bool isGeneratedMapInsertHelper(const HirDefinitionView &callee);

// Emits the sequence for the call whose parameters are bound in `calleeLocals`, and leaves the inlined call
// (file scope, inline stack). nullopt when the receiver is an experimental map struct: its helper is expanded.
std::optional<bool> tryEmitGeneratedMapInsert(const InlineCallContext &context,
                                              LocalMap &calleeLocals,
                                              const std::vector<HirExprPtr> &orderedArgs,
                                              const std::function<void()> &popInlineStack);

} // namespace primec::ir_lowerer
