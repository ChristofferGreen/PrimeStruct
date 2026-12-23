#include "SsaPasses.h"

#include "SsaEditor.h"
#include "SsaLocals.h"
#include "primec/ir/ssa/SsaDominators.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

// Functions whose block count times local count exceeds this are left alone: the dominance frontier
// and liveness tables are sized per (block, local).
constexpr size_t MaxStateCells = 8u * 1024u * 1024u;

struct LocalSlotInfo {
  bool eligible = false;
  bool hasLoad = false;
  bool hasStore = false;
  bool hasType = false;
  SsaType type = SsaType::Void;
  std::vector<SsaBlockId> defBlocks;
  std::vector<SsaBlockId> useBlocks;
};

// Computes the dominance frontier of every reachable block using Cooper, Harvey, and Kennedy's
// runner algorithm over the dominator tree.
std::vector<std::vector<SsaBlockId>>
computeDominanceFrontiers(const std::vector<std::vector<SsaBlockId>> &predecessors,
                          const SsaDominators &dominators) {
  const size_t blockCount = predecessors.size();
  std::vector<std::vector<SsaBlockId>> frontiers(blockCount);
  std::vector<std::vector<uint8_t>> seen(blockCount);
  for (const SsaBlockId block : dominators.reversePostOrder) {
    if (predecessors[block].size() < 2) {
      continue;
    }
    const SsaBlockId idom = dominators.immediateDominator[block];
    for (const SsaBlockId pred : predecessors[block]) {
      if (!dominators.isReachable(pred)) {
        continue;
      }
      SsaBlockId runner = pred;
      while (runner != idom && runner != SsaNoBlock) {
        if (seen[runner].empty()) {
          seen[runner].assign(blockCount, 0);
        }
        if (seen[runner][block] == 0) {
          seen[runner][block] = 1;
          frontiers[runner].push_back(block);
        }
        if (runner == dominators.immediateDominator[runner]) {
          break;
        }
        runner = dominators.immediateDominator[runner];
      }
    }
  }
  return frontiers;
}

// Backward liveness for a single local slot across reachable blocks. Returns `liveIn[block]`,
// true when a load of `slot` can be reached from the entry of `block` without an intervening store.
std::vector<uint8_t> computeLocalLiveIn(const SsaFunction &function,
                                        const std::vector<std::vector<SsaBlockId>> &predecessors,
                                        const SsaDominators &dominators,
                                        size_t slot) {
  const size_t blockCount = function.blocks.size();
  std::vector<uint8_t> liveIn(blockCount, 0);
  std::vector<uint8_t> killed(blockCount, 0);
  std::vector<uint8_t> inWorklist(blockCount, 0);
  std::vector<SsaBlockId> worklist;

  for (const SsaBlockId blockId : dominators.reversePostOrder) {
    const SsaBlock &block = function.blocks[blockId];
    bool seenDef = false;
    bool useBeforeDef = false;
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op ||
          static_cast<size_t>(instruction.imm) != slot) {
        continue;
      }
      if (instruction.op == IrOpcode::LoadLocal) {
        if (!seenDef) {
          useBeforeDef = true;
          break;
        }
      } else if (instruction.op == IrOpcode::StoreLocal) {
        seenDef = true;
      }
    }
    if (seenDef) {
      killed[blockId] = 1;
    }
    if (useBeforeDef) {
      liveIn[blockId] = 1;
      for (const SsaBlockId pred : predecessors[blockId]) {
        if (dominators.isReachable(pred) && inWorklist[pred] == 0) {
          inWorklist[pred] = 1;
          worklist.push_back(pred);
        }
      }
    }
  }

  while (!worklist.empty()) {
    const SsaBlockId blockId = worklist.back();
    worklist.pop_back();
    inWorklist[blockId] = 0;
    if (liveIn[blockId] != 0 || killed[blockId] != 0) {
      continue;
    }
    liveIn[blockId] = 1;
    for (const SsaBlockId pred : predecessors[blockId]) {
      if (dominators.isReachable(pred) && liveIn[pred] == 0 && killed[pred] == 0 &&
          inWorklist[pred] == 0) {
        inWorklist[pred] = 1;
        worklist.push_back(pred);
      }
    }
  }

  return liveIn;
}

bool promoteLocals(SsaFunction &function, bool &changed, std::string &error) {
  changed = false;
  const IrLocalEscapeInfo escape = ssaLocalEscape(function);
  if (escape.localCount == 0 || !escape.pinnedSlots.empty()) {
    return true;
  }
  const size_t localCount = escape.localCount;
  const size_t blockCount = function.blocks.size();
  if (blockCount == 0 || blockCount > MaxStateCells / localCount) {
    return true;
  }

  const SsaDominators dominators = computeSsaDominators(function);
  if (dominators.reversePostOrder.empty()) {
    return true;
  }

  std::vector<std::vector<SsaBlockId>> predecessors(blockCount);
  std::vector<uint8_t> hasUnreachablePred(blockCount, 0);
  for (size_t blockId = 0; blockId < blockCount; ++blockId) {
    const bool predReachable = dominators.isReachable(static_cast<SsaBlockId>(blockId));
    for (const SsaBlockId succ : ssaSuccessors(function.blocks[blockId])) {
      if (succ >= blockCount) {
        continue;
      }
      if (predReachable) {
        predecessors[succ].push_back(static_cast<SsaBlockId>(blockId));
      } else {
        hasUnreachablePred[succ] = 1;
      }
    }
  }

  const size_t paramCount = function.parameterTypes.size();
  std::vector<LocalSlotInfo> slots(localCount);
  for (size_t s = paramCount; s < localCount; ++s) {
    slots[s].eligible = true;
  }

  // Scan all blocks to classify each local slot.
  for (size_t blockId = 0; blockId < blockCount; ++blockId) {
    const bool reachable = dominators.isReachable(static_cast<SsaBlockId>(blockId));
    const SsaBlock &block = function.blocks[blockId];
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      const uint64_t imm = instruction.imm;
      if (instruction.op == IrOpcode::FileReadByte) {
        if (imm < localCount) {
          slots[static_cast<size_t>(imm)].eligible = false;
        }
        continue;
      }
      if (instruction.op != IrOpcode::LoadLocal && instruction.op != IrOpcode::StoreLocal) {
        continue;
      }
      if (imm >= localCount) {
        continue;
      }
      LocalSlotInfo &info = slots[static_cast<size_t>(imm)];
      if (!info.eligible) {
        continue;
      }
      if (!reachable) {
        // Leave slots referenced in unreachable blocks untouched so verifier rules stay satisfied
        // without altering the CFG.
        info.eligible = false;
        continue;
      }

      SsaType valueType = SsaType::Void;
      if (instruction.op == IrOpcode::LoadLocal) {
        if (instruction.result == SsaNoValue) {
          info.eligible = false;
          continue;
        }
        valueType = function.values[instruction.result].type;
        info.hasLoad = true;
        if (info.useBlocks.empty() || info.useBlocks.back() != static_cast<SsaBlockId>(blockId)) {
          info.useBlocks.push_back(static_cast<SsaBlockId>(blockId));
        }
      } else {
        if (instruction.operands.size() != 1) {
          info.eligible = false;
          continue;
        }
        const SsaValueId stored = instruction.operands[0];
        const SsaValue &storedVal = function.values[stored];
        // SsaToPsir::bindArguments requires entry block parameters to only feed prologue stores.
        if (storedVal.isBlockParam && storedVal.block == 0) {
          info.eligible = false;
          continue;
        }
        valueType = storedVal.type;
        info.hasStore = true;
        if (info.defBlocks.empty() || info.defBlocks.back() != static_cast<SsaBlockId>(blockId)) {
          info.defBlocks.push_back(static_cast<SsaBlockId>(blockId));
        }
      }

      if (valueType == SsaType::Void) {
        info.eligible = false;
        continue;
      }
      if (!info.hasType) {
        info.hasType = true;
        info.type = valueType;
      } else if (info.type != valueType) {
        info.eligible = false;
      }
    }
  }

  std::vector<size_t> candidates;
  for (size_t s = paramCount; s < localCount; ++s) {
    if (slots[s].eligible && slots[s].hasLoad && slots[s].hasStore && slots[s].hasType) {
      candidates.push_back(s);
    }
  }
  if (candidates.empty()) {
    return true;
  }

  // Build dominator tree children in RPO order.
  std::vector<std::vector<SsaBlockId>> domChildren(blockCount);
  for (const SsaBlockId blockId : dominators.reversePostOrder) {
    const SsaBlockId idom = dominators.immediateDominator[blockId];
    if (idom != SsaNoBlock && idom != blockId) {
      domChildren[idom].push_back(blockId);
    }
  }

  const std::vector<std::vector<SsaBlockId>> frontiers =
      computeDominanceFrontiers(predecessors, dominators);

  // For each candidate slot, place pruned phi sites at the iterated dominance frontier.
  std::vector<std::vector<size_t>> phiSlotsAtBlock(blockCount);
  std::vector<uint8_t> hasPhi(blockCount, 0);
  std::vector<uint8_t> inWorklist(blockCount, 0);
  std::vector<SsaBlockId> worklist;
  std::vector<size_t> activeCandidates;

  for (const size_t s : candidates) {
    const std::vector<uint8_t> liveIn = computeLocalLiveIn(function, predecessors, dominators, s);
    bool slotOk = true;
    worklist.clear();
    std::fill(hasPhi.begin(), hasPhi.end(), 0);
    std::fill(inWorklist.begin(), inWorklist.end(), 0);

    for (const SsaBlockId defBlock : slots[s].defBlocks) {
      if (inWorklist[defBlock] == 0) {
        inWorklist[defBlock] = 1;
        worklist.push_back(defBlock);
      }
    }

    while (!worklist.empty()) {
      const SsaBlockId b = worklist.back();
      worklist.pop_back();
      for (const SsaBlockId y : frontiers[b]) {
        if (hasPhi[y] != 0 || liveIn[y] == 0) {
          continue;
        }
        if (hasUnreachablePred[y] != 0) {
          // Avoid adding block parameters to a block targeted by an unreachable predecessor.
          slotOk = false;
          break;
        }
        // Skip loop-carried locals (locals needing a block parameter at a loop header):
        // SsaToPsir emits parallel-copy edge shuffles for loop phis (inflating Wasm byte size and
        // blocking if-convert on loop-carried accumulators).
        bool isLoopHeader = false;
        for (const SsaBlockId pred : predecessors[y]) {
          if (dominators.dominates(y, pred)) {
            isLoopHeader = true;
            break;
          }
        }
        if (isLoopHeader) {
          slotOk = false;
          break;
        }
        hasPhi[y] = 1;
        phiSlotsAtBlock[y].push_back(s);
        if (inWorklist[y] == 0) {
          inWorklist[y] = 1;
          worklist.push_back(y);
        }
      }
      if (!slotOk) {
        break;
      }
    }

    if (!slotOk) {
      slots[s].eligible = false;
      for (size_t b = 0; b < blockCount; ++b) {
        if (!phiSlotsAtBlock[b].empty() && phiSlotsAtBlock[b].back() == s) {
          phiSlotsAtBlock[b].pop_back();
        }
      }
      continue;
    }
    activeCandidates.push_back(s);
  }

  if (activeCandidates.empty()) {
    return true;
  }

  // Dry-run dominator-tree DFS: disqualify any slot that has a load or phi edge argument with no
  // dominating definition (which would otherwise read PSIR's default-zero slot value).
  {
    std::vector<uint32_t> defDepth(localCount, 0);
    struct Frame {
      SsaBlockId block = 0;
      size_t nextChild = 0;
      std::vector<size_t> pushed;
    };
    std::vector<Frame> stack;
    stack.reserve(dominators.reversePostOrder.size());

    const auto enterBlock = [&](SsaBlockId b) -> Frame {
      Frame frame;
      frame.block = b;
      for (const size_t s : phiSlotsAtBlock[b]) {
        if (slots[s].eligible) {
          ++defDepth[s];
          frame.pushed.push_back(s);
        }
      }
      const SsaBlock &block = function.blocks[b];
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind != SsaInstructionKind::Op) {
          continue;
        }
        if (instruction.imm >= localCount) {
          continue;
        }
        const size_t s = static_cast<size_t>(instruction.imm);
        if (!slots[s].eligible) {
          continue;
        }
        if (instruction.op == IrOpcode::LoadLocal) {
          if (defDepth[s] == 0) {
            slots[s].eligible = false;
          }
        } else if (instruction.op == IrOpcode::StoreLocal) {
          ++defDepth[s];
          frame.pushed.push_back(s);
        }
      }
      for (const SsaBlockId succ : ssaSuccessors(block)) {
        if (succ >= blockCount) {
          continue;
        }
        for (const size_t s : phiSlotsAtBlock[succ]) {
          if (slots[s].eligible && defDepth[s] == 0) {
            slots[s].eligible = false;
          }
        }
      }
      return frame;
    };

    stack.push_back(enterBlock(0));
    while (!stack.empty()) {
      Frame &top = stack.back();
      if (top.nextChild < domChildren[top.block].size()) {
        const SsaBlockId child = domChildren[top.block][top.nextChild++];
        stack.push_back(enterBlock(child));
        continue;
      }
      for (const size_t s : top.pushed) {
        --defDepth[s];
      }
      stack.pop_back();
    }
  }

  // Filter phi placements to only the slots that passed the dry-run.
  bool anyEligible = false;
  for (const size_t s : activeCandidates) {
    if (slots[s].eligible) {
      anyEligible = true;
    }
  }
  if (!anyEligible) {
    return true;
  }

  for (size_t b = 0; b < blockCount; ++b) {
    std::vector<size_t> kept;
    kept.reserve(phiSlotsAtBlock[b].size());
    for (const size_t s : phiSlotsAtBlock[b]) {
      if (slots[s].eligible) {
        kept.push_back(s);
      }
    }
    phiSlotsAtBlock[b] = std::move(kept);
  }

  // Commit: insert block parameters and rename loads/stores along the dominator tree.
  SsaEditor editor(function);
  std::vector<std::vector<SsaValueId>> phiValuesAtBlock(blockCount);
  for (size_t b = 0; b < blockCount; ++b) {
    const auto &phiSlots = phiSlotsAtBlock[b];
    if (phiSlots.empty()) {
      continue;
    }
    phiValuesAtBlock[b].reserve(phiSlots.size());
    for (const size_t s : phiSlots) {
      const SsaValueId param = editor.newValue(slots[s].type);
      function.blocks[b].params.push_back(param);
      phiValuesAtBlock[b].push_back(param);
    }
    editor.markChanged();
  }

  std::vector<std::vector<SsaValueId>> valueStack(localCount);
  struct RenameFrame {
    SsaBlockId block = 0;
    size_t nextChild = 0;
    std::vector<size_t> pushed;
  };
  std::vector<RenameFrame> stack;
  stack.reserve(dominators.reversePostOrder.size());

  const auto enterRename = [&](SsaBlockId b) -> RenameFrame {
    RenameFrame frame;
    frame.block = b;
    const auto &phiSlots = phiSlotsAtBlock[b];
    const auto &phiValues = phiValuesAtBlock[b];
    for (size_t k = 0; k < phiSlots.size(); ++k) {
      const size_t s = phiSlots[k];
      valueStack[s].push_back(phiValues[k]);
      frame.pushed.push_back(s);
    }

    SsaBlock &block = function.blocks[b];
    for (size_t index = 0; index < block.instructions.size(); ++index) {
      const SsaInstruction &instruction = block.instructions[index];
      if (instruction.kind != SsaInstructionKind::Op || instruction.imm >= localCount) {
        continue;
      }
      const size_t s = static_cast<size_t>(instruction.imm);
      if (!slots[s].eligible) {
        continue;
      }
      if (instruction.op == IrOpcode::LoadLocal) {
        editor.replace(instruction.result, valueStack[s].back());
        editor.erase(b, index);
      } else if (instruction.op == IrOpcode::StoreLocal) {
        valueStack[s].push_back(editor.resolve(instruction.operands[0]));
        frame.pushed.push_back(s);
        editor.erase(b, index);
      }
    }

    SsaTerminator &terminator = block.terminator;
    if (terminator.kind == SsaTerminatorKind::Br) {
      const SsaBlockId succ = terminator.onTrue.block;
      if (succ < blockCount) {
        for (const size_t s : phiSlotsAtBlock[succ]) {
          terminator.onTrue.args.push_back(editor.resolve(valueStack[s].back()));
        }
      }
    } else if (terminator.kind == SsaTerminatorKind::CondBr) {
      for (SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
        const SsaBlockId succ = edge->block;
        if (succ < blockCount) {
          for (const size_t s : phiSlotsAtBlock[succ]) {
            edge->args.push_back(editor.resolve(valueStack[s].back()));
          }
        }
      }
    }

    return frame;
  };

  stack.push_back(enterRename(0));
  while (!stack.empty()) {
    RenameFrame &top = stack.back();
    if (top.nextChild < domChildren[top.block].size()) {
      const SsaBlockId child = domChildren[top.block][top.nextChild++];
      stack.push_back(enterRename(child));
      continue;
    }
    for (const size_t s : top.pushed) {
      valueStack[s].pop_back();
    }
    stack.pop_back();
  }

  if (!editor.apply(error)) {
    return false;
  }
  changed = editor.changed();
  return true;
}

} // namespace

bool runMem2RegSsa(SsaFunction &function,
                   const SsaModule & /*module*/,
                   const IrPassContext & /*context*/,
                   bool &changed,
                   std::string &error) {
  return promoteLocals(function, changed, error);
}

} // namespace primec::ir_opt
