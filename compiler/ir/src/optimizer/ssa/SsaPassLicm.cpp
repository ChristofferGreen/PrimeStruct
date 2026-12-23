#include "SsaPasses.h"

#include "SsaEditor.h"
#include "SsaLocals.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/ir/ssa/SsaDominators.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace primec::ir_opt {
namespace {

struct NaturalLoop {
  SsaBlockId header = SsaNoBlock;
  std::vector<SsaBlockId> blocks;
  std::vector<bool> inLoop;
};

struct Predecessors {
  std::vector<std::vector<SsaBlockId>> list;
};

Predecessors computePredecessors(const SsaFunction &function, const SsaDominators &dom) {
  Predecessors preds;
  preds.list.resize(function.blocks.size());
  for (SsaBlockId block = 0; block < function.blocks.size(); ++block) {
    if (!dom.isReachable(block)) {
      continue;
    }
    for (const SsaBlockId succ : ssaSuccessors(function.blocks[block])) {
      if (succ < function.blocks.size()) {
        preds.list[succ].push_back(block);
      }
    }
  }
  return preds;
}

std::vector<NaturalLoop>
findNaturalLoops(const SsaFunction &function, const SsaDominators &dom, const Predecessors &preds) {
  std::unordered_map<SsaBlockId, std::vector<SsaBlockId>> latchesByHeader;
  for (SsaBlockId u = 0; u < function.blocks.size(); ++u) {
    if (!dom.isReachable(u)) {
      continue;
    }
    for (const SsaBlockId h : ssaSuccessors(function.blocks[u])) {
      if (h != 0 && h < function.blocks.size() && dom.dominates(h, u)) {
        latchesByHeader[h].push_back(u);
      }
    }
  }

  std::vector<NaturalLoop> loops;
  loops.reserve(latchesByHeader.size());
  for (const auto &[header, latches] : latchesByHeader) {
    NaturalLoop loop;
    loop.header = header;
    loop.inLoop.assign(function.blocks.size(), false);
    loop.inLoop[header] = true;
    loop.blocks.push_back(header);

    std::vector<SsaBlockId> work;
    for (const SsaBlockId latch : latches) {
      if (!loop.inLoop[latch]) {
        loop.inLoop[latch] = true;
        loop.blocks.push_back(latch);
        work.push_back(latch);
      }
    }
    while (!work.empty()) {
      const SsaBlockId current = work.back();
      work.pop_back();
      for (const SsaBlockId pred : preds.list[current]) {
        if (!dom.isReachable(pred) || loop.inLoop[pred]) {
          continue;
        }
        loop.inLoop[pred] = true;
        loop.blocks.push_back(pred);
        work.push_back(pred);
      }
    }
    std::sort(loop.blocks.begin(), loop.blocks.end());
    loops.push_back(std::move(loop));
  }

  // Process inner loops before outer loops.
  std::sort(loops.begin(), loops.end(), [](const NaturalLoop &a, const NaturalLoop &b) {
    if (a.blocks.size() != b.blocks.size()) {
      return a.blocks.size() < b.blocks.size();
    }
    return a.header < b.header;
  });
  return loops;
}

bool isTrappingOrExcludedDiv(IrOpcode op) {
  switch (op) {
  case IrOpcode::DivI32:
  case IrOpcode::DivI64:
  case IrOpcode::DivU64:
  case IrOpcode::DivF32:
  case IrOpcode::DivF64:
    return true;
  default:
    return false;
  }
}

bool isBareConstant(const SsaInstruction &instruction) {
  uint64_t slot = 0;
  return ssaConstantSlot(instruction, slot);
}

bool isSafeLicmCandidate(const SsaInstruction &instruction,
                         bool localsCanHoist,
                         const std::unordered_set<uint64_t> &writtenLocals) {
  if (instruction.result == SsaNoValue) {
    return false;
  }
  if (instruction.kind == SsaInstructionKind::Cast) {
    return true;
  }
  if (instruction.kind != SsaInstructionKind::Op) {
    return false;
  }
  // Never hoist trivial constants or bare Push* constants on their own.
  if (ssaIsTrivialConstant(instruction) || isBareConstant(instruction)) {
    return false;
  }
  if (instruction.op == IrOpcode::LoadLocal) {
    return localsCanHoist && writtenLocals.count(instruction.imm) == 0;
  }
  if (isTrappingOrExcludedDiv(instruction.op)) {
    return false;
  }
  if (isIrPureOpcode(instruction.op) || isIrFmaOpcode(instruction.op)) {
    return true;
  }
  return false;
}

std::unordered_set<uint64_t> collectWrittenLocals(const SsaFunction &function,
                                                  const NaturalLoop &loop) {
  std::unordered_set<uint64_t> written;
  for (const SsaBlockId blockId : loop.blocks) {
    for (const SsaInstruction &instruction : function.blocks[blockId].instructions) {
      if (ssaWritesLocal(instruction)) {
        written.insert(instruction.imm);
      }
    }
  }
  return written;
}

struct ConstantKey {
  IrOpcode op;
  uint64_t imm;
  SsaType type;

  bool operator==(const ConstantKey &other) const {
    return op == other.op && imm == other.imm && type == other.type;
  }
};

struct ConstantKeyHash {
  size_t operator()(const ConstantKey &key) const {
    size_t h = std::hash<uint64_t>{}(key.imm);
    h ^= static_cast<size_t>(key.op) * 2654435761u + 0x9e3779b9u + (h << 6) + (h >> 2);
    h ^= static_cast<size_t>(key.type) * 40503u + 0x9e3779b9u + (h << 6) + (h >> 2);
    return h;
  }
};

// Finds a single existing outside predecessor of `header` that ends in an unconditional `Br` to
// `header`, or returns SsaNoBlock if a dedicated preheader block must be created.
SsaBlockId findReusablePreheader(const SsaFunction &function,
                                 const NaturalLoop &loop,
                                 const SsaDominators &dom,
                                 const Predecessors &preds,
                                 bool &hasOutsidePred) {
  hasOutsidePred = false;
  SsaBlockId candidate = SsaNoBlock;
  for (const SsaBlockId pred : preds.list[loop.header]) {
    if (!dom.isReachable(pred) || loop.inLoop[pred]) {
      continue;
    }
    hasOutsidePred = true;
    if (candidate == SsaNoBlock) {
      candidate = pred;
    } else if (candidate != pred) {
      return SsaNoBlock;
    }
  }
  if (candidate == SsaNoBlock) {
    return SsaNoBlock;
  }
  const SsaTerminator &term = function.blocks[candidate].terminator;
  if (term.kind == SsaTerminatorKind::Br && term.onTrue.block == loop.header) {
    return candidate;
  }
  return SsaNoBlock;
}

SsaBlockId
createPreheader(SsaFunction &function, const NaturalLoop &loop, const SsaDominators &dom) {
  const SsaBlockId header = loop.header;
  const SsaBlockId preheaderId = static_cast<SsaBlockId>(function.blocks.size());
  SsaBlock preheader;
  preheader.terminator.kind = SsaTerminatorKind::Br;
  preheader.terminator.onTrue.block = header;
  preheader.terminator.debugId = function.blocks[header].terminator.debugId;

  const size_t paramCount = function.blocks[header].params.size();
  preheader.params.reserve(paramCount);
  preheader.terminator.onTrue.args.reserve(paramCount);
  for (size_t i = 0; i < paramCount; ++i) {
    const SsaType paramType = function.values[function.blocks[header].params[i]].type;
    const SsaValueId paramId =
        function.addValue(paramType, true, preheaderId, static_cast<uint32_t>(i));
    preheader.params.push_back(paramId);
    preheader.terminator.onTrue.args.push_back(paramId);
  }
  function.blocks.push_back(std::move(preheader));

  // Redirect all reachable outside edges targeting `header` to `preheaderId`.
  for (SsaBlockId blockId = 0; blockId < preheaderId; ++blockId) {
    if (!dom.isReachable(blockId) || loop.inLoop[blockId]) {
      continue;
    }
    SsaTerminator &term = function.blocks[blockId].terminator;
    if ((term.kind == SsaTerminatorKind::Br || term.kind == SsaTerminatorKind::CondBr) &&
        term.onTrue.block == header) {
      term.onTrue.block = preheaderId;
    }
    if (term.kind == SsaTerminatorKind::CondBr && term.onFalse.block == header) {
      term.onFalse.block = preheaderId;
    }
  }
  return preheaderId;
}

bool hoistLoop(SsaFunction &function,
               const NaturalLoop &loop,
               const SsaDominators &dom,
               const Predecessors &preds,
               bool localsCanHoist,
               bool &hoistedAny,
               std::string &error) {
  hoistedAny = false;
  bool hasOutsidePred = false;
  SsaBlockId preheader = findReusablePreheader(function, loop, dom, preds, hasOutsidePred);
  if (!hasOutsidePred) {
    return true;
  }

  const std::unordered_set<uint64_t> writtenLocals = collectWrittenLocals(function, loop);
  std::vector<bool> hoistedValue(function.values.size(), false);
  std::vector<std::pair<SsaBlockId, size_t>> hoistList;

  const auto isOperandInvariant = [&](SsaValueId operand) -> bool {
    if (operand >= function.values.size()) {
      return false;
    }
    if (hoistedValue[operand]) {
      return true;
    }
    const SsaValue &val = function.values[operand];
    if (!loop.inLoop[val.block]) {
      return true;
    }
    if (!val.isBlockParam) {
      const SsaInstruction &def = function.blocks[val.block].instructions[val.index];
      if (isBareConstant(def)) {
        return true; // Cloned into preheader only if a hoisted op uses it.
      }
    }
    return false;
  };

  // Fixed-point scan: discover hoistable instructions in definition order.
  bool progress = true;
  while (progress) {
    progress = false;
    for (const SsaBlockId blockId : loop.blocks) {
      const SsaBlock &block = function.blocks[blockId];
      for (size_t index = 0; index < block.instructions.size(); ++index) {
        const SsaInstruction &inst = block.instructions[index];
        if (inst.result == SsaNoValue || hoistedValue[inst.result]) {
          continue;
        }
        if (!isSafeLicmCandidate(inst, localsCanHoist, writtenLocals)) {
          continue;
        }
        bool allInvariant = true;
        bool hasNonConstantOperand = inst.operands.empty(); // LoadLocal has no operands.
        for (const SsaValueId operand : inst.operands) {
          if (!isOperandInvariant(operand)) {
            allInvariant = false;
            break;
          }
          const SsaValue &val = function.values[operand];
          if (val.isBlockParam ||
              !isBareConstant(function.blocks[val.block].instructions[val.index])) {
            hasNonConstantOperand = true;
          }
        }
        if (!allInvariant || !hasNonConstantOperand) {
          continue;
        }
        hoistedValue[inst.result] = true;
        hoistList.emplace_back(blockId, index);
        progress = true;
      }
    }
  }

  if (hoistList.empty()) {
    return true;
  }

  if (preheader == SsaNoBlock) {
    preheader = createPreheader(function, loop, dom);
  }

  SsaEditor editor(function);
  const size_t insertIndex = function.blocks[preheader].instructions.size();
  std::unordered_map<ConstantKey, SsaValueId, ConstantKeyHash> preheaderConstants;
  std::vector<SsaValueId> deadSeeds;

  const auto getPreheaderOperand = [&](SsaValueId operand) -> SsaValueId {
    if (operand >= function.values.size() || hoistedValue[operand]) {
      return editor.resolve(operand);
    }
    const SsaValue &val = function.values[operand];
    if (!loop.inLoop[val.block] || val.isBlockParam) {
      return editor.resolve(operand);
    }
    const SsaInstruction &def = function.blocks[val.block].instructions[val.index];
    if (!isBareConstant(def)) {
      return editor.resolve(operand);
    }
    const ConstantKey key{def.op, def.imm, val.type};
    const auto it = preheaderConstants.find(key);
    if (it != preheaderConstants.end()) {
      return it->second;
    }
    SsaInstruction clone = def;
    clone.result = editor.newValue(val.type);
    preheaderConstants.emplace(key, clone.result);
    editor.insertBefore(preheader, insertIndex, std::move(clone));
    deadSeeds.push_back(operand);
    return preheaderConstants.at(key);
  };

  for (const auto &[blockId, index] : hoistList) {
    const SsaInstruction &original = function.blocks[blockId].instructions[index];
    const SsaType resultType = function.values[original.result].type;
    SsaInstruction moved = original;
    moved.result = editor.newValue(resultType);
    for (SsaValueId &operand : moved.operands) {
      operand = getPreheaderOperand(operand);
    }
    editor.replace(original.result, moved.result);
    editor.erase(blockId, index);
    editor.insertBefore(preheader, insertIndex, std::move(moved));
  }

  if (!deadSeeds.empty()) {
    ssaRemoveUnread(editor, &deadSeeds);
  }
  editor.markChanged();
  hoistedAny = true;
  return editor.apply(error);
}

} // namespace

bool runLicmSsa(SsaFunction &function,
                const SsaModule &,
                const IrPassContext &,
                bool &changed,
                std::string &error) {
  changed = false;
  if (function.blocks.size() <= 1) {
    return true;
  }

  const IrLocalEscapeInfo escape = ssaLocalEscape(function);
  const bool localsCanHoist = escape.pinnedSlots.empty();

  // Recompute dominators and loops after each loop that actually changes so nested loops
  // see newly created preheaders and hoisted values accurately.
  constexpr size_t MaxIterations = 64;
  for (size_t iter = 0; iter < MaxIterations; ++iter) {
    const SsaDominators dom = computeSsaDominators(function);
    const Predecessors preds = computePredecessors(function, dom);
    const std::vector<NaturalLoop> loops = findNaturalLoops(function, dom, preds);
    if (loops.empty()) {
      break;
    }

    bool anyInPass = false;
    for (const NaturalLoop &loop : loops) {
      bool hoistedAny = false;
      if (!hoistLoop(function, loop, dom, preds, localsCanHoist, hoistedAny, error)) {
        return false;
      }
      if (hoistedAny) {
        changed = true;
        anyInPass = true;
        break; // Recompute dominators/loops for outer loops.
      }
    }
    if (!anyInPass) {
      break;
    }
  }
  return true;
}

} // namespace primec::ir_opt
