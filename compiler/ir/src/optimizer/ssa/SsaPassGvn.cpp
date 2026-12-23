#include "SsaPasses.h"

#include "SsaEditor.h"
#include "SsaLocals.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/ir/ssa/SsaDominators.h"

#include <algorithm>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::ir_opt {
namespace {

bool isDivisionOpcode(IrOpcode op) {
  return op == IrOpcode::DivI32 || op == IrOpcode::DivI64 || op == IrOpcode::DivU64 ||
         op == IrOpcode::DivF32 || op == IrOpcode::DivF64;
}

bool isGvnPureOpcode(IrOpcode op) {
  if (isDivisionOpcode(op)) {
    return false;
  }
  return isIrPureOpcode(op) || isIrFmaOpcode(op);
}

bool isCommutativeOpcode(IrOpcode op) {
  switch (op) {
  case IrOpcode::AddI32:
  case IrOpcode::AddI64:
  case IrOpcode::MulI32:
  case IrOpcode::MulI64:
  case IrOpcode::AndI32:
  case IrOpcode::AndI64:
  case IrOpcode::OrI32:
  case IrOpcode::OrI64:
  case IrOpcode::XorI32:
  case IrOpcode::XorI64:
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    return true;
  default:
    return false;
  }
}

size_t hashCombine(size_t seed, size_t value) {
  return seed ^ (value + 0x9e3779b97f4a7c15ULL + (seed << 6u) + (seed >> 2u));
}

struct ExprKey {
  bool isCast = false;
  IrOpcode op = IrOpcode::PushI32;
  uint64_t imm = 0;
  SsaType resultType = SsaType::Void;
  SsaValueId operands[3] = {SsaNoValue, SsaNoValue, SsaNoValue};
  uint8_t arity = 0;

  bool operator==(const ExprKey &other) const {
    if (isCast != other.isCast || op != other.op || imm != other.imm ||
        resultType != other.resultType || arity != other.arity) {
      return false;
    }
    for (uint8_t i = 0; i < arity; ++i) {
      if (operands[i] != other.operands[i]) {
        return false;
      }
    }
    return true;
  }
};

struct ExprKeyHash {
  size_t operator()(const ExprKey &key) const {
    size_t h = static_cast<size_t>(key.isCast);
    h = hashCombine(h, static_cast<size_t>(key.op));
    h = hashCombine(h, static_cast<size_t>(key.imm));
    h = hashCombine(h, static_cast<size_t>(key.resultType));
    h = hashCombine(h, static_cast<size_t>(key.arity));
    for (uint8_t i = 0; i < key.arity; ++i) {
      h = hashCombine(h, static_cast<size_t>(key.operands[i]));
    }
    return h;
  }
};

struct LocalKey {
  uint64_t slot = 0;
  SsaType resultType = SsaType::Void;

  bool operator==(const LocalKey &other) const {
    return slot == other.slot && resultType == other.resultType;
  }
};

struct LocalKeyHash {
  size_t operator()(const LocalKey &key) const {
    return hashCombine(static_cast<size_t>(key.slot), static_cast<size_t>(key.resultType));
  }
};

struct LocalUndoEntry {
  LocalKey key;
  bool hadPrevious = false;
  SsaValueId previousValue = SsaNoValue;
};

class ScopedExprTable {
public:
  SsaValueId lookup(const ExprKey &key) const {
    const auto it = map_.find(key);
    return it != map_.end() ? it->second : SsaNoValue;
  }

  void insert(const ExprKey &key, SsaValueId value) {
    auto [it, inserted] = map_.emplace(key, value);
    if (inserted) {
      trail_.push_back(key);
    }
  }

  size_t mark() const {
    return trail_.size();
  }

  void restore(size_t mark) {
    while (trail_.size() > mark) {
      map_.erase(trail_.back());
      trail_.pop_back();
    }
  }

private:
  std::unordered_map<ExprKey, SsaValueId, ExprKeyHash> map_;
  std::vector<ExprKey> trail_;
};

class ScopedLocalTable {
public:
  SsaValueId lookup(const LocalKey &key) const {
    const auto it = map_.find(key);
    return it != map_.end() ? it->second : SsaNoValue;
  }

  void set(const LocalKey &key, SsaValueId value) {
    const auto it = map_.find(key);
    if (it != map_.end()) {
      trail_.push_back({key, true, it->second});
      it->second = value;
    } else {
      trail_.push_back({key, false, SsaNoValue});
      map_.emplace(key, value);
    }
  }

  void invalidateSlot(uint64_t slot) {
    const auto rangeIt = slotKeys_.find(slot);
    if (rangeIt == slotKeys_.end()) {
      return;
    }
    for (const SsaType type : rangeIt->second) {
      const LocalKey key{slot, type};
      const auto it = map_.find(key);
      if (it != map_.end()) {
        trail_.push_back({key, true, it->second});
        map_.erase(it);
      }
    }
  }

  void recordTypeForSlot(uint64_t slot, SsaType type) {
    auto &types = slotKeys_[slot];
    if (std::find(types.begin(), types.end(), type) == types.end()) {
      types.push_back(type);
    }
  }

  size_t mark() const {
    return trail_.size();
  }

  void restore(size_t mark) {
    while (trail_.size() > mark) {
      const LocalUndoEntry entry = trail_.back();
      trail_.pop_back();
      if (entry.hadPrevious) {
        map_[entry.key] = entry.previousValue;
      } else {
        map_.erase(entry.key);
      }
    }
  }

  void clearForNewScope(std::unordered_map<LocalKey, SsaValueId, LocalKeyHash> &savedMap,
                        std::vector<LocalUndoEntry> &savedTrail) {
    savedMap = std::move(map_);
    savedTrail = std::move(trail_);
    map_.clear();
    trail_.clear();
  }

  void restoreScope(std::unordered_map<LocalKey, SsaValueId, LocalKeyHash> &savedMap,
                    std::vector<LocalUndoEntry> &savedTrail) {
    map_ = std::move(savedMap);
    trail_ = std::move(savedTrail);
  }

private:
  std::unordered_map<LocalKey, SsaValueId, LocalKeyHash> map_;
  std::vector<LocalUndoEntry> trail_;
  std::unordered_map<uint64_t, std::vector<SsaType>> slotKeys_;
};

class GvnRunner {
public:
  explicit GvnRunner(SsaFunction &function)
      : function_(function), editor_(function), dominators_(computeSsaDominators(function)) {
    const IrLocalEscapeInfo escape = ssaLocalEscape(function);
    trackLocals_ = escape.pinnedSlots.empty();

    const size_t blockCount = function.blocks.size();
    domChildren_.resize(blockCount);
    predCount_.assign(blockCount, 0);
    singlePred_.assign(blockCount, SsaNoBlock);

    for (size_t b = 0; b < blockCount; ++b) {
      if (!dominators_.isReachable(static_cast<SsaBlockId>(b))) {
        continue;
      }
      if (b != 0) {
        const SsaBlockId idom = dominators_.immediateDominator[b];
        if (idom != SsaNoBlock && idom != b) {
          domChildren_[idom].push_back(static_cast<SsaBlockId>(b));
        }
      }
      for (const SsaBlockId succ : ssaSuccessors(function.blocks[b])) {
        if (succ < blockCount) {
          ++predCount_[succ];
          singlePred_[succ] = static_cast<SsaBlockId>(b);
        }
      }
    }
  }

  bool run(bool &changed, std::string &error) {
    if (function_.blocks.empty()) {
      changed = false;
      return true;
    }
    visitBlock(0, SsaNoBlock);
    if (!deadSeeds_.empty()) {
      ssaRemoveUnread(editor_, &deadSeeds_);
    }
    changed = editor_.changed();
    if (!changed) {
      return true;
    }
    return editor_.apply(error);
  }

private:
  void visitBlock(SsaBlockId blockId, SsaBlockId parentDom) {
    const size_t exprMark = exprTable_.mark();
    const bool inheritLocals =
        blockId == 0 || (predCount_[blockId] == 1 && singlePred_[blockId] == parentDom);

    std::unordered_map<LocalKey, SsaValueId, LocalKeyHash> savedLocalMap;
    std::vector<LocalUndoEntry> savedLocalTrail;
    size_t localMark = 0;
    if (trackLocals_) {
      if (inheritLocals) {
        localMark = localTable_.mark();
      } else {
        localTable_.clearForNewScope(savedLocalMap, savedLocalTrail);
      }
    }

    const SsaBlock &block = function_.blocks[blockId];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      processInstruction(blockId, i, block.instructions[i]);
    }

    for (const SsaBlockId child : domChildren_[blockId]) {
      visitBlock(child, blockId);
    }

    if (trackLocals_) {
      if (inheritLocals) {
        localTable_.restore(localMark);
      } else {
        localTable_.restoreScope(savedLocalMap, savedLocalTrail);
      }
    }
    exprTable_.restore(exprMark);
  }

  // Canonicalizes a value ID for expression-key matching: uses the active dominating LoadLocal
  // value if one is tracked, without replacing the LoadLocal instruction itself across blocks.
  SsaValueId canonicalOperand(SsaValueId operand) const {
    const SsaValueId resolved = editor_.resolve(operand);
    if (trackLocals_) {
      const auto it = localValueAlias_.find(resolved);
      if (it != localValueAlias_.end()) {
        return it->second;
      }
    }
    return resolved;
  }

  void processInstruction(SsaBlockId blockId, size_t index, const SsaInstruction &inst) {
    if (inst.kind == SsaInstructionKind::Cast) {
      if (inst.result == SsaNoValue || inst.operands.size() != 1) {
        return;
      }
      const SsaValueId op0 = editor_.resolve(inst.operands[0]);
      const SsaType resultType = function_.values[inst.result].type;
      if (function_.values[op0].type == resultType) {
        replaceAndErase(blockId, index, inst, op0);
        return;
      }
      ExprKey key;
      key.isCast = true;
      key.resultType = resultType;
      key.operands[0] = op0;
      key.arity = 1;
      const SsaValueId existing = exprTable_.lookup(key);
      if (existing != SsaNoValue) {
        replaceAndErase(blockId, index, inst, existing);
      } else {
        exprTable_.insert(key, inst.result);
      }
      return;
    }

    // Track local writes and redundant non-clobbered LoadLocal instructions.
    if (trackLocals_) {
      if (ssaWritesLocal(inst)) {
        localTable_.invalidateSlot(inst.imm);
        return;
      }
      if (ssaIsLocalLoad(inst)) {
        if (inst.result == SsaNoValue) {
          return;
        }
        const LocalKey key{inst.imm, function_.values[inst.result].type};
        const SsaValueId existing = localTable_.lookup(key);
        if (existing != SsaNoValue) {
          // Only replace LoadLocal within the same block to avoid introducing cross-block spills
          // in stack IR. Cross-block dominating loads are still aliased for pure expression CSE.
          if (function_.values[existing].block == blockId) {
            replaceAndErase(blockId, index, inst, existing);
          } else {
            localValueAlias_[inst.result] = existing;
          }
        } else {
          localTable_.recordTypeForSlot(key.slot, key.resultType);
          localTable_.set(key, inst.result);
        }
        return;
      }
    }

    if (inst.result == SsaNoValue || ssaIsTrivialConstant(inst) || !isGvnPureOpcode(inst.op)) {
      return;
    }

    const int expectedArity = isIrFmaOpcode(inst.op) ? 3 : irPureOpcodeArity(inst.op);
    if (expectedArity <= 0 || inst.operands.size() != static_cast<size_t>(expectedArity)) {
      return;
    }

    ExprKey key;
    key.isCast = false;
    key.op = inst.op;
    key.imm = inst.imm;
    key.resultType = function_.values[inst.result].type;
    key.arity = static_cast<uint8_t>(expectedArity);
    for (int i = 0; i < expectedArity; ++i) {
      key.operands[i] = canonicalOperand(inst.operands[static_cast<size_t>(i)]);
    }
    if (key.arity == 2 && isCommutativeOpcode(inst.op) && key.operands[0] > key.operands[1]) {
      std::swap(key.operands[0], key.operands[1]);
    }

    const SsaValueId existing = exprTable_.lookup(key);
    if (existing != SsaNoValue) {
      replaceAndErase(blockId, index, inst, existing);
    } else {
      exprTable_.insert(key, inst.result);
    }
  }

  void replaceAndErase(SsaBlockId blockId,
                       size_t index,
                       const SsaInstruction &inst,
                       SsaValueId replacement) {
    editor_.replace(inst.result, replacement);
    editor_.erase(blockId, index);
    for (const SsaValueId operand : inst.operands) {
      deadSeeds_.push_back(operand);
    }
  }

  SsaFunction &function_;
  SsaEditor editor_;
  SsaDominators dominators_;
  bool trackLocals_ = false;
  std::vector<std::vector<SsaBlockId>> domChildren_;
  std::vector<uint32_t> predCount_;
  std::vector<SsaBlockId> singlePred_;
  std::unordered_map<SsaValueId, SsaValueId> localValueAlias_;
  ScopedExprTable exprTable_;
  ScopedLocalTable localTable_;
  std::vector<SsaValueId> deadSeeds_;
};

} // namespace

bool runGvnSsa(SsaFunction &function,
               const SsaModule &,
               const IrPassContext &,
               bool &changed,
               std::string &error) {
  GvnRunner runner(function);
  return runner.run(changed, error);
}

} // namespace primec::ir_opt
