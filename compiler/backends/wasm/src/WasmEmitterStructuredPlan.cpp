#include "WasmEmitterStructuredPlan.h"
#include "WasmEmitterStructuredOps.h"

#include <algorithm>

namespace primec {

bool planStructuredBlock(
    const SsaFunction &ssa,
    SsaBlockId blockId,
    SsaValueId yieldedParam,
    bool includeTerminator,
    size_t entryPrologueCount,
    const std::vector<uint32_t> &useCount,
    const std::vector<bool> &usedOutsideBlock,
    const std::function<SsaValueId(SsaValueId)> &resolve,
    const std::function<uint8_t(SsaValueId)> &valueType,
    const std::function<bool(const SsaInstruction &, std::vector<uint8_t> &, uint8_t &)>
        &getOpWantedTypes,
    StructuredBlockPlan &plan) {
  const SsaBlock &block = ssa.blocks[blockId];
  const size_t n = block.instructions.size();
  const size_t start = blockId == 0 ? entryPrologueCount : 0;

  // Identify pure constants and safe LoadLocals that can always be rematerialized when not on stack.
  std::vector<bool> forcedLocal(n, false);
  std::vector<bool> forcedRemat(n, false);
  for (size_t i = start; i < n; ++i) {
    const SsaInstruction &inst = block.instructions[i];
    if (inst.kind != SsaInstructionKind::Op || inst.result == SsaNoValue) {
      continue;
    }
    if (isStructuredPureConstant(inst.op)) {
      forcedRemat[i] = true;
    } else if (usedOutsideBlock[inst.result]) {
      forcedLocal[i] = true;
    }
  }

  constexpr size_t MaxPlanIterations = 16;
  for (size_t iter = 0; iter < MaxPlanIterations; ++iter) {
    plan.placement.assign(n, StructuredPlacement::Skip);
    plan.convertAtDef.assign(n, WasmTypeUnknown);
    plan.firstOperandMatch.assign(n, 0);
    plan.skipEmit.assign(n, false);
    plan.termValueOnStack = false;
    plan.yieldedParamConsumed = false;

    std::vector<SsaValueId> stack;
    std::vector<size_t> stackDefIdx;
    if (yieldedParam != SsaNoValue) {
      stack.push_back(resolve(yieldedParam));
      stackDefIdx.push_back(SIZE_MAX);
    }

    bool changed = false;
    for (size_t i = start; i < n; ++i) {
      const SsaInstruction &inst = block.instructions[i];
      if (inst.kind == SsaInstructionKind::Cast) {
        plan.skipEmit[i] = true;
        continue;
      }
      if (inst.result != SsaNoValue && useCount[resolve(inst.result)] == 0 &&
          isStructuredPureOp(inst.op)) {
        plan.skipEmit[i] = true;
        continue;
      }

      std::vector<uint8_t> wanted;
      uint8_t resultType = WasmTypeUnknown;
      if (!getOpWantedTypes(inst, wanted, resultType)) {
        return false;
      }

      const size_t opCount = inst.operands.size();
      // Match the longest prefix of `operands` against the top of `stack` in exact order.
      size_t matched = 0;
      for (size_t m = std::min(opCount, stack.size()); m > 0; --m) {
        bool ok = true;
        for (size_t j = 0; j < m; ++j) {
          if (stack[stack.size() - m + j] != resolve(inst.operands[j])) {
            ok = false;
            break;
          }
        }
        if (ok) {
          matched = m;
          break;
        }
      }

      // Check conversions needed for matched operands that will sit BELOW later pushed operands.
      for (size_t j = 0; j < matched; ++j) {
        const SsaValueId v = stack[stack.size() - matched + j];
        const size_t defIdx = stackDefIdx[stack.size() - matched + j];
        const uint8_t want = j < wanted.size() ? wanted[j] : WasmTypeUnknown;
        const uint8_t actual = valueType(v);
        const bool needsConv =
            want != WasmTypeUnknown && actual != WasmTypeUnknown && actual != want;
        if (needsConv && (j + 1 < opCount || matched < opCount)) {
          // Cannot convert deep operand after later operands are pushed: either convert at def (if single-use
          // inline) or spill it to a local so `emitOperand` converts it on top.
          if (defIdx != SIZE_MAX && !forcedLocal[defIdx] && useCount[v] == 1 &&
              isStructuredConvertibleType(actual, want)) {
            if (plan.convertAtDef[defIdx] == WasmTypeUnknown) {
              plan.convertAtDef[defIdx] = want;
            } else if (plan.convertAtDef[defIdx] != want) {
              forcedLocal[defIdx] = true;
              changed = true;
            }
          } else if (defIdx != SIZE_MAX) {
            forcedLocal[defIdx] = true;
            changed = true;
          } else {
            // Yielded param needs conversion below another operand: can only happen if matched < opCount.
            // If it's not convertible at top, we must spill? Yielded param has no local, so only handle
            // when matched == opCount and needsConv is on top operand.
            if (matched < opCount) {
              matched = j;
              break;
            }
          }
        }
      }

      // Pop matched values from simulated stack.
      for (size_t j = 0; j < matched; ++j) {
        if (stack.back() == resolve(yieldedParam) && yieldedParam != SsaNoValue) {
          plan.yieldedParamConsumed = true;
        }
        stack.pop_back();
        stackDefIdx.pop_back();
      }
      plan.firstOperandMatch[i] = matched;

      // If any unmatched operand is buried deeper in `stack`, force that def to Local so it's read safely.
      for (size_t j = matched; j < opCount; ++j) {
        const SsaValueId op = resolve(inst.operands[j]);
        for (size_t s = 0; s < stack.size(); ++s) {
          if (stack[s] == op && stackDefIdx[s] != SIZE_MAX && !forcedLocal[stackDefIdx[s]]) {
            forcedLocal[stackDefIdx[s]] = true;
            changed = true;
          }
        }
      }

      if (inst.result != SsaNoValue) {
        const SsaValueId r = resolve(inst.result);
        if (useCount[r] == 0) {
          plan.placement[i] = StructuredPlacement::Drop;
        } else if (forcedRemat[i]) {
          plan.placement[i] = StructuredPlacement::Remat;
          plan.skipEmit[i] = true;
        } else if (forcedLocal[i]) {
          plan.placement[i] = StructuredPlacement::Local;
        } else {
          plan.placement[i] =
              useCount[r] == 1 ? StructuredPlacement::Stack : StructuredPlacement::Tee;
          stack.push_back(r);
          stackDefIdx.push_back(i);
        }
      } else {
        plan.placement[i] = StructuredPlacement::Skip;
      }
    }

    // Check terminator value (`CondBr` or `Ret`).
    const SsaTerminator &term = block.terminator;
    if (includeTerminator &&
        (term.kind == SsaTerminatorKind::CondBr || term.kind == SsaTerminatorKind::Ret) &&
        term.value != SsaNoValue) {
      const SsaValueId tv = resolve(term.value);
      if (!stack.empty() && stack.back() == tv) {
        plan.termValueOnStack = true;
        if (tv == resolve(yieldedParam) && yieldedParam != SsaNoValue) {
          plan.yieldedParamConsumed = true;
        }
        stack.pop_back();
        stackDefIdx.pop_back();
      }
    }

    // Anything still left on the stack at block end must be spilled (or rematerialized if pure constant/LoadLocal).
    for (size_t s = 0; s < stack.size(); ++s) {
      const size_t defIdx = stackDefIdx[s];
      if (defIdx == SIZE_MAX) {
        continue;
      }
      const SsaInstruction &def = block.instructions[defIdx];
      if (isStructuredPureConstant(def.op) && !forcedRemat[defIdx]) {
        forcedRemat[defIdx] = true;
        changed = true;
      } else if (!forcedLocal[defIdx] && !forcedRemat[defIdx]) {
        forcedLocal[defIdx] = true;
        changed = true;
      }
    }

    if (!changed) {
      // Also ensure that if a yielded param was NOT consumed, we don't mistakenly try to use yielding if.
      return true;
    }
  }
  // Fallback: spill all non-skip defs to Local.
  plan.placement.assign(n, StructuredPlacement::Skip);
  plan.convertAtDef.assign(n, WasmTypeUnknown);
  plan.firstOperandMatch.assign(n, 0);
  plan.skipEmit.assign(n, false);
  plan.termValueOnStack = false;
  for (size_t i = start; i < n; ++i) {
    const SsaInstruction &inst = block.instructions[i];
    if (inst.kind == SsaInstructionKind::Cast) {
      plan.skipEmit[i] = true;
    } else if (inst.result != SsaNoValue) {
      plan.placement[i] =
          useCount[resolve(inst.result)] == 0
              ? (isStructuredPureOp(inst.op) ? StructuredPlacement::Skip
                                             : StructuredPlacement::Drop)
              : StructuredPlacement::Local;
      if (plan.placement[i] == StructuredPlacement::Skip) {
        plan.skipEmit[i] = true;
      }
    }
  }
  return true;
}

} // namespace primec
