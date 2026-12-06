#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "primec/ir_lowerer/IrLowererStatementCallHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerInlineCallCleanupStepInput {
  IrFunction *function = nullptr;
  const std::vector<size_t> *returnJumps = nullptr;
  ActionFn emitCurrentFileScopeCleanup;
  ActionFn popFileScope;
};

bool computeInlineBodyActiveOperandDepth(
    const IrFunction &function,
    const IrModule *module,
    const std::unordered_map<size_t, uint32_t> *placeholderCallPopsByInstruction,
    const std::vector<size_t> &returnJumps,
    size_t bodyStartInstructionIndex,
    size_t targetInstructionIndex,
    size_t &depthOut);

void emitInlineExitOperandStackPop(
    IrFunction &function,
    const IrModule *module,
    const std::unordered_map<size_t, uint32_t> *placeholderCallPopsByInstruction,
    const std::vector<size_t> &returnJumps,
    size_t bodyStartInstructionIndex);

bool runLowerInlineCallCleanupStep(const LowerInlineCallCleanupStepInput &input,
                                   std::string &errorOut);

} // namespace primec::ir_lowerer
