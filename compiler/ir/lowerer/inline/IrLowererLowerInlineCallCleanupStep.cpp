#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"

#include "primec/ir/IrCfg.h"
#include "primec/ir/IrOpcodeTable.h"

#include <unordered_set>

namespace primec::ir_lowerer {

bool computeInlineBodyActiveOperandDepth(
    const IrFunction &function,
    const IrModule *module,
    const std::unordered_map<size_t, uint32_t> *placeholderCallPopsByInstruction,
    const std::vector<size_t> &returnJumps,
    size_t bodyStartInstructionIndex,
    size_t targetInstructionIndex,
    size_t &depthOut) {
  depthOut = 0;
  if (targetInstructionIndex < bodyStartInstructionIndex ||
      targetInstructionIndex > function.instructions.size()) {
    return false;
  }
  if (targetInstructionIndex == bodyStartInstructionIndex) {
    return true;
  }

  const IrModule emptyModule;
  const IrModule &effectiveModule = module != nullptr ? *module : emptyModule;
  const size_t count = targetInstructionIndex - bodyStartInstructionIndex;
  std::unordered_set<size_t> exitJumps(returnJumps.begin(), returnJumps.end());
  std::vector<int64_t> entryDepth(count + 1, -1);
  std::vector<size_t> worklist;
  entryDepth[0] = 0;
  worklist.push_back(bodyStartInstructionIndex);

  auto pushTarget = [&](size_t target, int64_t depth) {
    if (target < bodyStartInstructionIndex || target > targetInstructionIndex) {
      return;
    }
    const size_t rel = target - bodyStartInstructionIndex;
    if (entryDepth[rel] == -1) {
      entryDepth[rel] = depth;
      if (target < targetInstructionIndex) {
        worklist.push_back(target);
      }
    }
  };

  while (!worklist.empty()) {
    size_t pc = worklist.back();
    worklist.pop_back();
    int64_t depth = entryDepth[pc - bodyStartInstructionIndex];
    while (pc < targetInstructionIndex) {
      if (exitJumps.count(pc) != 0) {
        break;
      }
      const IrInstruction &inst = instructionAt(function, pc);
      IrStackEffect effect{0, 0, 0};
      bool hasEffect = false;
      if ((inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid ||
           inst.op == IrOpcode::TaskSpawn) &&
          placeholderCallPopsByInstruction != nullptr) {
        if (const auto it = placeholderCallPopsByInstruction->find(pc);
            it != placeholderCallPopsByInstruction->end()) {
          effect.pops = it->second;
          effect.pushes = inst.op == IrOpcode::CallVoid ? 0u : 1u;
          hasEffect = true;
        }
      }
      if (!hasEffect && !computeIrStackEffect(inst, effectiveModule, effect)) {
        break;
      }
      if (depth < static_cast<int64_t>(effect.pops) ||
          (effect.readsWithoutPop > 0 && depth < static_cast<int64_t>(effect.readsWithoutPop))) {
        break;
      }
      depth = depth - static_cast<int64_t>(effect.pops) + static_cast<int64_t>(effect.pushes);

      if (inst.op == IrOpcode::Jump) {
        pushTarget(static_cast<size_t>(inst.imm), depth);
        break;
      }
      if (inst.op == IrOpcode::JumpIfZero) {
        pushTarget(static_cast<size_t>(inst.imm), depth);
      } else {
        const IrOpCategory category = irOpcodeCategory(inst.op);
        if (category == IrOpCategory::Return || category == IrOpCategory::Trap) {
          break;
        }
      }

      ++pc;
      const size_t nextRel = pc - bodyStartInstructionIndex;
      if (entryDepth[nextRel] != -1) {
        break;
      }
      entryDepth[nextRel] = depth;
    }
  }

  if (entryDepth[count] < 0) {
    return false;
  }
  depthOut = static_cast<size_t>(entryDepth[count]);
  return true;
}

void emitInlineExitOperandStackPop(
    IrFunction &function,
    const IrModule *module,
    const std::unordered_map<size_t, uint32_t> *placeholderCallPopsByInstruction,
    const std::vector<size_t> &returnJumps,
    size_t bodyStartInstructionIndex) {
  size_t activeDepth = 0;
  if (!computeInlineBodyActiveOperandDepth(function,
                                           module,
                                           placeholderCallPopsByInstruction,
                                           returnJumps,
                                           bodyStartInstructionIndex,
                                           function.instructions.size(),
                                           activeDepth)) {
    return;
  }
  for (size_t i = 0; i < activeDepth; ++i) {
    function.instructions.push_back({IrOpcode::Pop, 0});
  }
}

bool runLowerInlineCallCleanupStep(const LowerInlineCallCleanupStepInput &input,
                                   std::string &errorOut) {
  if (input.function == nullptr) {
    errorOut = "native backend missing inline-call cleanup step dependency: function";
    return false;
  }
  if (input.returnJumps == nullptr) {
    errorOut = "native backend missing inline-call cleanup step dependency: returnJumps";
    return false;
  }
  if (!input.emitCurrentFileScopeCleanup) {
    errorOut = "native backend missing inline-call cleanup step dependency: emitCurrentFileScopeCleanup";
    return false;
  }
  if (!input.popFileScope) {
    errorOut = "native backend missing inline-call cleanup step dependency: popFileScope";
    return false;
  }

  const size_t cleanupIndex = input.function->instructions.size();
  input.emitCurrentFileScopeCleanup();
  input.popFileScope();
  IrLowererFunctionEmitter emitter(*input.function);
  for (size_t jumpIndex : *input.returnJumps) {
    emitter.patchJump(jumpIndex, static_cast<uint64_t>(cleanupIndex));
  }
  return true;
}

} // namespace primec::ir_lowerer
