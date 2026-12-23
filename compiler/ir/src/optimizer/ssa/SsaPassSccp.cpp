#include "SsaPasses.h"

#include "../IrFoldedPush.h"
#include "SsaEditor.h"
#include "SsaLocals.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrPureSemantics.h"

#include <cstdint>
#include <vector>

namespace primec::ir_opt {
namespace {

// Functions whose block count times local count exceeds this skip local-slot tracking while still
// propagating SSA values and folding constant branches.
constexpr size_t MaxStateCells = 8u * 1024u * 1024u;

SsaType pushResultType(IrOpcode pushOp) {
  switch (pushOp) {
  case IrOpcode::PushI32:
    return SsaType::I32;
  case IrOpcode::PushI64:
    return SsaType::I64;
  case IrOpcode::PushF32:
    return SsaType::F32;
  default:
    return SsaType::F64;
  }
}

enum class LatticeKind : uint8_t {
  Top = 0,
  Constant,
  Overdefined,
};

struct LatticeValue {
  LatticeKind kind = LatticeKind::Top;
  IrOpcode pushOp = IrOpcode::PushI64;
  uint64_t imm = 0;

  static LatticeValue top() {
    return {};
  }
  static LatticeValue overdefined() {
    LatticeValue v;
    v.kind = LatticeKind::Overdefined;
    return v;
  }
  static LatticeValue constant(IrOpcode op, uint64_t slot) {
    LatticeValue v;
    v.kind = LatticeKind::Constant;
    v.pushOp = op;
    v.imm = slot;
    return v;
  }
  bool isTop() const {
    return kind == LatticeKind::Top;
  }
  bool isConstant() const {
    return kind == LatticeKind::Constant;
  }
  bool isOverdefined() const {
    return kind == LatticeKind::Overdefined;
  }
  bool operator==(const LatticeValue &other) const {
    if (kind != other.kind) {
      return false;
    }
    if (kind != LatticeKind::Constant) {
      return true;
    }
    return pushOp == other.pushOp && imm == other.imm;
  }
  bool operator!=(const LatticeValue &other) const {
    return !(*this == other);
  }
};

LatticeValue meet(const LatticeValue &a, const LatticeValue &b) {
  if (a.isTop()) {
    return b;
  }
  if (b.isTop()) {
    return a;
  }
  if (a.isConstant() && b.isConstant() && a.pushOp == b.pushOp && a.imm == b.imm) {
    return a;
  }
  return LatticeValue::overdefined();
}

bool meetInto(LatticeValue &target, const LatticeValue &incoming) {
  const LatticeValue joined = meet(target, incoming);
  if (joined == target) {
    return false;
  }
  target = joined;
  return true;
}

bool meetLocalsInto(std::vector<LatticeValue> &target, const std::vector<LatticeValue> &incoming) {
  bool changed = false;
  for (size_t i = 0; i < target.size(); ++i) {
    changed |= meetInto(target[i], incoming[i]);
  }
  return changed;
}

bool isBranchConstant(const LatticeValue &val) {
  return val.isConstant() && (val.pushOp == IrOpcode::PushI32 || val.pushOp == IrOpcode::PushI64);
}

struct UseSite {
  SsaBlockId block = 0;
  // index == UINT32_MAX denotes the block terminator.
  uint32_t index = 0;
};

constexpr uint32_t TerminatorIndex = 0xFFFFFFFFu;

class SccpSolver {
public:
  explicit SccpSolver(SsaFunction &function)
      : function_(function), valueLattice_(function.values.size(), LatticeValue::top()),
        blockExecutable_(function.blocks.size(), false), edgeExecutable_(function.blocks.size()),
        blockQueued_(function.blocks.size(), false), users_(function.values.size()) {
    const IrLocalEscapeInfo escape = ssaLocalEscape(function);
    const size_t blockCount = function.blocks.size();
    if (blockCount > 0 && escape.localCount > 0 && escape.pinnedSlots.empty() &&
        blockCount * escape.localCount <= MaxStateCells) {
      trackLocals_ = true;
      localCount_ = escape.localCount;
      localIn_.assign(blockCount, std::vector<LatticeValue>(localCount_, LatticeValue::top()));
      // Entry block starts with all locals conservatively Overdefined (no assumptions about
      // uninitialized slots or parameters).
      localIn_[0].assign(localCount_, LatticeValue::overdefined());
    }

    for (size_t b = 0; b < blockCount; ++b) {
      const SsaBlock &block = function.blocks[b];
      edgeExecutable_[b][0] = false;
      edgeExecutable_[b][1] = false;
      for (size_t i = 0; i < block.instructions.size(); ++i) {
        const SsaInstruction &inst = block.instructions[i];
        for (const SsaValueId operand : inst.operands) {
          users_[operand].push_back({static_cast<SsaBlockId>(b), static_cast<uint32_t>(i)});
        }
      }
      const SsaTerminator &term = block.terminator;
      if (term.value != SsaNoValue) {
        users_[term.value].push_back({static_cast<SsaBlockId>(b), TerminatorIndex});
      }
      for (const SsaBranchTarget *edge : {&term.onTrue, &term.onFalse}) {
        for (const SsaValueId arg : edge->args) {
          users_[arg].push_back({static_cast<SsaBlockId>(b), TerminatorIndex});
        }
      }
    }
  }

  void solve();
  bool rewrite(bool &changed, std::string &error);

private:
  void enqueueBlock(SsaBlockId block);
  void enqueueValueUsers(SsaValueId value);
  bool updateValue(SsaValueId value, const LatticeValue &incoming);
  void markEdgeExecutable(SsaBlockId from,
                          size_t edgeSlot,
                          const SsaBranchTarget &target,
                          const std::vector<LatticeValue> *localOut);
  void visitBlock(SsaBlockId blockId);
  void visitInstruction(SsaBlockId blockId, size_t index, std::vector<LatticeValue> *localState);
  LatticeValue evalInstruction(const SsaInstruction &inst,
                               const std::vector<LatticeValue> *localState) const;
  void visitTerminator(SsaBlockId blockId, const std::vector<LatticeValue> *localOut);

  SsaFunction &function_;
  bool trackLocals_ = false;
  size_t localCount_ = 0;
  std::vector<LatticeValue> valueLattice_;
  std::vector<bool> blockExecutable_;
  std::vector<std::array<bool, 2>> edgeExecutable_;
  std::vector<std::vector<LatticeValue>> localIn_;
  std::vector<SsaBlockId> blockWorklist_;
  std::vector<bool> blockQueued_;
  std::vector<SsaValueId> ssaWorklist_;
  std::vector<std::vector<UseSite>> users_;
};

void SccpSolver::enqueueBlock(SsaBlockId block) {
  if (!blockQueued_[block]) {
    blockQueued_[block] = true;
    blockWorklist_.push_back(block);
  }
}

void SccpSolver::enqueueValueUsers(SsaValueId value) {
  ssaWorklist_.push_back(value);
}

bool SccpSolver::updateValue(SsaValueId value, const LatticeValue &incoming) {
  if (meetInto(valueLattice_[value], incoming)) {
    enqueueValueUsers(value);
    return true;
  }
  return false;
}

void SccpSolver::markEdgeExecutable(SsaBlockId from,
                                    size_t edgeSlot,
                                    const SsaBranchTarget &target,
                                    const std::vector<LatticeValue> *localOut) {
  const bool wasEdgeExec = edgeExecutable_[from][edgeSlot];
  edgeExecutable_[from][edgeSlot] = true;

  const SsaBlockId dest = target.block;
  const bool wasBlockExec = blockExecutable_[dest];
  blockExecutable_[dest] = true;

  bool needsVisit = !wasBlockExec;
  if (trackLocals_ && localOut != nullptr) {
    needsVisit |= meetLocalsInto(localIn_[dest], *localOut);
  }

  const SsaBlock &destBlock = function_.blocks[dest];
  for (size_t i = 0; i < destBlock.params.size() && i < target.args.size(); ++i) {
    updateValue(destBlock.params[i], valueLattice_[target.args[i]]);
  }

  if (needsVisit || !wasEdgeExec) {
    enqueueBlock(dest);
  }
}

LatticeValue SccpSolver::evalInstruction(const SsaInstruction &inst,
                                         const std::vector<LatticeValue> *localState) const {
  if (inst.kind == SsaInstructionKind::Cast) {
    if (inst.operands.empty()) {
      return LatticeValue::overdefined();
    }
    return valueLattice_[inst.operands[0]];
  }

  // Constant push (never string literals).
  uint64_t slot = 0;
  if (ssaConstantSlot(inst, slot)) {
    return LatticeValue::constant(inst.op, slot);
  }
  if (inst.isStringLiteral) {
    return LatticeValue::overdefined();
  }

  // Local load: consult the local-slot lattice when tracked.
  if (ssaIsLocalLoad(inst)) {
    if (trackLocals_ && localState != nullptr && static_cast<size_t>(inst.imm) < localCount_) {
      return (*localState)[static_cast<size_t>(inst.imm)];
    }
    return LatticeValue::overdefined();
  }

  // FMA (3-operand pure op).
  if (isIrFmaOpcode(inst.op)) {
    if (inst.operands.size() != 3) {
      return LatticeValue::overdefined();
    }
    const LatticeValue &a = valueLattice_[inst.operands[0]];
    const LatticeValue &b = valueLattice_[inst.operands[1]];
    const LatticeValue &c = valueLattice_[inst.operands[2]];
    if (a.isOverdefined() || b.isOverdefined() || c.isOverdefined()) {
      return LatticeValue::overdefined();
    }
    if (a.isTop() || b.isTop() || c.isTop()) {
      return LatticeValue::top();
    }
    const uint64_t result = evalFmaOpcode(inst.op, a.imm, b.imm, c.imm);
    IrOpcode pushOp = IrOpcode::PushF64;
    uint64_t imm = 0;
    if (!foldedPush(inst.op, result, pushOp, imm)) {
      return LatticeValue::overdefined();
    }
    return LatticeValue::constant(pushOp, imm);
  }

  // 1- and 2-operand pure ops.
  const int arity = irPureOpcodeArity(inst.op);
  if (arity == 0 || inst.operands.size() != static_cast<size_t>(arity)) {
    return LatticeValue::overdefined();
  }

  const LatticeValue &lhs = valueLattice_[inst.operands[0]];
  if (arity == 1) {
    if (lhs.isOverdefined()) {
      return LatticeValue::overdefined();
    }
    if (lhs.isTop()) {
      return LatticeValue::top();
    }
    uint64_t result = 0;
    if (!irPureEvalIsPortable(inst.op, lhs.imm, lhs.imm) ||
        evalPureOpcode(inst.op, lhs.imm, lhs.imm, result) != IrPureEval::Ok) {
      return LatticeValue::overdefined();
    }
    IrOpcode pushOp = IrOpcode::PushI64;
    uint64_t imm = 0;
    if (!foldedPush(inst.op, result, pushOp, imm)) {
      return LatticeValue::overdefined();
    }
    return LatticeValue::constant(pushOp, imm);
  }

  const LatticeValue &rhs = valueLattice_[inst.operands[1]];
  if (lhs.isOverdefined() || rhs.isOverdefined()) {
    return LatticeValue::overdefined();
  }
  if (lhs.isTop() || rhs.isTop()) {
    return LatticeValue::top();
  }
  uint64_t result = 0;
  if (!irPureEvalIsPortable(inst.op, lhs.imm, rhs.imm) ||
      evalPureOpcode(inst.op, lhs.imm, rhs.imm, result) != IrPureEval::Ok) {
    return LatticeValue::overdefined();
  }
  IrOpcode pushOp = IrOpcode::PushI64;
  uint64_t imm = 0;
  if (!foldedPush(inst.op, result, pushOp, imm)) {
    return LatticeValue::overdefined();
  }
  return LatticeValue::constant(pushOp, imm);
}

void SccpSolver::visitInstruction(SsaBlockId blockId,
                                  size_t index,
                                  std::vector<LatticeValue> *localState) {
  const SsaInstruction &inst = function_.blocks[blockId].instructions[index];
  if (trackLocals_ && localState != nullptr && inst.kind == SsaInstructionKind::Op) {
    const size_t slot = static_cast<size_t>(inst.imm);
    if (slot < localCount_) {
      if (inst.op == IrOpcode::StoreLocal && !inst.operands.empty()) {
        (*localState)[slot] = valueLattice_[inst.operands[0]];
      } else if (inst.op == IrOpcode::FileReadByte) {
        (*localState)[slot] = LatticeValue::overdefined();
      }
    }
  }
  if (inst.result != SsaNoValue) {
    updateValue(inst.result, evalInstruction(inst, localState));
  }
}

void SccpSolver::visitTerminator(SsaBlockId blockId, const std::vector<LatticeValue> *localOut) {
  const SsaTerminator &term = function_.blocks[blockId].terminator;
  if (term.kind == SsaTerminatorKind::Br) {
    markEdgeExecutable(blockId, 0, term.onTrue, localOut);
  } else if (term.kind == SsaTerminatorKind::CondBr) {
    const LatticeValue &cond = valueLattice_[term.value];
    if (isBranchConstant(cond)) {
      if (cond.imm != 0) {
        markEdgeExecutable(blockId, 0, term.onTrue, localOut);
      } else {
        markEdgeExecutable(blockId, 1, term.onFalse, localOut);
      }
    } else if (cond.isOverdefined()) {
      markEdgeExecutable(blockId, 0, term.onTrue, localOut);
      markEdgeExecutable(blockId, 1, term.onFalse, localOut);
    }
  }
}

void SccpSolver::visitBlock(SsaBlockId blockId) {
  if (!blockExecutable_[blockId]) {
    return;
  }
  const SsaBlock &block = function_.blocks[blockId];
  std::vector<LatticeValue> localState;
  std::vector<LatticeValue> *localPtr = nullptr;
  if (trackLocals_) {
    localState = localIn_[blockId];
    localPtr = &localState;
  }
  for (size_t i = 0; i < block.instructions.size(); ++i) {
    visitInstruction(blockId, i, localPtr);
  }
  visitTerminator(blockId, localPtr);
}

void SccpSolver::solve() {
  if (function_.blocks.empty()) {
    return;
  }
  blockExecutable_[0] = true;
  // Function entry parameters are unknown at runtime.
  for (const SsaValueId param : function_.blocks[0].params) {
    valueLattice_[param] = LatticeValue::overdefined();
  }
  enqueueBlock(0);

  while (!blockWorklist_.empty() || !ssaWorklist_.empty()) {
    while (!blockWorklist_.empty()) {
      const SsaBlockId blockId = blockWorklist_.back();
      blockWorklist_.pop_back();
      blockQueued_[blockId] = false;
      visitBlock(blockId);
    }
    while (!ssaWorklist_.empty()) {
      const SsaValueId value = ssaWorklist_.back();
      ssaWorklist_.pop_back();
      for (const UseSite &use : users_[value]) {
        if (!blockExecutable_[use.block]) {
          continue;
        }
        if (use.index == TerminatorIndex) {
          if (trackLocals_) {
            enqueueBlock(use.block);
          } else {
            visitTerminator(use.block, nullptr);
          }
          continue;
        }
        const SsaInstruction &inst = function_.blocks[use.block].instructions[use.index];
        if (trackLocals_ && (inst.op == IrOpcode::StoreLocal || ssaIsLocalLoad(inst))) {
          enqueueBlock(use.block);
        } else if (inst.result != SsaNoValue) {
          updateValue(inst.result, evalInstruction(inst, nullptr));
        }
      }
    }
  }
}

bool removeUnusedBlockParams(SsaFunction &function) {
  bool removedAny = false;
  while (true) {
    std::vector<uint32_t> reads(function.values.size(), 0);
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &inst : block.instructions) {
        for (const SsaValueId op : inst.operands) {
          ++reads[op];
        }
      }
      for (const SsaValueId op : ssaTerminatorReads(block.terminator)) {
        ++reads[op];
      }
    }
    bool roundRemoved = false;
    for (size_t b = 1; b < function.blocks.size(); ++b) {
      SsaBlock &block = function.blocks[b];
      if (block.params.empty()) {
        continue;
      }
      std::vector<bool> keep(block.params.size(), true);
      std::vector<SsaValueId> keptParams;
      bool blockChanged = false;
      for (size_t i = 0; i < block.params.size(); ++i) {
        if (reads[block.params[i]] == 0) {
          keep[i] = false;
          blockChanged = true;
        } else {
          keptParams.push_back(block.params[i]);
        }
      }
      if (!blockChanged) {
        continue;
      }
      roundRemoved = true;
      removedAny = true;
      block.params = std::move(keptParams);
      for (SsaBlock &pred : function.blocks) {
        for (SsaBranchTarget *edge : {&pred.terminator.onTrue, &pred.terminator.onFalse}) {
          if (edge->block != b) {
            continue;
          }
          std::vector<SsaValueId> keptArgs;
          keptArgs.reserve(block.params.size());
          for (size_t i = 0; i < keep.size() && i < edge->args.size(); ++i) {
            if (keep[i]) {
              keptArgs.push_back(edge->args[i]);
            }
          }
          edge->args = std::move(keptArgs);
        }
      }
    }
    if (!roundRemoved) {
      break;
    }
  }
  return removedAny;
}

bool SccpSolver::rewrite(bool &changed, std::string &error) {
  changed = false;
  if (function_.blocks.empty()) {
    return true;
  }

  struct Insertion {
    SsaBlockId block = 0;
    size_t index = 0;
    SsaInstruction instruction;
  };
  std::vector<Insertion> insertions;
  std::vector<SsaValueId> seeds;
  SsaEditor editor(function_);

  // 1. Fold constant CondBr terminators to Br.
  for (size_t b = 0; b < function_.blocks.size(); ++b) {
    if (!blockExecutable_[b]) {
      continue;
    }
    SsaTerminator &term = function_.blocks[b].terminator;
    if (term.kind != SsaTerminatorKind::CondBr) {
      continue;
    }
    const LatticeValue &cond = valueLattice_[term.value];
    if (!isBranchConstant(cond)) {
      continue;
    }
    seeds.push_back(term.value);
    SsaBranchTarget taken = cond.imm != 0 ? std::move(term.onTrue) : std::move(term.onFalse);
    term.kind = SsaTerminatorKind::Br;
    term.value = SsaNoValue;
    term.onTrue = std::move(taken);
    term.onFalse = {};
    editor.markChanged();
  }

  // 2. Rewrite constant-valued LoadLocal and pure/FMA Op instructions to Push* (+ Cast if needed).
  for (size_t b = 0; b < function_.blocks.size(); ++b) {
    if (!blockExecutable_[b]) {
      continue;
    }
    SsaBlock &block = function_.blocks[b];
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      SsaInstruction &inst = block.instructions[i];
      if (inst.kind != SsaInstructionKind::Op || inst.result == SsaNoValue) {
        continue;
      }
      uint64_t dummy = 0;
      if (ssaConstantSlot(inst, dummy)) {
        continue;
      }
      const bool isLoad = ssaIsLocalLoad(inst);
      const bool isPure = isIrFmaOpcode(inst.op) || irPureOpcodeArity(inst.op) != 0;
      if (!isLoad && !isPure) {
        continue;
      }
      const LatticeValue &val = valueLattice_[inst.result];
      if (!val.isConstant()) {
        continue;
      }
      for (const SsaValueId operand : inst.operands) {
        seeds.push_back(operand);
      }
      const SsaType natural = pushResultType(val.pushOp);
      const SsaType targetType = function_.values[inst.result].type;
      SsaInstruction push;
      push.op = val.pushOp;
      push.imm = val.imm;
      push.debugId = inst.debugId;
      if (targetType == natural) {
        push.result = inst.result;
        inst = std::move(push);
      } else {
        const SsaValueId pushed = editor.newValue(natural);
        push.result = pushed;
        const SsaValueId result = inst.result;
        const uint32_t debugId = inst.debugId;
        inst = SsaInstruction{};
        inst.kind = SsaInstructionKind::Cast;
        inst.debugId = debugId;
        inst.operands = {pushed};
        inst.result = result;
        insertions.push_back({static_cast<SsaBlockId>(b), i, std::move(push)});
      }
      editor.markChanged();
    }
  }

  if (editor.changed()) {
    changed = true;
    ssaRemoveUnread(editor, &seeds);
    for (Insertion &insertion : insertions) {
      if (editor.erased(insertion.block, insertion.index)) {
        continue;
      }
      editor.insertBefore(insertion.block, insertion.index, std::move(insertion.instruction));
    }
    if (!editor.apply(error)) {
      return false;
    }
  }

  if (ssaRemoveUnreachableBlocks(function_)) {
    changed = true;
    SsaEditor cleanup(function_);
    cleanup.markChanged();
    if (!cleanup.apply(error)) {
      return false;
    }
  }

  if (removeUnusedBlockParams(function_)) {
    changed = true;
    SsaEditor cleanup(function_);
    cleanup.markChanged();
    ssaRemoveUnread(cleanup, nullptr);
    if (!cleanup.apply(error)) {
      return false;
    }
  }
  return true;
}

} // namespace

bool runSccpSsa(SsaFunction &function,
                const SsaModule &,
                const IrPassContext &,
                bool &changed,
                std::string &error) {
  changed = false;
  SccpSolver solver(function);
  solver.solve();
  return solver.rewrite(changed, error);
}

} // namespace primec::ir_opt
