#include "SsaPasses.h"

#include "SsaEditor.h"
#include "primec/ir/IrOperandTable.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "primec/support/GpuMathOps.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <vector>

namespace primec::ir_opt {
namespace {

constexpr size_t SingleCallSiteMaxCalleeInsts = 80;
constexpr size_t MultiCallSiteMaxCalleeInsts = 30;
constexpr size_t MaxCallerInstsAfterInline = 600;
constexpr size_t MaxInlinesPerCaller = 16;

constexpr size_t ComputeSingleCallSiteMaxCalleeInsts = 400;
constexpr size_t ComputeMultiCallSiteMaxCalleeInsts = 250;
constexpr size_t ComputeMaxCallerInstsAfterInline = 8000;
constexpr size_t ComputeMaxInlinesPerCaller = 256;

size_t countFunctionInstructions(const SsaFunction &function) {
  size_t total = 0;
  for (const SsaBlock &block : function.blocks) {
    total += block.instructions.size();
  }
  return total;
}

uint64_t computeLocalCount(const SsaFunction &function) {
  uint64_t count = function.parameterTypes.size();
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op && irOperandClass(inst.op) == IrOperandClass::Local) {
        if (inst.imm == std::numeric_limits<uint64_t>::max()) {
          return inst.imm;
        }
        count = std::max(count, inst.imm + 1);
      }
    }
  }
  for (const IrLocalDebugSlot &slot : function.localDebugSlots) {
    count = std::max<uint64_t>(count, uint64_t{slot.slotIndex} + 1);
  }
  return count;
}

bool isEntryOnlyOpcode(IrOpcode op) {
  return op == IrOpcode::PushArgc || op == IrOpcode::PrintArgv || op == IrOpcode::PrintArgvUnsafe;
}

bool hasCalleePredecessorOfEntry(const SsaFunction &callee) {
  for (const SsaBlock &block : callee.blocks) {
    for (const SsaBlockId successor : ssaSuccessors(block)) {
      if (successor == 0) {
        return true;
      }
    }
  }
  return false;
}

bool calleeDirectlyCalls(const SsaFunction &callee, size_t targetIndex) {
  for (const SsaBlock &block : callee.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op &&
          (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid ||
           inst.op == IrOpcode::TaskSpawn) &&
          inst.imm == targetIndex) {
        return true;
      }
    }
  }
  return false;
}

bool isCalleeEligibleShape(const SsaFunction &callee, size_t calleeIndex, int32_t entryIndex) {
  if (callee.isImport || callee.blocks.empty()) {
    return false;
  }
  if (callee.name == "/std/gfx/Texture/sample") {
    return false;
  }
  if (isSynthesizedGpuHelperName(callee.name)) {
    return false;
  }
  if (entryIndex >= 0 && calleeIndex == static_cast<size_t>(entryIndex)) {
    return false;
  }
  if (calleeDirectlyCalls(callee, calleeIndex)) {
    return false;
  }
  if (callee.blocks[0].params.size() != callee.parameterTypes.size()) {
    return false;
  }
  if (hasCalleePredecessorOfEntry(callee)) {
    return false;
  }
  for (const SsaBlock &block : callee.blocks) {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Op && isEntryOnlyOpcode(inst.op)) {
        return false;
      }
    }
    switch (block.terminator.kind) {
    case SsaTerminatorKind::Br:
    case SsaTerminatorKind::CondBr:
    case SsaTerminatorKind::Trap:
      break;
    case SsaTerminatorKind::Ret:
      if (callee.returnType == SsaType::Void || block.terminator.value == SsaNoValue ||
          block.terminator.value >= callee.values.size() ||
          callee.values[block.terminator.value].type != callee.returnType) {
        return false;
      }
      break;
    case SsaTerminatorKind::RetVoid:
      if (callee.returnType != SsaType::Void) {
        return false;
      }
      break;
    case SsaTerminatorKind::None:
    case SsaTerminatorKind::End:
      return false;
    }
  }
  return true;
}

bool isCallEligible(const SsaFunction &caller,
                    size_t callerIndex,
                    const SsaFunction &callee,
                    size_t calleeIndex,
                    const SsaInstruction &call,
                    size_t callerInstCount,
                    size_t calleeInstCount,
                    uint64_t nextLocal,
                    uint64_t calleeLocalCount) {
  if (calleeIndex == callerIndex) {
    return false;
  }
  if ((callee.metadata.effectMask & ~caller.metadata.effectMask) != 0u) {
    return false;
  }
  if ((callee.metadata.capabilityMask & ~caller.metadata.capabilityMask) != 0u) {
    return false;
  }
  if (callerInstCount + calleeInstCount > (caller.computeInfo.isCompute
                                               ? ComputeMaxCallerInstsAfterInline
                                               : MaxCallerInstsAfterInline)) {
    return false;
  }
  if (calleeLocalCount > std::numeric_limits<uint32_t>::max() ||
      nextLocal > std::numeric_limits<uint32_t>::max() - calleeLocalCount) {
    return false;
  }
  if (call.operands.size() != callee.parameterTypes.size()) {
    return false;
  }
  if (call.op == IrOpcode::Call) {
    if (call.result == SsaNoValue || call.result >= caller.values.size() ||
        callee.returnType == SsaType::Void ||
        caller.values[call.result].type != callee.returnType) {
      return false;
    }
  } else if (call.op == IrOpcode::CallVoid) {
    if (call.result != SsaNoValue || callee.returnType != SsaType::Void) {
      return false;
    }
  } else {
    return false;
  }
  for (size_t i = 0; i < call.operands.size(); ++i) {
    const SsaValueId operand = call.operands[i];
    if (operand == SsaNoValue || operand >= caller.values.size() ||
        caller.values[operand].type != callee.parameterTypes[i]) {
      return false;
    }
  }
  return true;
}

void replaceValueUses(SsaFunction &function, SsaValueId from, SsaValueId to) {
  for (SsaBlock &block : function.blocks) {
    for (SsaInstruction &inst : block.instructions) {
      for (SsaValueId &operand : inst.operands) {
        if (operand == from) {
          operand = to;
        }
      }
    }
    SsaTerminator &term = block.terminator;
    if (term.value == from) {
      term.value = to;
    }
    for (SsaBranchTarget *edge : {&term.onTrue, &term.onFalse}) {
      for (SsaValueId &arg : edge->args) {
        if (arg == from) {
          arg = to;
        }
      }
    }
  }
}

void remapTarget(const SsaBranchTarget &src,
                 SsaBranchTarget &dst,
                 SsaBlockId calleeBlockBase,
                 const std::vector<SsaValueId> &valMap) {
  dst.block = calleeBlockBase + src.block;
  dst.args.clear();
  dst.args.reserve(src.args.size());
  for (const SsaValueId arg : src.args) {
    dst.args.push_back(valMap[arg]);
  }
}

void spliceCallSite(SsaFunction &caller,
                    const SsaFunction &callee,
                    SsaBlockId callBlockId,
                    size_t callIdx,
                    uint64_t localBase) {
  SsaInstruction call = std::move(caller.blocks[callBlockId].instructions[callIdx]);
  const SsaValueId callResult = call.result;
  const uint32_t callDebugId = call.debugId;
  const bool hasReturnValue = callResult != SsaNoValue;
  const SsaType returnType = hasReturnValue ? caller.values[callResult].type : SsaType::Void;

  // 1. Split caller block into [0..callIdx) and continuation block contBlock.
  const SsaBlockId contBlockId = static_cast<SsaBlockId>(caller.blocks.size());
  SsaBlock contBlock;
  contBlock.instructions.assign(
      std::make_move_iterator(caller.blocks[callBlockId].instructions.begin() +
                              static_cast<std::ptrdiff_t>(callIdx + 1)),
      std::make_move_iterator(caller.blocks[callBlockId].instructions.end()));
  contBlock.terminator = std::move(caller.blocks[callBlockId].terminator);
  caller.blocks[callBlockId].instructions.resize(callIdx);

  SsaValueId retParam = SsaNoValue;
  if (hasReturnValue) {
    retParam = caller.addValue(returnType, true, contBlockId, 0);
    contBlock.params.push_back(retParam);
  }
  for (size_t i = 0; i < contBlock.instructions.size(); ++i) {
    const SsaValueId res = contBlock.instructions[i].result;
    if (res != SsaNoValue) {
      caller.values[res].block = contBlockId;
      caller.values[res].index = static_cast<uint32_t>(i);
    }
  }
  caller.blocks.push_back(std::move(contBlock));

  // 2. Clone callee blocks and instructions with remapped locals and values.
  const SsaBlockId calleeBlockBase = static_cast<SsaBlockId>(caller.blocks.size());
  std::vector<SsaValueId> valMap(callee.values.size(), SsaNoValue);
  for (size_t p = 0; p < callee.blocks[0].params.size(); ++p) {
    valMap[callee.blocks[0].params[p]] = call.operands[p];
  }

  caller.blocks.reserve(caller.blocks.size() + callee.blocks.size());
  for (size_t cb = 0; cb < callee.blocks.size(); ++cb) {
    const SsaBlock &srcBlock = callee.blocks[cb];
    const SsaBlockId dstBlockId = calleeBlockBase + static_cast<SsaBlockId>(cb);
    SsaBlock dstBlock;

    if (cb != 0) {
      dstBlock.params.reserve(srcBlock.params.size());
      for (size_t pi = 0; pi < srcBlock.params.size(); ++pi) {
        const SsaValueId oldParam = srcBlock.params[pi];
        const SsaValueId newParam = caller.addValue(
            callee.values[oldParam].type, true, dstBlockId, static_cast<uint32_t>(pi));
        valMap[oldParam] = newParam;
        dstBlock.params.push_back(newParam);
      }
    }

    dstBlock.instructions.reserve(srcBlock.instructions.size());
    for (size_t ii = 0; ii < srcBlock.instructions.size(); ++ii) {
      SsaInstruction cloned = srcBlock.instructions[ii];
      if (cloned.kind == SsaInstructionKind::Op &&
          irOperandClass(cloned.op) == IrOperandClass::Local) {
        cloned.imm += localBase;
      }
      if (cloned.result != SsaNoValue) {
        const SsaValueId newResult = caller.addValue(
            callee.values[cloned.result].type, false, dstBlockId, static_cast<uint32_t>(ii));
        valMap[cloned.result] = newResult;
        cloned.result = newResult;
      }
      dstBlock.instructions.push_back(std::move(cloned));
    }
    caller.blocks.push_back(std::move(dstBlock));
  }

  // 3. Remap all instruction operands and terminators once every callee value is in valMap
  // (callee block ids are not guaranteed to be in dominator order).
  for (size_t cb = 0; cb < callee.blocks.size(); ++cb) {
    SsaBlock &dstBlock = caller.blocks[calleeBlockBase + cb];
    for (SsaInstruction &inst : dstBlock.instructions) {
      for (SsaValueId &operand : inst.operands) {
        operand = valMap[operand];
      }
    }
    const SsaTerminator &src = callee.blocks[cb].terminator;
    SsaTerminator &dst = dstBlock.terminator;
    dst = {};
    dst.debugId = src.debugId != 0 ? src.debugId : callDebugId;
    switch (src.kind) {
    case SsaTerminatorKind::Br:
      dst.kind = SsaTerminatorKind::Br;
      remapTarget(src.onTrue, dst.onTrue, calleeBlockBase, valMap);
      break;
    case SsaTerminatorKind::CondBr:
      dst.kind = SsaTerminatorKind::CondBr;
      dst.value = valMap[src.value];
      remapTarget(src.onTrue, dst.onTrue, calleeBlockBase, valMap);
      remapTarget(src.onFalse, dst.onFalse, calleeBlockBase, valMap);
      break;
    case SsaTerminatorKind::Ret:
      dst.kind = SsaTerminatorKind::Br;
      dst.onTrue.block = contBlockId;
      if (hasReturnValue) {
        dst.onTrue.args.push_back(valMap[src.value]);
      }
      break;
    case SsaTerminatorKind::RetVoid:
      dst.kind = SsaTerminatorKind::Br;
      dst.onTrue.block = contBlockId;
      break;
    case SsaTerminatorKind::Trap:
      dst.kind = SsaTerminatorKind::Trap;
      dst.imm = src.imm;
      break;
    case SsaTerminatorKind::None:
    case SsaTerminatorKind::End:
      break;
    }
  }

  // 4. Terminate the call block with a branch to the cloned callee entry.
  SsaTerminator &callTerm = caller.blocks[callBlockId].terminator;
  callTerm = {};
  callTerm.kind = SsaTerminatorKind::Br;
  callTerm.onTrue.block = calleeBlockBase;
  callTerm.debugId = callDebugId;

  // 5. Replace all reads of the old call result with the continuation block parameter.
  if (retParam != SsaNoValue) {
    replaceValueUses(caller, callResult, retParam);
  }
}

} // namespace

bool runInlineSsaModule(SsaModule &module,
                        const IrPassContext &,
                        bool &changed,
                        std::vector<size_t> &changedFunctions,
                        std::string &error) {
  changed = false;
  changedFunctions.clear();
  const size_t functionCount = module.functions.size();
  if (functionCount == 0) {
    return true;
  }

  std::vector<size_t> instCounts(functionCount, 0);
  std::vector<uint64_t> localCounts(functionCount, 0);
  std::vector<size_t> callSiteCounts(functionCount, 0);
  for (size_t i = 0; i < functionCount; ++i) {
    const SsaFunction &fn = module.functions[i];
    if (fn.isImport || fn.blocks.empty()) {
      continue;
    }
    instCounts[i] = countFunctionInstructions(fn);
    localCounts[i] = computeLocalCount(fn);
    for (const SsaBlock &block : fn.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        if (inst.kind == SsaInstructionKind::Op &&
            (inst.op == IrOpcode::Call || inst.op == IrOpcode::CallVoid) &&
            inst.imm < functionCount) {
          ++callSiteCounts[static_cast<size_t>(inst.imm)];
        }
      }
    }
  }

  std::vector<bool> eligible(functionCount, false);
  for (size_t i = 0; i < functionCount; ++i) {
    eligible[i] = isCalleeEligibleShape(module.functions[i], i, module.entryIndex);
  }

  for (size_t callerIndex = 0; callerIndex < functionCount; ++callerIndex) {
    if (module.functions[callerIndex].isImport || module.functions[callerIndex].blocks.empty()) {
      continue;
    }
    const bool isComputeCaller = module.functions[callerIndex].computeInfo.isCompute;
    const size_t maxInlines = isComputeCaller ? ComputeMaxInlinesPerCaller : MaxInlinesPerCaller;
    const size_t singleSiteMax =
        isComputeCaller ? ComputeSingleCallSiteMaxCalleeInsts : SingleCallSiteMaxCalleeInsts;
    const size_t multiSiteMax =
        isComputeCaller ? ComputeMultiCallSiteMaxCalleeInsts : MultiCallSiteMaxCalleeInsts;
    size_t inlinesDone = 0;
    bool callerChanged = false;
    uint64_t nextLocal = localCounts[callerIndex];
    size_t callerInstCount = instCounts[callerIndex];

    // Snapshot candidate scan from block 0 upward; spliceCallSite appends new blocks
    // at the end so visiting blocks by index sees newly inlined blocks as well,
    // capped by maxInlines and caller instruction limit.
    for (SsaBlockId blockId = 0;
         blockId < module.functions[callerIndex].blocks.size() && inlinesDone < maxInlines;
         ++blockId) {
      SsaFunction &caller = module.functions[callerIndex];
      for (size_t idx = 0; idx < caller.blocks[blockId].instructions.size(); ++idx) {
        const SsaInstruction &inst = caller.blocks[blockId].instructions[idx];
        if (inst.kind != SsaInstructionKind::Op ||
            (inst.op != IrOpcode::Call && inst.op != IrOpcode::CallVoid) ||
            inst.imm >= functionCount) {
          continue;
        }
        const size_t calleeIndex = static_cast<size_t>(inst.imm);
        if (!eligible[calleeIndex]) {
          continue;
        }
        const size_t maxCalleeInsts =
            callSiteCounts[calleeIndex] <= 1 ? singleSiteMax : multiSiteMax;
        if (instCounts[calleeIndex] > maxCalleeInsts) {
          continue;
        }
        const SsaFunction &callee = module.functions[calleeIndex];
        if (callee.computeInfo.isCompute || callee.computeDispatchInfo.isDispatchWrapper ||
            isSynthesizedGpuHelperName(callee.name)) {
          continue;
        }
        if (calleeDirectlyCalls(callee, callerIndex)) {
          continue;
        }
        if (!isCallEligible(caller,
                            callerIndex,
                            callee,
                            calleeIndex,
                            inst,
                            callerInstCount,
                            instCounts[calleeIndex],
                            nextLocal,
                            localCounts[calleeIndex])) {
          continue;
        }

        // Snapshot callee before splicing (callerIndex != calleeIndex, so reference is stable).
        spliceCallSite(caller, callee, blockId, idx, nextLocal);
        nextLocal += localCounts[calleeIndex];
        callerInstCount += instCounts[calleeIndex];
        ++inlinesDone;
        callerChanged = true;
        break; // Call block was split; continue with the next block.
      }
    }

    if (!callerChanged) {
      continue;
    }

    SsaEditor editor(module.functions[callerIndex]);
    editor.markChanged();
    if (!editor.apply(error)) {
      return false;
    }
    instCounts[callerIndex] = countFunctionInstructions(module.functions[callerIndex]);
    localCounts[callerIndex] = computeLocalCount(module.functions[callerIndex]);
    changed = true;
    changedFunctions.push_back(callerIndex);
  }

  return true;
}

} // namespace primec::ir_opt
