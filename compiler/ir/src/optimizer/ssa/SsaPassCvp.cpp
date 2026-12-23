#include "SsaPasses.h"

#include "SsaEditor.h"
#include "SsaLocals.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/ir/ssa/SsaDominators.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace primec::ir_opt {
namespace {

constexpr size_t MaxCvpBlocks = 8192;
constexpr size_t MaxCvpFacts = 4096;
constexpr size_t MaxExcludedConstants = 4;

enum class IntPred : uint8_t {
  Eq,
  Ne,
  LtS,
  LeS,
  GtS,
  GeS,
  LtU,
  LeU,
  GtU,
  GeU,
};

bool decodeIntComparison(IrOpcode op, IntPred &pred) {
  switch (op) {
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpEqI64:
    pred = IntPred::Eq;
    return true;
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpNeI64:
    pred = IntPred::Ne;
    return true;
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLtI64:
    pred = IntPred::LtS;
    return true;
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpLeI64:
    pred = IntPred::LeS;
    return true;
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGtI64:
    pred = IntPred::GtS;
    return true;
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpGeI64:
    pred = IntPred::GeS;
    return true;
  case IrOpcode::CmpLtU64:
    pred = IntPred::LtU;
    return true;
  case IrOpcode::CmpLeU64:
    pred = IntPred::LeU;
    return true;
  case IrOpcode::CmpGtU64:
    pred = IntPred::GtU;
    return true;
  case IrOpcode::CmpGeU64:
    pred = IntPred::GeU;
    return true;
  default:
    // Float comparisons (Cmp*F32/F64) are intentionally excluded because NaN breaks inversion.
    return false;
  }
}

IntPred invertIntPred(IntPred pred) {
  switch (pred) {
  case IntPred::Eq:
    return IntPred::Ne;
  case IntPred::Ne:
    return IntPred::Eq;
  case IntPred::LtS:
    return IntPred::GeS;
  case IntPred::LeS:
    return IntPred::GtS;
  case IntPred::GtS:
    return IntPred::LeS;
  case IntPred::GeS:
    return IntPred::LtS;
  case IntPred::LtU:
    return IntPred::GeU;
  case IntPred::LeU:
    return IntPred::GtU;
  case IntPred::GtU:
    return IntPred::LeU;
  case IntPred::GeU:
    return IntPred::LtU;
  }
  return pred;
}

IntPred swapIntPred(IntPred pred) {
  switch (pred) {
  case IntPred::Eq:
    return IntPred::Eq;
  case IntPred::Ne:
    return IntPred::Ne;
  case IntPred::LtS:
    return IntPred::GtS;
  case IntPred::LeS:
    return IntPred::GeS;
  case IntPred::GtS:
    return IntPred::LtS;
  case IntPred::GeS:
    return IntPred::LeS;
  case IntPred::LtU:
    return IntPred::GtU;
  case IntPred::LeU:
    return IntPred::GeU;
  case IntPred::GtU:
    return IntPred::LtU;
  case IntPred::GeU:
    return IntPred::LeU;
  }
  return pred;
}

int64_t asSigned(uint64_t raw) {
  return static_cast<int64_t>(raw);
}

bool evalIntPred(IntPred pred, uint64_t lhs, uint64_t rhs) {
  switch (pred) {
  case IntPred::Eq:
    return lhs == rhs;
  case IntPred::Ne:
    return lhs != rhs;
  case IntPred::LtS:
    return asSigned(lhs) < asSigned(rhs);
  case IntPred::LeS:
    return asSigned(lhs) <= asSigned(rhs);
  case IntPred::GtS:
    return asSigned(lhs) > asSigned(rhs);
  case IntPred::GeS:
    return asSigned(lhs) >= asSigned(rhs);
  case IntPred::LtU:
    return lhs < rhs;
  case IntPred::LeU:
    return lhs <= rhs;
  case IntPred::GtU:
    return lhs > rhs;
  case IntPred::GeU:
    return lhs >= rhs;
  }
  return false;
}

// Given that `active(x, y)` holds, returns whether `query(x, y)` is implied true/false.
std::optional<bool> predImplies(IntPred active, IntPred query) {
  if (active == query) {
    return true;
  }
  if (invertIntPred(active) == query) {
    return false;
  }
  switch (active) {
  case IntPred::Eq:
    switch (query) {
    case IntPred::LeS:
    case IntPred::GeS:
    case IntPred::LeU:
    case IntPred::GeU:
      return true;
    case IntPred::LtS:
    case IntPred::GtS:
    case IntPred::LtU:
    case IntPred::GtU:
      return false;
    default:
      break;
    }
    break;
  case IntPred::LtS:
    if (query == IntPred::LeS || query == IntPred::Ne) {
      return true;
    }
    if (query == IntPred::Eq || query == IntPred::GtS) {
      return false;
    }
    break;
  case IntPred::GtS:
    if (query == IntPred::GeS || query == IntPred::Ne) {
      return true;
    }
    if (query == IntPred::Eq || query == IntPred::LtS) {
      return false;
    }
    break;
  case IntPred::LtU:
    if (query == IntPred::LeU || query == IntPred::Ne) {
      return true;
    }
    if (query == IntPred::Eq || query == IntPred::GtU) {
      return false;
    }
    break;
  case IntPred::GtU:
    if (query == IntPred::GeU || query == IntPred::Ne) {
      return true;
    }
    if (query == IntPred::Eq || query == IntPred::LtU) {
      return false;
    }
    break;
  default:
    break;
  }
  return std::nullopt;
}

struct IntBound {
  int64_t sMin = std::numeric_limits<int64_t>::min();
  int64_t sMax = std::numeric_limits<int64_t>::max();
  uint64_t uMin = 0;
  uint64_t uMax = std::numeric_limits<uint64_t>::max();
  uint64_t excluded[MaxExcludedConstants] = {};
  uint8_t excludedCount = 0;

  bool isContradictory() const {
    return sMin > sMax || uMin > uMax;
  }

  bool isExcluded(uint64_t c) const {
    for (uint8_t i = 0; i < excludedCount; ++i) {
      if (excluded[i] == c) {
        return true;
      }
    }
    return false;
  }

  void tightenCrossDomain() {
    if (isContradictory()) {
      return;
    }
    // When the signed interval stays within a single sign half, ordering agrees with unsigned.
    if (sMin >= 0 || sMax < 0) {
      uMin = std::max(uMin, static_cast<uint64_t>(sMin));
      uMax = std::min(uMax, static_cast<uint64_t>(sMax));
    }
    constexpr uint64_t kMaxSigned = static_cast<uint64_t>(std::numeric_limits<int64_t>::max());
    if (uMax <= kMaxSigned || uMin > kMaxSigned) {
      sMin = std::max(sMin, asSigned(uMin));
      sMax = std::min(sMax, asSigned(uMax));
    }
  }

  void apply(IntPred pred, uint64_t c) {
    if (isContradictory()) {
      return;
    }
    const int64_t sc = asSigned(c);
    switch (pred) {
    case IntPred::Eq:
      sMin = std::max(sMin, sc);
      sMax = std::min(sMax, sc);
      uMin = std::max(uMin, c);
      uMax = std::min(uMax, c);
      break;
    case IntPred::Ne:
      if (!isExcluded(c) && excludedCount < MaxExcludedConstants) {
        excluded[excludedCount++] = c;
      }
      if (sc == sMin && sMin < std::numeric_limits<int64_t>::max()) {
        ++sMin;
      }
      if (sc == sMax && sMax > std::numeric_limits<int64_t>::min()) {
        --sMax;
      }
      if (c == uMin && uMin < std::numeric_limits<uint64_t>::max()) {
        ++uMin;
      }
      if (c == uMax && uMax > 0) {
        --uMax;
      }
      break;
    case IntPred::LtS:
      if (sc == std::numeric_limits<int64_t>::min()) {
        sMin = 1;
        sMax = 0;
        return;
      }
      sMax = std::min(sMax, sc - 1);
      break;
    case IntPred::LeS:
      sMax = std::min(sMax, sc);
      break;
    case IntPred::GtS:
      if (sc == std::numeric_limits<int64_t>::max()) {
        sMin = 1;
        sMax = 0;
        return;
      }
      sMin = std::max(sMin, sc + 1);
      break;
    case IntPred::GeS:
      sMin = std::max(sMin, sc);
      break;
    case IntPred::LtU:
      if (c == 0) {
        uMin = 1;
        uMax = 0;
        return;
      }
      uMax = std::min(uMax, c - 1);
      break;
    case IntPred::LeU:
      uMax = std::min(uMax, c);
      break;
    case IntPred::GtU:
      if (c == std::numeric_limits<uint64_t>::max()) {
        uMin = 1;
        uMax = 0;
        return;
      }
      uMin = std::max(uMin, c + 1);
      break;
    case IntPred::GeU:
      uMin = std::max(uMin, c);
      break;
    }
    tightenCrossDomain();
  }

  std::optional<bool> query(IntPred pred, uint64_t c) const {
    if (isContradictory()) {
      return std::nullopt;
    }
    const int64_t sc = asSigned(c);
    switch (pred) {
    case IntPred::Eq:
      if ((sMin == sMax && static_cast<uint64_t>(sMin) == c) || (uMin == uMax && uMin == c)) {
        return true;
      }
      if (sc < sMin || sc > sMax || c < uMin || c > uMax || isExcluded(c)) {
        return false;
      }
      return std::nullopt;
    case IntPred::Ne: {
      const std::optional<bool> eq = query(IntPred::Eq, c);
      return eq.has_value() ? std::optional<bool>(!*eq) : std::nullopt;
    }
    case IntPred::LtS:
      if (sMax < sc) {
        return true;
      }
      if (sMin >= sc) {
        return false;
      }
      return std::nullopt;
    case IntPred::LeS:
      if (sMax <= sc) {
        return true;
      }
      if (sMin > sc) {
        return false;
      }
      return std::nullopt;
    case IntPred::GtS:
      if (sMin > sc) {
        return true;
      }
      if (sMax <= sc) {
        return false;
      }
      return std::nullopt;
    case IntPred::GeS:
      if (sMin >= sc) {
        return true;
      }
      if (sMax < sc) {
        return false;
      }
      return std::nullopt;
    case IntPred::LtU:
      if (uMax < c) {
        return true;
      }
      if (uMin >= c) {
        return false;
      }
      return std::nullopt;
    case IntPred::LeU:
      if (uMax <= c) {
        return true;
      }
      if (uMin > c) {
        return false;
      }
      return std::nullopt;
    case IntPred::GtU:
      if (uMin > c) {
        return true;
      }
      if (uMax <= c) {
        return false;
      }
      return std::nullopt;
    case IntPred::GeU:
      if (uMin >= c) {
        return true;
      }
      if (uMax < c) {
        return false;
      }
      return std::nullopt;
    }
    return std::nullopt;
  }
};

struct RelFact {
  SsaValueId lhs = SsaNoValue;
  SsaValueId rhs = SsaNoValue;
  IntPred pred = IntPred::Eq;
};

struct BoundUndo {
  SsaValueId value = SsaNoValue;
  bool hadPrevious = false;
  IntBound previous;
};

struct TruthUndo {
  SsaValueId value = SsaNoValue;
  bool hadPrevious = false;
  bool previous = false;
};

struct ScopeMark {
  size_t boundTrailSize = 0;
  size_t truthTrailSize = 0;
  size_t relTrailSize = 0;
};

class ScopedFacts {
public:
  ScopeMark mark() const {
    return {boundTrail_.size(), truthTrail_.size(), relFacts_.size()};
  }

  void restore(const ScopeMark &m) {
    while (relFacts_.size() > m.relTrailSize) {
      relFacts_.pop_back();
    }
    while (truthTrail_.size() > m.truthTrailSize) {
      const TruthUndo entry = truthTrail_.back();
      truthTrail_.pop_back();
      if (entry.hadPrevious) {
        truth_[entry.value] = entry.previous;
      } else {
        truth_.erase(entry.value);
      }
    }
    while (boundTrail_.size() > m.boundTrailSize) {
      const BoundUndo entry = boundTrail_.back();
      boundTrail_.pop_back();
      if (entry.hadPrevious) {
        bounds_[entry.value] = entry.previous;
      } else {
        bounds_.erase(entry.value);
      }
    }
  }

  size_t totalFacts() const {
    return boundTrail_.size() + truthTrail_.size() + relFacts_.size();
  }

  void addTruth(SsaValueId value, bool isNonZero) {
    if (value == SsaNoValue || totalFacts() >= MaxCvpFacts) {
      return;
    }
    const auto it = truth_.find(value);
    if (it != truth_.end()) {
      if (it->second == isNonZero) {
        return;
      }
      truthTrail_.push_back({value, true, it->second});
      it->second = isNonZero;
    } else {
      truthTrail_.push_back({value, false, false});
      truth_.emplace(value, isNonZero);
    }
  }

  void addBound(SsaValueId value, IntPred pred, uint64_t c) {
    if (value == SsaNoValue || totalFacts() >= MaxCvpFacts) {
      return;
    }
    const auto it = bounds_.find(value);
    IntBound next;
    if (it != bounds_.end()) {
      next = it->second;
      boundTrail_.push_back({value, true, it->second});
      next.apply(pred, c);
      it->second = next;
    } else {
      next.apply(pred, c);
      boundTrail_.push_back({value, false, {}});
      bounds_.emplace(value, next);
    }
  }

  void addRel(SsaValueId lhs, SsaValueId rhs, IntPred pred) {
    if (lhs == SsaNoValue || rhs == SsaNoValue || totalFacts() >= MaxCvpFacts) {
      return;
    }
    if (lhs > rhs) {
      std::swap(lhs, rhs);
      pred = swapIntPred(pred);
    }
    relFacts_.push_back({lhs, rhs, pred});
  }

  std::optional<bool> queryTruth(SsaValueId value) const {
    const auto it = truth_.find(value);
    if (it != truth_.end()) {
      return it->second;
    }
    const auto bit = bounds_.find(value);
    if (bit != bounds_.end()) {
      return bit->second.query(IntPred::Ne, 0);
    }
    return std::nullopt;
  }

  std::optional<bool> queryBound(SsaValueId value, IntPred pred, uint64_t c) const {
    const auto it = bounds_.find(value);
    if (it == bounds_.end()) {
      return std::nullopt;
    }
    return it->second.query(pred, c);
  }

  std::optional<bool> queryRel(SsaValueId lhs, SsaValueId rhs, IntPred pred) const {
    if (lhs > rhs) {
      std::swap(lhs, rhs);
      pred = swapIntPred(pred);
    }
    for (auto it = relFacts_.rbegin(); it != relFacts_.rend(); ++it) {
      if (it->lhs == lhs && it->rhs == rhs) {
        if (const std::optional<bool> implied = predImplies(it->pred, pred)) {
          return implied;
        }
      }
    }
    return std::nullopt;
  }

private:
  std::unordered_map<SsaValueId, IntBound> bounds_;
  std::vector<BoundUndo> boundTrail_;
  std::unordered_map<SsaValueId, bool> truth_;
  std::vector<TruthUndo> truthTrail_;
  std::vector<RelFact> relFacts_;
};

std::vector<uint8_t> blocksWithExternallyUsedParams(const SsaFunction &function) {
  std::vector<uint8_t> used(function.blocks.size(), 0);
  const auto mark = [&](SsaBlockId readerBlock, SsaValueId value) {
    if (value == SsaNoValue || value >= function.values.size()) {
      return;
    }
    const SsaValue &def = function.values[value];
    if (def.isBlockParam && def.block != readerBlock && def.block < used.size()) {
      used[def.block] = 1;
    }
  };
  for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
    const SsaBlockId reader = static_cast<SsaBlockId>(blockId);
    const SsaBlock &block = function.blocks[blockId];
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        mark(reader, operand);
      }
    }
    mark(reader, block.terminator.value);
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      for (const SsaValueId arg : edge->args) {
        mark(reader, arg);
      }
    }
  }
  return used;
}

std::vector<SsaValueId> throughParameters(const std::vector<SsaValueId> &args,
                                          const std::vector<SsaValueId> &params,
                                          const std::vector<SsaValueId> &entering) {
  std::vector<SsaValueId> mapped;
  mapped.reserve(args.size());
  for (const SsaValueId arg : args) {
    SsaValueId value = arg;
    for (size_t index = 0; index < params.size() && index < entering.size(); ++index) {
      if (params[index] == arg) {
        value = entering[index];
        break;
      }
    }
    mapped.push_back(value);
  }
  return mapped;
}

SsaValueId mapThroughParameters(SsaValueId value,
                                const std::vector<SsaValueId> &params,
                                const std::vector<SsaValueId> &entering) {
  for (size_t index = 0; index < params.size() && index < entering.size(); ++index) {
    if (params[index] == value) {
      return entering[index];
    }
  }
  return value;
}

std::vector<uint32_t> countValueUses(const SsaFunction &function) {
  std::vector<uint32_t> uses(function.values.size(), 0);
  const auto add = [&](SsaValueId value) {
    if (value != SsaNoValue && value < uses.size()) {
      ++uses[value];
    }
  };
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        add(operand);
      }
    }
    add(block.terminator.value);
    for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
      for (const SsaValueId arg : edge->args) {
        add(arg);
      }
    }
  }
  return uses;
}

struct PendingThread {
  SsaBlockId block = SsaNoBlock;
  bool isTrueEdge = true;
  SsaBlockId target = SsaNoBlock;
  std::vector<SsaValueId> args;
};

class CvpRunner {
public:
  explicit CvpRunner(SsaFunction &function)
      : function_(function), editor_(function), dominators_(computeSsaDominators(function)),
        paramUsedExternally_(blocksWithExternallyUsedParams(function)),
        valueUses_(countValueUses(function)) {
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
    if (function_.blocks.empty() || function_.blocks.size() > MaxCvpBlocks) {
      changed = false;
      return true;
    }

    visitBlock(0, SsaNoBlock);

    // Apply deferred single-hop jump-threading rewrites after the dominator walk completes so
    // predCount_ and dominators_ stayed invariant throughout scoped fact propagation.
    for (PendingThread &thread : pendingThreads_) {
      SsaTerminator &term = function_.blocks[thread.block].terminator;
      SsaBranchTarget &edge = thread.isTrueEdge ? term.onTrue : term.onFalse;
      edge.block = thread.target;
      edge.args = std::move(thread.args);
      editor_.markChanged();
    }

    if (!deadSeeds_.empty()) {
      ssaRemoveUnread(editor_, &deadSeeds_);
    }

    changed = editor_.changed();
    if (!changed) {
      return true;
    }
    if (!editor_.apply(error)) {
      return false;
    }
    if (ssaRemoveUnreachableBlocks(function_)) {
      SsaEditor cleanup(function_);
      cleanup.markChanged();
      return cleanup.apply(error);
    }
    return true;
  }

private:
  const SsaInstruction *safeDefinition(SsaValueId value, bool throughCasts) const {
    if (value == SsaNoValue || editor_.pending(value) || value >= function_.values.size()) {
      return nullptr;
    }
    return ssaDefinition(function_, value, throughCasts);
  }

  SsaValueId unwrapValue(SsaValueId value) const {
    value = editor_.resolve(value);
    for (size_t depth = 0; depth < 32 && value != SsaNoValue && value < function_.values.size();
         ++depth) {
      if (editor_.pending(value)) {
        break;
      }
      const SsaInstruction *def = safeDefinition(value, false);
      if (def != nullptr && def->kind == SsaInstructionKind::Cast && def->operands.size() == 1) {
        value = editor_.resolve(def->operands[0]);
        continue;
      }
      if (trackLocals_) {
        const auto aliasIt = localValueAlias_.find(value);
        if (aliasIt != localValueAlias_.end() && aliasIt->second != value) {
          value = editor_.resolve(aliasIt->second);
          continue;
        }
      }
      break;
    }
    return value;
  }

  bool intConstantSlot(SsaValueId value, uint64_t &slot) const {
    if (editor_.pending(value)) {
      const auto it = pendingConstants_.find(value);
      if (it != pendingConstants_.end()) {
        slot = it->second;
        return true;
      }
      return false;
    }
    const SsaInstruction *def = safeDefinition(value, true);
    if (def == nullptr || def->kind != SsaInstructionKind::Op) {
      return false;
    }
    if (def->op != IrOpcode::PushI32 && def->op != IrOpcode::PushI64) {
      return false;
    }
    return ssaConstantSlot(*def, slot);
  }

  std::optional<bool> queryIntPred(IntPred pred, SsaValueId rawLhs, SsaValueId rawRhs) const {
    const SsaValueId lhs = unwrapValue(rawLhs);
    const SsaValueId rhs = unwrapValue(rawRhs);
    if (lhs == SsaNoValue || rhs == SsaNoValue) {
      return std::nullopt;
    }

    uint64_t lhsConst = 0;
    uint64_t rhsConst = 0;
    const bool lhsIsConst = intConstantSlot(lhs, lhsConst);
    const bool rhsIsConst = intConstantSlot(rhs, rhsConst);
    if (lhsIsConst && rhsIsConst) {
      return evalIntPred(pred, lhsConst, rhsConst);
    }
    if (lhs == rhs) {
      return evalIntPred(pred, 0, 0);
    }
    if (rhsIsConst) {
      return facts_.queryBound(lhs, pred, rhsConst);
    }
    if (lhsIsConst) {
      return facts_.queryBound(rhs, swapIntPred(pred), lhsConst);
    }
    return facts_.queryRel(lhs, rhs, pred);
  }

  std::optional<bool> queryConditionTruth(SsaValueId rawCond) const {
    const SsaValueId cond = unwrapValue(rawCond);
    if (cond == SsaNoValue) {
      return std::nullopt;
    }
    uint64_t constSlot = 0;
    if (intConstantSlot(cond, constSlot)) {
      return constSlot != 0;
    }
    if (const std::optional<bool> direct = facts_.queryTruth(cond)) {
      return direct;
    }
    const SsaInstruction *def = safeDefinition(cond, false);
    if (def != nullptr && def->kind == SsaInstructionKind::Op && def->operands.size() == 2) {
      IntPred pred = IntPred::Eq;
      if (decodeIntComparison(def->op, pred)) {
        return queryIntPred(pred, def->operands[0], def->operands[1]);
      }
    }
    return std::nullopt;
  }

  void pushBranchFacts(SsaValueId rawCond, bool branchTaken) {
    const SsaValueId cond = unwrapValue(rawCond);
    if (cond == SsaNoValue) {
      return;
    }
    facts_.addTruth(cond, branchTaken);
    if (branchTaken) {
      facts_.addBound(cond, IntPred::Ne, 0);
    } else {
      facts_.addBound(cond, IntPred::Eq, 0);
    }

    const SsaInstruction *def = safeDefinition(cond, false);
    if (def == nullptr || def->kind != SsaInstructionKind::Op || def->operands.size() != 2) {
      return;
    }
    IntPred pred = IntPred::Eq;
    if (!decodeIntComparison(def->op, pred)) {
      return;
    }
    if (!branchTaken) {
      pred = invertIntPred(pred);
    }
    const SsaValueId lhs = unwrapValue(def->operands[0]);
    const SsaValueId rhs = unwrapValue(def->operands[1]);
    uint64_t lhsConst = 0;
    uint64_t rhsConst = 0;
    const bool lhsIsConst = intConstantSlot(lhs, lhsConst);
    const bool rhsIsConst = intConstantSlot(rhs, rhsConst);
    if (!lhsIsConst && rhsIsConst) {
      facts_.addBound(lhs, pred, rhsConst);
      if (pred == IntPred::Eq && rhsConst == 0) {
        facts_.addTruth(lhs, false);
      } else if (pred == IntPred::Ne && rhsConst == 0) {
        facts_.addTruth(lhs, true);
      }
    } else if (lhsIsConst && !rhsIsConst) {
      const IntPred swapped = swapIntPred(pred);
      facts_.addBound(rhs, swapped, lhsConst);
      if (swapped == IntPred::Eq && lhsConst == 0) {
        facts_.addTruth(rhs, false);
      } else if (swapped == IntPred::Ne && lhsConst == 0) {
        facts_.addTruth(rhs, true);
      }
    } else if (!lhsIsConst && !rhsIsConst) {
      facts_.addRel(lhs, rhs, pred);
    }
  }

  void tryThreadEdge(SsaBlockId sourceBlockId, bool isTrueEdge, const SsaBranchTarget &edge) {
    const SsaBlockId midId = edge.block;
    if (midId == 0 || midId == sourceBlockId || midId >= function_.blocks.size() ||
        paramUsedExternally_[midId] != 0) {
      return;
    }
    const SsaBlock &mid = function_.blocks[midId];
    if (mid.terminator.kind != SsaTerminatorKind::CondBr) {
      return;
    }

    std::optional<bool> outcome;
    if (mid.instructions.empty()) {
      // Case 1: Empty block ending in CondBr over one of its block parameters.
      for (size_t i = 0; i < mid.params.size() && i < edge.args.size(); ++i) {
        if (mid.params[i] == mid.terminator.value) {
          outcome = queryConditionTruth(edge.args[i]);
          break;
        }
      }
    } else if (mid.instructions.size() == 1) {
      // Case 2: Single integer Cmp* testing block params/constants, used only by CondBr.
      const SsaInstruction &cmp = mid.instructions[0];
      IntPred pred = IntPred::Eq;
      if (cmp.kind == SsaInstructionKind::Op && cmp.result != SsaNoValue &&
          cmp.result == mid.terminator.value && cmp.operands.size() == 2 &&
          cmp.result < valueUses_.size() && valueUses_[cmp.result] == 1 &&
          decodeIntComparison(cmp.op, pred)) {
        const SsaValueId lhs = mapThroughParameters(cmp.operands[0], mid.params, edge.args);
        const SsaValueId rhs = mapThroughParameters(cmp.operands[1], mid.params, edge.args);
        // Only thread if operands are not still referencing mid's own params (e.g. truncated args).
        bool safe = true;
        for (const SsaValueId p : mid.params) {
          if (lhs == p || rhs == p) {
            safe = false;
            break;
          }
        }
        if (safe) {
          outcome = queryIntPred(pred, lhs, rhs);
        }
      }
    }

    if (!outcome.has_value()) {
      return;
    }
    const SsaBranchTarget &chosen = *outcome ? mid.terminator.onTrue : mid.terminator.onFalse;
    if (chosen.block == midId) {
      return;
    }
    std::vector<SsaValueId> nextArgs = throughParameters(chosen.args, mid.params, edge.args);
    pendingThreads_.push_back({sourceBlockId, isTrueEdge, chosen.block, std::move(nextArgs)});
  }

  void foldBlockInstructions(SsaBlockId blockId) {
    const SsaBlock &block = function_.blocks[blockId];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      const SsaInstruction &inst = block.instructions[i];
      if (trackLocals_) {
        if (ssaWritesLocal(inst)) {
          const uint64_t slot = inst.imm;
          const auto it = activeLocalSlot_.find(slot);
          if (it != activeLocalSlot_.end()) {
            localUndo_.push_back({slot, true, it->second});
            activeLocalSlot_.erase(it);
          }
          continue;
        }
        if (ssaIsLocalLoad(inst)) {
          if (inst.result != SsaNoValue) {
            const uint64_t slot = inst.imm;
            const auto it = activeLocalSlot_.find(slot);
            if (it != activeLocalSlot_.end()) {
              localValueAlias_[inst.result] = it->second;
            } else {
              localUndo_.push_back({slot, false, SsaNoValue});
              activeLocalSlot_.emplace(slot, inst.result);
            }
          }
          continue;
        }
      }
      if (inst.kind != SsaInstructionKind::Op || inst.result == SsaNoValue ||
          inst.operands.size() != 2) {
        continue;
      }
      IntPred pred = IntPred::Eq;
      if (!decodeIntComparison(inst.op, pred)) {
        continue;
      }
      const std::optional<bool> implied = queryIntPred(pred, inst.operands[0], inst.operands[1]);
      if (!implied.has_value()) {
        continue;
      }
      const SsaType resultType = function_.values[inst.result].type;
      const IrOpcode pushOp = resultType == SsaType::I64 ? IrOpcode::PushI64 : IrOpcode::PushI32;
      const SsaType naturalType = resultType == SsaType::I64 ? SsaType::I64 : SsaType::I32;
      const uint64_t constValue = *implied ? 1u : 0u;
      const SsaValueId pushed = editor_.newValue(naturalType);
      pendingConstants_[pushed] = constValue;
      SsaInstruction push;
      push.kind = SsaInstructionKind::Op;
      push.op = pushOp;
      push.imm = constValue;
      push.debugId = inst.debugId;
      push.result = pushed;
      editor_.insertBefore(blockId, i, std::move(push));
      SsaValueId replacement = pushed;
      if (resultType != naturalType) {
        replacement = editor_.newValue(resultType);
        pendingConstants_[replacement] = constValue;
        SsaInstruction cast;
        cast.kind = SsaInstructionKind::Cast;
        cast.debugId = inst.debugId;
        cast.operands = {pushed};
        cast.result = replacement;
        editor_.insertBefore(blockId, i, std::move(cast));
      }
      editor_.replace(inst.result, replacement);
      editor_.erase(blockId, i);
      for (const SsaValueId operand : inst.operands) {
        deadSeeds_.push_back(operand);
      }
    }
  }

  void visitBlock(SsaBlockId blockId, SsaBlockId parentDom) {
    const bool inheritLocals =
        blockId == 0 || (predCount_[blockId] == 1 && singlePred_[blockId] == parentDom);
    std::unordered_map<uint64_t, SsaValueId> savedLocals;
    std::vector<LocalUndo> savedLocalUndo;
    size_t localMark = 0;
    if (trackLocals_) {
      if (inheritLocals) {
        localMark = localUndo_.size();
      } else {
        savedLocals = std::move(activeLocalSlot_);
        savedLocalUndo = std::move(localUndo_);
        activeLocalSlot_.clear();
        localUndo_.clear();
      }
    }

    foldBlockInstructions(blockId);

    SsaTerminator &term = function_.blocks[blockId].terminator;
    if (term.kind == SsaTerminatorKind::CondBr) {
      if (const std::optional<bool> known = queryConditionTruth(term.value)) {
        deadSeeds_.push_back(term.value);
        SsaBranchTarget taken = *known ? std::move(term.onTrue) : std::move(term.onFalse);
        term.kind = SsaTerminatorKind::Br;
        term.value = SsaNoValue;
        term.onTrue = std::move(taken);
        term.onFalse = {};
        editor_.markChanged();
      }
    }

    // Check single-hop jump threading on outgoing edges.
    if (term.kind == SsaTerminatorKind::Br) {
      tryThreadEdge(blockId, true, term.onTrue);
    } else if (term.kind == SsaTerminatorKind::CondBr) {
      {
        const ScopeMark edgeMark = facts_.mark();
        pushBranchFacts(term.value, true);
        tryThreadEdge(blockId, true, term.onTrue);
        facts_.restore(edgeMark);
      }
      {
        const ScopeMark edgeMark = facts_.mark();
        pushBranchFacts(term.value, false);
        tryThreadEdge(blockId, false, term.onFalse);
        facts_.restore(edgeMark);
      }
    }

    const bool canPushBranch =
        term.kind == SsaTerminatorKind::CondBr && term.onTrue.block != term.onFalse.block;
    const SsaBlockId trueSucc = canPushBranch ? term.onTrue.block : SsaNoBlock;
    const SsaBlockId falseSucc = canPushBranch ? term.onFalse.block : SsaNoBlock;
    const SsaValueId branchCond = canPushBranch ? term.value : SsaNoValue;

    for (const SsaBlockId child : domChildren_[blockId]) {
      const bool dominatedByTrue = canPushBranch && trueSucc < predCount_.size() &&
                                   predCount_[trueSucc] == 1 && singlePred_[trueSucc] == blockId &&
                                   dominators_.dominates(trueSucc, child);
      const bool dominatedByFalse = !dominatedByTrue && canPushBranch &&
                                    falseSucc < predCount_.size() && predCount_[falseSucc] == 1 &&
                                    singlePred_[falseSucc] == blockId &&
                                    dominators_.dominates(falseSucc, child);
      if (dominatedByTrue || dominatedByFalse) {
        const ScopeMark childMark = facts_.mark();
        pushBranchFacts(branchCond, dominatedByTrue);
        visitBlock(child, blockId);
        facts_.restore(childMark);
      } else {
        visitBlock(child, blockId);
      }
    }

    if (trackLocals_) {
      if (inheritLocals) {
        while (localUndo_.size() > localMark) {
          const LocalUndo entry = localUndo_.back();
          localUndo_.pop_back();
          if (entry.hadPrevious) {
            activeLocalSlot_[entry.slot] = entry.previous;
          } else {
            activeLocalSlot_.erase(entry.slot);
          }
        }
      } else {
        activeLocalSlot_ = std::move(savedLocals);
        localUndo_ = std::move(savedLocalUndo);
      }
    }
  }

  struct LocalUndo {
    uint64_t slot = 0;
    bool hadPrevious = false;
    SsaValueId previous = SsaNoValue;
  };

  SsaFunction &function_;
  SsaEditor editor_;
  SsaDominators dominators_;
  bool trackLocals_ = false;
  std::vector<uint8_t> paramUsedExternally_;
  std::vector<uint32_t> valueUses_;
  std::vector<std::vector<SsaBlockId>> domChildren_;
  std::vector<uint32_t> predCount_;
  std::vector<SsaBlockId> singlePred_;
  std::unordered_map<uint64_t, SsaValueId> activeLocalSlot_;
  std::vector<LocalUndo> localUndo_;
  std::unordered_map<SsaValueId, SsaValueId> localValueAlias_;
  std::unordered_map<SsaValueId, uint64_t> pendingConstants_;
  ScopedFacts facts_;
  std::vector<PendingThread> pendingThreads_;
  std::vector<SsaValueId> deadSeeds_;
};

} // namespace

bool runCvpSsa(SsaFunction &function,
               const SsaModule &,
               const IrPassContext &,
               bool &changed,
               std::string &error) {
  CvpRunner runner(function);
  return runner.run(changed, error);
}

} // namespace primec::ir_opt
