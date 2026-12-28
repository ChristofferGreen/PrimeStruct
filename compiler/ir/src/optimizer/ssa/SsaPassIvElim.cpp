#include "SsaPasses.h"

#include "primec/ir/ssa/SsaDominators.h"
#include "SsaEditor.h"
#include "SsaLocals.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>

namespace primec::ir_opt {
namespace {

std::optional<int64_t> getIntConst(const SsaFunction &function, SsaValueId value) {
  for (int depth = 0; depth < 8 && value != SsaNoValue && value < function.values.size(); ++depth) {
    const SsaValue &info = function.values[value];
    if (info.isBlockParam || info.block >= function.blocks.size() ||
        info.index >= function.blocks[info.block].instructions.size()) {
      return std::nullopt;
    }
    const SsaInstruction &inst = function.blocks[info.block].instructions[info.index];
    if (inst.kind == SsaInstructionKind::Cast && inst.operands.size() == 1) {
      value = inst.operands[0];
      continue;
    }
    if (inst.kind == SsaInstructionKind::Op && !inst.isStringLiteral) {
      if (inst.op == IrOpcode::PushI32) {
        return static_cast<int64_t>(static_cast<int32_t>(inst.imm));
      }
      if (inst.op == IrOpcode::PushI64) {
        return static_cast<int64_t>(inst.imm);
      }
    }
    return std::nullopt;
  }
  return std::nullopt;
}

std::optional<uint32_t> getLoadLocalSlot(const SsaFunction &function, SsaValueId value) {
  for (int depth = 0; depth < 8 && value != SsaNoValue && value < function.values.size(); ++depth) {
    const SsaValue &info = function.values[value];
    if (info.isBlockParam || info.block >= function.blocks.size() ||
        info.index >= function.blocks[info.block].instructions.size()) {
      return std::nullopt;
    }
    const SsaInstruction &inst = function.blocks[info.block].instructions[info.index];
    if (inst.kind == SsaInstructionKind::Cast && inst.operands.size() == 1) {
      value = inst.operands[0];
      continue;
    }
    if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::LoadLocal &&
        inst.imm <= std::numeric_limits<uint32_t>::max()) {
      return static_cast<uint32_t>(inst.imm);
    }
    return std::nullopt;
  }
  return std::nullopt;
}

SsaValueId stripSextI32(const SsaFunction &function, SsaValueId value) {
  for (int depth = 0; depth < 4 && value != SsaNoValue && value < function.values.size(); ++depth) {
    const SsaValue &info = function.values[value];
    if (info.isBlockParam || info.block >= function.blocks.size() ||
        info.index >= function.blocks[info.block].instructions.size()) {
      break;
    }
    const SsaInstruction &inst = function.blocks[info.block].instructions[info.index];
    if ((inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::SextI32 &&
         inst.operands.size() == 1) ||
        (inst.kind == SsaInstructionKind::Cast && inst.operands.size() == 1)) {
      value = inst.operands[0];
      continue;
    }
    break;
  }
  return value;
}

SsaValueId appendOp(SsaFunction &function,
                    SsaBlockId blockId,
                    IrOpcode op,
                    uint64_t imm,
                    std::vector<SsaValueId> operands,
                    SsaType resultType) {
  SsaBlock &block = function.blocks[blockId];
  SsaValueId result = SsaNoValue;
  if (resultType != SsaType::Void) {
    result = function.addValue(
        resultType, false, blockId, static_cast<uint32_t>(block.instructions.size()));
  }
  SsaInstruction inst;
  inst.kind = SsaInstructionKind::Op;
  inst.op = op;
  inst.imm = imm;
  inst.operands = std::move(operands);
  inst.result = result;
  block.instructions.push_back(std::move(inst));
  return result;
}

SsaValueId appendCast(SsaFunction &function, SsaBlockId blockId, SsaValueId operand, SsaType to) {
  SsaBlock &block = function.blocks[blockId];
  const SsaValueId result =
      function.addValue(to, false, blockId, static_cast<uint32_t>(block.instructions.size()));
  SsaInstruction inst;
  inst.kind = SsaInstructionKind::Cast;
  inst.operands = {operand};
  inst.result = result;
  block.instructions.push_back(std::move(inst));
  return result;
}

// Rewrites lockstep countdown loops (`rem = N; rem -= 1; while rem > 0` paired with
// `idx = 0; idx += 1`) to test `idx >= N` directly so `rem` dies and SsaRangeAnalysis
// bounds `idx` to `[0, N)`.
bool eliminateLockstepIvs(SsaFunction &function, const IrLocalEscapeInfo &escape, bool &changed) {
  if (function.blocks.size() < 2 || escape.localCount < 2) {
    return true;
  }

  const SsaDominators dom = computeSsaDominators(function);
  if (dom.reversePostOrder.empty()) {
    return true;
  }

  std::vector<std::vector<SsaBlockId>> preds(function.blocks.size());
  for (size_t b = 0; b < function.blocks.size(); ++b) {
    for (const SsaBlockId succ : ssaSuccessors(function.blocks[b])) {
      if (succ < preds.size()) {
        preds[succ].push_back(static_cast<SsaBlockId>(b));
      }
    }
  }

  for (size_t latchId = 0; latchId < function.blocks.size(); ++latchId) {
    const SsaBlock &latch = function.blocks[latchId];
    const SsaTerminator &term = latch.terminator;
    if (term.kind != SsaTerminatorKind::CondBr || !term.onTrue.args.empty() ||
        !term.onFalse.args.empty()) {
      continue;
    }

    // Identify the back-edge target (loop header) and exit block.
    const bool trueIsBackEdge = dom.dominates(term.onTrue.block, static_cast<SsaBlockId>(latchId));
    const bool falseIsBackEdge =
        dom.dominates(term.onFalse.block, static_cast<SsaBlockId>(latchId));
    if (trueIsBackEdge == falseIsBackEdge) {
      continue;
    }
    const SsaBlockId header = trueIsBackEdge ? term.onTrue.block : term.onFalse.block;
    const SsaBlockId exitBlock = trueIsBackEdge ? term.onFalse.block : term.onTrue.block;
    const bool exitWhenTrue = !trueIsBackEdge;
    if (header == exitBlock) {
      continue;
    }

    // Require a single outside preheader entering `header`.
    if (preds[header].size() != 2) {
      continue;
    }
    SsaBlockId preheader = SsaNoBlock;
    bool hasLatchPred = false;
    for (const SsaBlockId p : preds[header]) {
      if (p == latchId) {
        hasLatchPred = true;
      } else {
        preheader = p;
      }
    }
    if (!hasLatchPred || preheader == SsaNoBlock) {
      continue;
    }

    // Require the exit condition to compare a countdown local against <= 0 (or < 1 / == 0).
    if (term.value == SsaNoValue || term.value >= function.values.size()) {
      continue;
    }
    const SsaValue &condVal = function.values[term.value];
    if (condVal.isBlockParam || condVal.block != latchId ||
        condVal.index >= latch.instructions.size()) {
      continue;
    }
    const SsaInstruction &condInst = latch.instructions[condVal.index];
    if (condInst.kind != SsaInstructionKind::Op || condInst.operands.size() != 2) {
      continue;
    }
    const std::optional<int64_t> rhsConst = getIntConst(function, condInst.operands[1]);
    if (!rhsConst.has_value()) {
      continue;
    }
    const bool isRemExitCmp =
        (exitWhenTrue && ((condInst.op == IrOpcode::CmpLeI32 && *rhsConst == 0) ||
                          (condInst.op == IrOpcode::CmpLtI32 && *rhsConst == 1) ||
                          (condInst.op == IrOpcode::CmpEqI32 && *rhsConst == 0))) ||
        (!exitWhenTrue && ((condInst.op == IrOpcode::CmpGtI32 && *rhsConst == 0) ||
                           (condInst.op == IrOpcode::CmpGeI32 && *rhsConst == 1) ||
                           (condInst.op == IrOpcode::CmpNeI32 && *rhsConst == 0)));
    if (!isRemExitCmp) {
      continue;
    }
    const std::optional<uint32_t> remSlotOpt = getLoadLocalSlot(function, condInst.operands[0]);
    if (!remSlotOpt.has_value() || escape.isPinned(*remSlotOpt)) {
      continue;
    }
    const uint32_t remSlot = *remSlotOpt;

    // Collect the natural loop blocks (only accept simple loops whose only latch write to
    // remSlot/idxSlot happens once in `latch`).
    std::vector<uint8_t> inLoop(function.blocks.size(), 0);
    std::vector<SsaBlockId> loopBlocks;
    std::vector<SsaBlockId> work = {static_cast<SsaBlockId>(latchId)};
    inLoop[header] = 1;
    loopBlocks.push_back(header);
    while (!work.empty()) {
      const SsaBlockId b = work.back();
      work.pop_back();
      if (inLoop[b]) {
        continue;
      }
      inLoop[b] = 1;
      loopBlocks.push_back(b);
      for (const SsaBlockId p : preds[b]) {
        if (!inLoop[p]) {
          work.push_back(p);
        }
      }
    }

    // Require `latch` to execute on every iteration (dominates back-edge already holds) and
    // require `remSlot` to be decremented exactly once in the loop by -1, with no other writes
    // and no reads outside the decrement + exit test anywhere in the function.
    int64_t remInit = 0;
    bool foundRemInit = false;
    bool remInitValid = true;
    for (const SsaInstruction &inst : function.blocks[preheader].instructions) {
      if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
          inst.imm == remSlot && inst.operands.size() == 1) {
        const auto c = getIntConst(function, inst.operands[0]);
        if (!c.has_value() || *c <= 0 || *c > std::numeric_limits<int32_t>::max()) {
          remInitValid = false;
        } else {
          remInit = *c;
          foundRemInit = true;
        }
      }
    }
    if (!foundRemInit || !remInitValid) {
      continue;
    }

    uint32_t remWriteCount = 0;
    SsaValueId remDecrementLoad = SsaNoValue;
    bool remStepOk = false;
    for (const SsaBlockId b : loopBlocks) {
      for (const SsaInstruction &inst : function.blocks[b].instructions) {
        if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
            inst.imm == remSlot && inst.operands.size() == 1) {
          ++remWriteCount;
          if (b != latchId) {
            continue;
          }
          const SsaValueId rhs = stripSextI32(function, inst.operands[0]);
          if (rhs < function.values.size() && !function.values[rhs].isBlockParam &&
              function.values[rhs].block == latchId) {
            const SsaInstruction &sub = latch.instructions[function.values[rhs].index];
            if (sub.kind == SsaInstructionKind::Op && sub.op == IrOpcode::SubI32 &&
                sub.operands.size() == 2) {
              const auto step = getIntConst(function, sub.operands[1]);
              const auto loadSlot = getLoadLocalSlot(function, sub.operands[0]);
              if (step.has_value() && *step == 1 && loadSlot.has_value() && *loadSlot == remSlot) {
                remStepOk = true;
                remDecrementLoad = sub.operands[0];
              }
            }
          }
        }
      }
    }
    if (remWriteCount != 1 || !remStepOk) {
      continue;
    }

    // Ensure `remSlot` is never read anywhere except its own decrement and the latch exit test.
    bool remReadElsewhere = false;
    for (size_t b = 0; b < function.blocks.size() && !remReadElsewhere; ++b) {
      for (const SsaInstruction &inst : function.blocks[b].instructions) {
        if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::LoadLocal &&
            inst.imm == remSlot) {
          if (inst.result != remDecrementLoad && inst.result != condInst.operands[0]) {
            remReadElsewhere = true;
            break;
          }
        }
      }
    }
    if (remReadElsewhere) {
      continue;
    }

    // Search for a lockstep `idxSlot` initialized to constant `idxInit` in preheader and
    // incremented exactly once in `latch` by +1 with no overflow.
    std::optional<uint32_t> chosenIdxSlot;
    std::optional<int64_t> chosenFinalIdx;
    SsaValueId chosenNewIdxVal = SsaNoValue;
    for (uint32_t candidate = 0; candidate < escape.localCount; ++candidate) {
      if (candidate == remSlot || escape.isPinned(candidate)) {
        continue;
      }
      bool foundInit = false;
      bool initOk = true;
      int64_t idxInit = 0;
      for (const SsaInstruction &inst : function.blocks[preheader].instructions) {
        if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
            inst.imm == candidate && inst.operands.size() == 1) {
          const auto c = getIntConst(function, inst.operands[0]);
          if (!c.has_value() || *c < std::numeric_limits<int32_t>::min() ||
              *c > std::numeric_limits<int32_t>::max()) {
            initOk = false;
          } else {
            idxInit = *c;
            foundInit = true;
          }
        }
      }
      if (!foundInit || !initOk) {
        continue;
      }
      const int64_t finalIdx = idxInit + remInit;
      if (finalIdx < std::numeric_limits<int32_t>::min() ||
          finalIdx > std::numeric_limits<int32_t>::max()) {
        continue;
      }

      uint32_t writeCount = 0;
      bool stepOk = false;
      SsaValueId newIdxVal = SsaNoValue;
      for (const SsaBlockId b : loopBlocks) {
        for (const SsaInstruction &inst : function.blocks[b].instructions) {
          if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
              inst.imm == candidate && inst.operands.size() == 1) {
            ++writeCount;
            if (b != latchId) {
              continue;
            }
            const SsaValueId rhsRaw = inst.operands[0];
            const SsaValueId rhs = stripSextI32(function, rhsRaw);
            if (rhs < function.values.size() && !function.values[rhs].isBlockParam &&
                function.values[rhs].block == latchId) {
              const SsaInstruction &add = latch.instructions[function.values[rhs].index];
              if (add.kind == SsaInstructionKind::Op && add.op == IrOpcode::AddI32 &&
                  add.operands.size() == 2) {
                const auto step = getIntConst(function, add.operands[1]);
                const auto loadSlot = getLoadLocalSlot(function, add.operands[0]);
                if (step.has_value() && *step == 1 && loadSlot.has_value() &&
                    *loadSlot == candidate) {
                  stepOk = true;
                  newIdxVal = rhsRaw;
                }
              }
            }
          }
        }
      }
      if (writeCount == 1 && stepOk && newIdxVal != SsaNoValue &&
          function.values[newIdxVal].type == SsaType::I32) {
        chosenIdxSlot = candidate;
        chosenFinalIdx = finalIdx;
        chosenNewIdxVal = newIdxVal;
        break;
      }
    }

    if (!chosenIdxSlot.has_value() || !chosenFinalIdx.has_value()) {
      continue;
    }

    // Rewrite the exit comparison in `latch` from `rem <= 0` to `idxNext >= finalIdx`.
    SsaBlock &mutLatch = function.blocks[latchId];
    const SsaValueId boundVal =
        appendOp(function,
                 static_cast<SsaBlockId>(latchId),
                 IrOpcode::PushI32,
                 static_cast<uint32_t>(static_cast<int32_t>(*chosenFinalIdx)),
                 {},
                 SsaType::I32);
    const SsaValueId newCmp = appendOp(function,
                                       static_cast<SsaBlockId>(latchId),
                                       exitWhenTrue ? IrOpcode::CmpGeI32 : IrOpcode::CmpLtI32,
                                       0,
                                       {chosenNewIdxVal, boundVal},
                                       SsaType::Bool);
    mutLatch.terminator.value = newCmp;

    // Drop the now-dead StoreLocal remSlot (and its decrement) so dead-store doesn't keep
    // the self-referential `rem = rem - 1` alive.
    {
      SsaEditor editor(function);
      std::vector<SsaValueId> seeds;
      for (size_t i = 0; i < mutLatch.instructions.size(); ++i) {
        const SsaInstruction &inst = mutLatch.instructions[i];
        if (inst.kind == SsaInstructionKind::Op && inst.op == IrOpcode::StoreLocal &&
            inst.imm == remSlot) {
          for (const SsaValueId op : inst.operands) {
            seeds.push_back(op);
          }
          editor.erase(static_cast<SsaBlockId>(latchId), i);
        }
      }
      ssaRemoveUnread(editor, &seeds);
      std::string ignoreError;
      if (!editor.apply(ignoreError)) {
        return false;
      }
    }

    changed = true;
    break; // Let the next round / dead-store / sext-elim clean up before scanning again.
  }

  return true;
}

struct EqIncDiamond {
  SsaBlockId condBlock = SsaNoBlock;
  SsaBlockId thenBlock = SsaNoBlock;
  SsaBlockId nextBlock = SsaNoBlock;
  uint32_t valueSlot = 0;
  uint32_t accSlot = 0;
  int64_t constant = 0;
  int64_t delta = 0;
  SsaType accType = SsaType::I64;
};

// Matches `condBlock: c = CmpEqI32(LoadLocal v, K); CondBr c -> thenBlock : nextBlock`
// where `thenBlock: StoreLocal acc, AddI64(LoadLocal acc, delta); Br -> nextBlock`.
std::optional<EqIncDiamond> matchEqIncDiamond(const SsaFunction &function,
                                              const std::vector<std::vector<SsaBlockId>> &preds,
                                              const IrLocalEscapeInfo &escape,
                                              SsaBlockId condBlock,
                                              bool requirePureCondBlock) {
  const SsaBlock &cb = function.blocks[condBlock];
  const SsaTerminator &ct = cb.terminator;
  if (ct.kind != SsaTerminatorKind::CondBr || !ct.onTrue.args.empty() || !ct.onFalse.args.empty() ||
      ct.value == SsaNoValue || ct.value >= function.values.size()) {
    return std::nullopt;
  }
  const SsaValue &cv = function.values[ct.value];
  if (cv.isBlockParam || cv.block != condBlock || cv.index >= cb.instructions.size()) {
    return std::nullopt;
  }
  const SsaInstruction &cmp = cb.instructions[cv.index];
  if (cmp.kind != SsaInstructionKind::Op || cmp.op != IrOpcode::CmpEqI32 ||
      cmp.operands.size() != 2) {
    return std::nullopt;
  }
  const auto valueSlot = getLoadLocalSlot(function, cmp.operands[0]);
  const auto kConst = getIntConst(function, cmp.operands[1]);
  if (!valueSlot.has_value() || !kConst.has_value() || escape.isPinned(*valueSlot)) {
    return std::nullopt;
  }

  const SsaBlockId thenBlock = ct.onTrue.block;
  const SsaBlockId nextBlock = ct.onFalse.block;
  if (thenBlock >= function.blocks.size() || nextBlock >= function.blocks.size() ||
      preds[thenBlock].size() != 1 || preds[thenBlock][0] != condBlock) {
    return std::nullopt;
  }

  const SsaBlock &tb = function.blocks[thenBlock];
  if (!tb.params.empty() || tb.terminator.kind != SsaTerminatorKind::Br ||
      tb.terminator.onTrue.block != nextBlock || !tb.terminator.onTrue.args.empty()) {
    return std::nullopt;
  }

  // Match exactly: LoadLocal acc; PushI64 delta; AddI64; StoreLocal acc.
  if (tb.instructions.size() != 4) {
    return std::nullopt;
  }
  const SsaInstruction &i0 = tb.instructions[0];
  const SsaInstruction &i1 = tb.instructions[1];
  const SsaInstruction &i2 = tb.instructions[2];
  const SsaInstruction &i3 = tb.instructions[3];
  if (i0.kind != SsaInstructionKind::Op || i0.op != IrOpcode::LoadLocal ||
      i1.kind != SsaInstructionKind::Op || i1.op != IrOpcode::PushI64 || i1.isStringLiteral ||
      i2.kind != SsaInstructionKind::Op || i2.op != IrOpcode::AddI64 ||
      i3.kind != SsaInstructionKind::Op || i3.op != IrOpcode::StoreLocal ||
      i3.operands.size() != 1 || i2.operands.size() != 2) {
    return std::nullopt;
  }
  if (i0.imm != i3.imm || i0.imm == *valueSlot || i0.imm > std::numeric_limits<uint32_t>::max() ||
      escape.isPinned(static_cast<uint32_t>(i0.imm))) {
    return std::nullopt;
  }
  if (i2.operands[0] != i0.result || i2.operands[1] != i1.result || i3.operands[0] != i2.result) {
    return std::nullopt;
  }

  // For continuation blocks (which get bypassed), ensure `condBlock` has no side effects.
  if (requirePureCondBlock) {
    for (const SsaInstruction &inst : cb.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        continue;
      }
      if (inst.op != IrOpcode::LoadLocal && inst.op != IrOpcode::PushI32 &&
          inst.op != IrOpcode::CmpEqI32) {
        return std::nullopt;
      }
    }
  }

  EqIncDiamond d;
  d.condBlock = condBlock;
  d.thenBlock = thenBlock;
  d.nextBlock = nextBlock;
  d.valueSlot = *valueSlot;
  d.accSlot = static_cast<uint32_t>(i0.imm);
  d.constant = *kConst;
  d.delta = static_cast<int64_t>(i1.imm);
  d.accType = SsaType::I64;
  return d;
}

// Folds contiguous chains of 3+ disjoint constant-equality increment diamonds
// into <= 64-wide range-guarded bitmask tests:
//   if ((uint64_t)(v - lo) <= (hi - lo)) {
//     acc += ((mask >> (uint64_t)(v - lo)) & 1) * delta;
//   }
bool foldEqIncDiamondChains(SsaFunction &function, const IrLocalEscapeInfo &escape, bool &changed) {
  std::vector<std::vector<SsaBlockId>> preds(function.blocks.size());
  for (size_t b = 0; b < function.blocks.size(); ++b) {
    for (const SsaBlockId succ : ssaSuccessors(function.blocks[b])) {
      if (succ < preds.size()) {
        preds[succ].push_back(static_cast<SsaBlockId>(b));
      }
    }
  }

  std::vector<uint8_t> visited(function.blocks.size(), 0);
  for (size_t start = 0; start < function.blocks.size(); ++start) {
    if (visited[start]) {
      continue;
    }
    const auto first =
        matchEqIncDiamond(function, preds, escape, static_cast<SsaBlockId>(start), false);
    if (!first.has_value()) {
      continue;
    }
    std::vector<EqIncDiamond> chain = {*first};
    visited[start] = 1;
    while (true) {
      const SsaBlockId next = chain.back().nextBlock;
      if (visited[next] || preds[next].size() != 2) {
        break;
      }
      const auto more = matchEqIncDiamond(function, preds, escape, next, true);
      if (!more.has_value() || more->valueSlot != first->valueSlot ||
          more->accSlot != first->accSlot || more->delta != first->delta ||
          more->accType != first->accType) {
        break;
      }
      chain.push_back(*more);
      visited[next] = 1;
    }

    if (chain.size() < 3) {
      continue;
    }

    // Collect distinct constants and sort ascending to partition into <= 64-wide windows.
    std::vector<int64_t> constants;
    constants.reserve(chain.size());
    bool hasDuplicate = false;
    for (const EqIncDiamond &d : chain) {
      constants.push_back(d.constant);
    }
    std::sort(constants.begin(), constants.end());
    for (size_t i = 1; i < constants.size(); ++i) {
      if (constants[i] == constants[i - 1]) {
        hasDuplicate = true;
        break;
      }
    }
    if (hasDuplicate) {
      continue;
    }

    struct Window {
      int64_t lo = 0;
      int64_t hi = 0;
      uint64_t mask = 0;
      size_t count = 0;
    };
    std::vector<Window> windows;
    for (const int64_t c : constants) {
      if (!windows.empty() &&
          (static_cast<uint64_t>(c) - static_cast<uint64_t>(windows.back().lo)) <= 63u) {
        Window &w = windows.back();
        w.hi = c;
        w.mask |= (uint64_t{1} << (static_cast<uint64_t>(c) - static_cast<uint64_t>(w.lo)));
        ++w.count;
      } else {
        windows.push_back({c, c, uint64_t{1}, 1});
      }
    }

    // Only rewrite if at least one window packs >= 3 tests (net branch reduction).
    bool worthIt = false;
    for (const Window &w : windows) {
      if (w.count >= 3) {
        worthIt = true;
        break;
      }
    }
    if (!worthIt) {
      continue;
    }

    const SsaBlockId chainExit = chain.back().nextBlock;
    const uint32_t valueSlot = first->valueSlot;
    const uint32_t accSlot = first->accSlot;
    const int64_t delta = first->delta;

    // Build replacement blocks for each window, chaining `entry -> w1 -> w2 -> ... -> chainExit`.
    SsaBlockId prevTarget = chainExit;
    for (size_t wi = windows.size(); wi > 0; --wi) {
      const Window &w = windows[wi - 1];
      const SsaBlockId condId = static_cast<SsaBlockId>(function.blocks.size());
      function.blocks.emplace_back();
      const SsaBlockId hitId = static_cast<SsaBlockId>(function.blocks.size());
      function.blocks.emplace_back();

      const SsaValueId vI32 =
          appendOp(function, condId, IrOpcode::LoadLocal, valueSlot, {}, SsaType::I32);
      if (w.count == 1) {
        const SsaValueId kVal = appendOp(function,
                                         condId,
                                         IrOpcode::PushI32,
                                         static_cast<uint32_t>(static_cast<int32_t>(w.lo)),
                                         {},
                                         SsaType::I32);
        const SsaValueId cmp =
            appendOp(function, condId, IrOpcode::CmpEqI32, 0, {vI32, kVal}, SsaType::Bool);
        function.blocks[condId].terminator.kind = SsaTerminatorKind::CondBr;
        function.blocks[condId].terminator.value = cmp;
        function.blocks[condId].terminator.onTrue.block = hitId;
        function.blocks[condId].terminator.onFalse.block = prevTarget;

        const SsaValueId acc =
            appendOp(function, hitId, IrOpcode::LoadLocal, accSlot, {}, SsaType::I64);
        const SsaValueId dVal = appendOp(
            function, hitId, IrOpcode::PushI64, static_cast<uint64_t>(delta), {}, SsaType::I64);
        const SsaValueId sum =
            appendOp(function, hitId, IrOpcode::AddI64, 0, {acc, dVal}, SsaType::I64);
        appendOp(function, hitId, IrOpcode::StoreLocal, accSlot, {sum}, SsaType::Void);
        function.blocks[hitId].terminator.kind = SsaTerminatorKind::Br;
        function.blocks[hitId].terminator.onTrue.block = prevTarget;
      } else {
        const uint64_t span = static_cast<uint64_t>(w.hi - w.lo);
        const SsaValueId vI64 = appendCast(function, condId, vI32, SsaType::I64);
        const SsaValueId loVal = appendOp(
            function, condId, IrOpcode::PushI64, static_cast<uint64_t>(w.lo), {}, SsaType::I64);
        const SsaValueId diffI64 =
            appendOp(function, condId, IrOpcode::SubI64, 0, {vI64, loVal}, SsaType::I64);
        const SsaValueId diffU64 = appendCast(function, condId, diffI64, SsaType::U64);
        const SsaValueId spanI64 =
            appendOp(function, condId, IrOpcode::PushI64, span, {}, SsaType::I64);
        const SsaValueId spanU64 = appendCast(function, condId, spanI64, SsaType::U64);
        const SsaValueId inRange =
            appendOp(function, condId, IrOpcode::CmpLeU64, 0, {diffU64, spanU64}, SsaType::Bool);
        function.blocks[condId].terminator.kind = SsaTerminatorKind::CondBr;
        function.blocks[condId].terminator.value = inRange;
        function.blocks[condId].terminator.onTrue.block = hitId;
        function.blocks[condId].terminator.onFalse.block = prevTarget;

        const SsaValueId maskI64 =
            appendOp(function, hitId, IrOpcode::PushI64, w.mask, {}, SsaType::I64);
        const SsaValueId maskU64 = appendCast(function, hitId, maskI64, SsaType::U64);
        const SsaValueId shiftedU64 =
            appendOp(function, hitId, IrOpcode::ShrU64, 0, {maskU64, diffU64}, SsaType::U64);
        const SsaValueId shiftedI64 = appendCast(function, hitId, shiftedU64, SsaType::I64);
        const SsaValueId one = appendOp(function, hitId, IrOpcode::PushI64, 1, {}, SsaType::I64);
        const SsaValueId bit =
            appendOp(function, hitId, IrOpcode::AndI64, 0, {shiftedI64, one}, SsaType::I64);
        SsaValueId inc = bit;
        if (delta != 1) {
          const SsaValueId dVal = appendOp(
              function, hitId, IrOpcode::PushI64, static_cast<uint64_t>(delta), {}, SsaType::I64);
          inc = appendOp(function, hitId, IrOpcode::MulI64, 0, {bit, dVal}, SsaType::I64);
        }
        const SsaValueId acc =
            appendOp(function, hitId, IrOpcode::LoadLocal, accSlot, {}, SsaType::I64);
        const SsaValueId sum =
            appendOp(function, hitId, IrOpcode::AddI64, 0, {acc, inc}, SsaType::I64);
        appendOp(function, hitId, IrOpcode::StoreLocal, accSlot, {sum}, SsaType::Void);
        function.blocks[hitId].terminator.kind = SsaTerminatorKind::Br;
        function.blocks[hitId].terminator.onTrue.block = prevTarget;
      }

      prevTarget = condId;
    }

    // Redirect the head of the old chain to the first new window block while preserving any
    // earlier instructions in `chain[0].condBlock` (cfg-simplify sweeps orphaned blocks).
    SsaBlock &head = function.blocks[chain[0].condBlock];
    head.terminator = {};
    head.terminator.kind = SsaTerminatorKind::Br;
    head.terminator.onTrue.block = prevTarget;
    changed = true;
    break; // Rebuild predecessor lists cleanly on the next round if there are more chains.
  }

  return true;
}

} // namespace

bool runIvElimSsa(
    SsaFunction &function, const SsaModule &, const IrPassContext &, bool &changed, std::string &) {
  changed = false;
  const IrLocalEscapeInfo escape = ssaLocalEscape(function);
  if (escape.localCount == 0) {
    return true;
  }
  eliminateLockstepIvs(function, escape, changed);
  foldEqIncDiamondChains(function, escape, changed);
  return true;
}

} // namespace primec::ir_opt
