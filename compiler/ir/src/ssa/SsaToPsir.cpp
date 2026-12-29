#include "primec/ir/ssa/SsaToPsir.h"

#include "SsaStackPlan.h"
#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <limits>
#include <optional>

namespace primec {
namespace {

bool isLocalOpcode(IrOpcode op) {
  return op == IrOpcode::LoadLocal || op == IrOpcode::StoreLocal ||
         op == IrOpcode::AddressOfLocal || op == IrOpcode::AddressOfLocalBytes ||
         op == IrOpcode::FileReadByte;
}

IrOpcode returnOpcode(SsaType type) {
  switch (type) {
  case SsaType::I32:
    return IrOpcode::ReturnI32;
  case SsaType::F32:
    return IrOpcode::ReturnF32;
  case SsaType::F64:
    return IrOpcode::ReturnF64;
  default:
    return IrOpcode::ReturnI64;
  }
}

class FunctionWriter {
public:
  FunctionWriter(const SsaFunction &ssa,
                 IrFunction &out,
                 const SsaToPsirOptions &options,
                 SsaPsirLayout *layout)
      : ssa_(ssa), out_(out), empty_(options.emptyStackBetweenBlocks),
        argumentsInLocals_(options.emptyStackBetweenBlocks && options.argumentsInLocals),
        layout_(layout) {
  }

  bool write(std::string &error);

private:
  struct Fixup {
    size_t instruction;
    SsaBlockId block; // SsaNoBlock: the end of the function
  };

  uint64_t slotOf(SsaValueId value) const {
    return fixedSlot_[value] >= 0 ? static_cast<uint64_t>(fixedSlot_[value])
                                  : slotBase_ + plan_.slot[value];
  }
  // Checks that the parameters of the entry block are read only by the stores of the prologue and gives them the
  // slots of their positions.
  bool bindArguments(std::string &error);
  // With `emptyStackBetweenBlocks`: gives the slot of a block parameter to the argument an unconditional branch passes
  // it when nothing reads the parameter any more, so the edge has nothing to copy.
  void coalesceEdgeArguments();
  // Coalesces cross-block LoadLocal(s) SSA values directly into slot s when s
  // is unescaped, type-consistent, and not overwritten across the value's live range.
  void coalesceLocalAliases();
  // Compacts unused local slot indices after emission (skipped when any
  // AddressOfLocal / AddressOfLocalBytes exists in the function).
  void compactDeadLocalSlots();
  void emit(IrOpcode op, uint64_t imm, uint32_t debugId, bool isStringLiteral = false);
  void emitRematerialized(SsaValueId value, uint32_t debugId);
  // Loads `operands` from index `kept` on: the leading ones are already on the operand stack.
  bool emitLoads(const std::vector<SsaValueId> &operands,
                 size_t kept,
                 uint32_t debugId,
                 std::string &error);
  // Leaves the result of an instruction where the plan puts it.
  void emitResult(SsaValueId value, uint32_t debugId);
  void emitJump(SsaBlockId target, uint32_t debugId);
  bool emitBlock(size_t orderIndex, std::string &error);
  bool emitTerminator(size_t orderIndex, std::string &error);
  bool emitEdgeArguments(const SsaBranchTarget &edge, uint32_t debugId, std::string &error);
  // Writes the parameter slots of the edge's target from its arguments (with `emptyStackBetweenBlocks`).
  bool emitEdgeCopy(const SsaBranchTarget &edge, uint32_t debugId, std::string &error);

  SsaBlockId nextBlock(size_t orderIndex) const {
    return orderIndex + 1 < plan_.order.size() ? plan_.order[orderIndex + 1] : SsaNoBlock;
  }

  const SsaFunction &ssa_;
  IrFunction &out_;
  SsaStackPlan plan_;
  uint64_t slotBase_ = 0;
  bool empty_ = false;
  bool argumentsInLocals_ = false;
  SsaPsirLayout *layout_ = nullptr;
  // Indexed by value id: the slot a value is bound to, -1 for the slots of the plan.
  std::vector<int64_t> fixedSlot_;
  std::vector<size_t> codeEnd_;
  std::vector<size_t> trueEdgeBegin_;
  std::vector<size_t> trueEdgeEnd_;
  std::vector<size_t> falseEdgeBegin_;
  std::vector<size_t> falseEdgeEnd_;
  std::vector<size_t> blockStart_;
  std::vector<Fixup> fixups_;
};

void FunctionWriter::emit(IrOpcode op, uint64_t imm, uint32_t debugId, bool isStringLiteral) {
  IrInstruction instruction;
  instruction.op = op;
  instruction.imm = imm;
  instruction.debugId = debugId;
  instruction.isStringLiteral = isStringLiteral;
  out_.instructions.push_back(instruction);
}

void FunctionWriter::emitRematerialized(SsaValueId value, uint32_t debugId) {
  const SsaValue &entry = ssa_.values[value];
  const SsaInstruction &def = ssa_.blocks[entry.block].instructions[entry.index];
  emit(def.op, def.imm, debugId, def.isStringLiteral);
}

bool FunctionWriter::emitLoads(const std::vector<SsaValueId> &operands,
                               size_t kept,
                               uint32_t debugId,
                               std::string &error) {
  for (size_t index = kept; index < operands.size(); ++index) {
    const SsaValueId operand = operands[index];
    if (plan_.home[operand] == SsaValueHome::Rematerialize) {
      emitRematerialized(operand, debugId);
      continue;
    }
    if (plan_.home[operand] != SsaValueHome::Slot) {
      error = "function " + ssa_.name + ": a value read from the stack is not in a slot";
      return false;
    }
    emit(IrOpcode::LoadLocal, slotOf(operand), debugId);
  }
  return true;
}

void FunctionWriter::emitResult(SsaValueId value, uint32_t debugId) {
  switch (plan_.home[value]) {
  case SsaValueHome::Stack:
  case SsaValueHome::Rematerialize:
    break;
  case SsaValueHome::Slot:
    emit(IrOpcode::StoreLocal, slotOf(value), debugId);
    break;
  case SsaValueHome::Unused:
    emit(IrOpcode::Pop, 0, debugId);
    break;
  }
}

void FunctionWriter::emitJump(SsaBlockId target, uint32_t debugId) {
  fixups_.push_back({out_.instructions.size(), target});
  emit(IrOpcode::Jump, 0, debugId);
}

bool FunctionWriter::emitEdgeArguments(const SsaBranchTarget &edge,
                                       uint32_t debugId,
                                       std::string &error) {
  return empty_ ? emitEdgeCopy(edge, debugId, error) : emitLoads(edge.args, 0, debugId, error);
}

bool FunctionWriter::emitEdgeCopy(const SsaBranchTarget &edge,
                                  uint32_t debugId,
                                  std::string &error) {
  const SsaBlock &target = ssa_.blocks[edge.block];
  std::vector<size_t> written;
  for (size_t index = 0; index < target.params.size() && index < edge.args.size(); ++index) {
    if (plan_.home[target.params[index]] != SsaValueHome::Slot) {
      continue;
    }
    const SsaValueId arg = edge.args[index];
    if (plan_.home[arg] == SsaValueHome::Rematerialize ||
        slotOf(arg) != slotOf(target.params[index])) {
      written.push_back(index);
    }
  }
  for (const size_t index : written) {
    const SsaValueId arg = edge.args[index];
    if (plan_.home[arg] == SsaValueHome::Rematerialize) {
      emitRematerialized(arg, debugId);
      continue;
    }
    if (plan_.home[arg] != SsaValueHome::Slot) {
      error = "function " + ssa_.name + ": an edge argument is not in a slot";
      return false;
    }
    emit(IrOpcode::LoadLocal, slotOf(arg), debugId);
  }
  for (size_t position = written.size(); position > 0; --position) {
    emit(IrOpcode::StoreLocal, slotOf(target.params[written[position - 1]]), debugId);
  }
  return true;
}

bool FunctionWriter::emitTerminator(size_t orderIndex, std::string &error) {
  const SsaBlockId blockId = plan_.order[orderIndex];
  const SsaTerminator &terminator = ssa_.blocks[blockId].terminator;
  const uint32_t debugId = terminator.debugId;
  const SsaBlockId next = nextBlock(orderIndex);
  const std::vector<SsaValueId> operands = ssaPlannedTerminatorOperands(terminator, empty_);
  const size_t kept = plan_.keptTerminator[blockId];
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    if (!emitLoads(operands, kept, debugId, error)) {
      return false;
    }
    codeEnd_[blockId] = out_.instructions.size();
    trueEdgeBegin_[blockId] = out_.instructions.size();
    if (empty_ && !emitEdgeCopy(terminator.onTrue, debugId, error)) {
      return false;
    }
    trueEdgeEnd_[blockId] = out_.instructions.size();
    if (terminator.onTrue.block != next) {
      emitJump(terminator.onTrue.block, debugId);
    }
    break;
  case SsaTerminatorKind::CondBr: {
    const bool shared = !empty_ && ssaSharesEdgeArguments(terminator);
    if (!emitLoads(operands, kept, debugId, error)) {
      return false;
    }
    codeEnd_[blockId] = out_.instructions.size();
    if (shared && terminator.onTrue.block == terminator.onFalse.block) {
      // Both edges go to one place: the condition is only discarded.
      emit(IrOpcode::Pop, 0, debugId);
      if (terminator.onTrue.block != next) {
        emitJump(terminator.onTrue.block, debugId);
      }
      break;
    }
    // A non-zero condition falls through to the true edge and zero jumps to the false one.
    const size_t zeroJump = out_.instructions.size();
    emit(IrOpcode::JumpIfZero, 0, debugId);
    if (shared) {
      fixups_.push_back({zeroJump, terminator.onFalse.block});
      if (terminator.onTrue.block != next) {
        emitJump(terminator.onTrue.block, debugId);
      }
      break;
    }
    const bool falseHasEdge = !terminator.onFalse.args.empty();
    trueEdgeBegin_[blockId] = out_.instructions.size();
    if (!emitEdgeArguments(terminator.onTrue, debugId, error)) {
      return false;
    }
    trueEdgeEnd_[blockId] = out_.instructions.size();
    if (terminator.onTrue.block != next || falseHasEdge) {
      emitJump(terminator.onTrue.block, debugId);
    }
    if (!falseHasEdge) {
      fixups_.push_back({zeroJump, terminator.onFalse.block});
      break;
    }
    out_.instructions[zeroJump].imm = out_.instructions.size();
    falseEdgeBegin_[blockId] = out_.instructions.size();
    if (!emitEdgeArguments(terminator.onFalse, debugId, error)) {
      return false;
    }
    falseEdgeEnd_[blockId] = out_.instructions.size();
    if (terminator.onFalse.block != next) {
      emitJump(terminator.onFalse.block, debugId);
    }
    break;
  }
  case SsaTerminatorKind::Ret:
    if (!emitLoads(operands, kept, debugId, error)) {
      return false;
    }
    codeEnd_[blockId] = out_.instructions.size();
    emit(returnOpcode(ssa_.returnType), 0, debugId);
    break;
  case SsaTerminatorKind::RetVoid:
    codeEnd_[blockId] = out_.instructions.size();
    emit(IrOpcode::ReturnVoid, 0, debugId);
    break;
  case SsaTerminatorKind::Trap:
    codeEnd_[blockId] = out_.instructions.size();
    emit(IrOpcode::Trap, terminator.imm, debugId);
    break;
  case SsaTerminatorKind::End:
    codeEnd_[blockId] = out_.instructions.size();
    if (next != SsaNoBlock) {
      emitJump(SsaNoBlock, debugId);
    }
    break;
  case SsaTerminatorKind::None:
    break;
  }
  return true;
}

bool FunctionWriter::emitBlock(size_t orderIndex, std::string &error) {
  const SsaBlockId blockId = plan_.order[orderIndex];
  const SsaBlock &block = ssa_.blocks[blockId];
  blockStart_[blockId] = out_.instructions.size();

  // The parameters are on the stack, the first one deepest; the ones that do not stay are taken off from the top.
  // The entry block's parameters are the function's arguments, which the caller left on the stack.
  for (size_t index = block.params.size();
       (!empty_ || blockId == 0) && index > plan_.keptParams[blockId];
       --index) {
    if (argumentsInLocals_) {
      emit(IrOpcode::StoreLocal, index - 1, 0);
    } else {
      emitResult(block.params[index - 1], 0);
    }
  }
  for (const uint32_t index : plan_.instructionOrder[blockId]) {
    const SsaInstruction &instruction = block.instructions[index];
    if (instruction.result != SsaNoValue &&
        plan_.home[instruction.result] == SsaValueHome::Rematerialize) {
      continue;
    }
    if (instruction.kind == SsaInstructionKind::Op && instruction.op == IrOpcode::LoadLocal &&
        instruction.result != SsaNoValue && plan_.home[instruction.result] == SsaValueHome::Slot &&
        fixedSlot_[instruction.result] == static_cast<int64_t>(instruction.imm)) {
      continue; // coalesced directly into its source local slot
    }
    if (argumentsInLocals_ && blockId == 0 && instruction.kind == SsaInstructionKind::Op &&
        instruction.op == IrOpcode::StoreLocal && instruction.operands.size() == 1 &&
        fixedSlot_[instruction.operands[0]] == static_cast<int64_t>(instruction.imm)) {
      continue; // a parameter copied to the local it already is
    }
    if (plan_.duplicateOperand[blockId][index] != 0) {
      emit(IrOpcode::Dup, 0, instruction.debugId);
    }
    if (!emitLoads(
            instruction.operands, plan_.keptOperands[blockId][index], instruction.debugId, error)) {
      return false;
    }
    if (instruction.kind == SsaInstructionKind::Op) {
      emit(instruction.op, instruction.imm, instruction.debugId, instruction.isStringLiteral);
    }
    if (instruction.result != SsaNoValue) {
      emitResult(instruction.result, instruction.debugId);
    }
  }
  return emitTerminator(orderIndex, error);
}

// A branch `br T(a)` whose argument `a` is made in the branch's own block, has no other reader, and whose target
// parameter `p` is not read in that block after `a` is made (and is not passed by the same edge) can make `a` in the slot
// of `p`: the block is the only predecessor path that matters, since `p` is written by the edge anyway, so the old value
// of `p` is dead from the point `a` is stored.
void FunctionWriter::coalesceEdgeArguments() {
  std::vector<uint32_t> reads(ssa_.values.size(), 0);
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = ssa_.blocks[blockId];
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        ++reads[operand];
      }
    }
    const SsaTerminator &terminator = block.terminator;
    if (terminator.value != SsaNoValue) {
      ++reads[terminator.value];
    }
    for (const SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
      for (const SsaValueId argument : edge->args) {
        ++reads[argument];
      }
    }
  }
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = ssa_.blocks[blockId];
    const SsaTerminator &terminator = block.terminator;
    if (terminator.kind != SsaTerminatorKind::Br) {
      continue;
    }
    const SsaBranchTarget &edge = terminator.onTrue;
    if (edge.block == 0 || edge.block >= ssa_.blocks.size()) {
      continue;
    }
    const SsaBlock &target = ssa_.blocks[edge.block];
    // Where each instruction of the block is written, to tell whether a read comes after the value is made.
    std::vector<uint32_t> position(block.instructions.size(), 0);
    for (size_t at = 0; at < plan_.instructionOrder[blockId].size(); ++at) {
      position[plan_.instructionOrder[blockId][at]] = static_cast<uint32_t>(at);
    }
    for (size_t index = 0; index < edge.args.size() && index < target.params.size(); ++index) {
      const SsaValueId argument = edge.args[index];
      const SsaValueId parameter = target.params[index];
      if (reads[argument] != 1 || plan_.home[argument] != SsaValueHome::Slot ||
          plan_.home[parameter] != SsaValueHome::Slot || fixedSlot_[argument] >= 0 ||
          fixedSlot_[parameter] >= 0) {
        continue;
      }
      const SsaValue &made = ssa_.values[argument];
      if (made.isBlockParam || made.block != blockId || ssa_.values[parameter].type != made.type) {
        continue;
      }
      bool free = true;
      for (const SsaValueId other : edge.args) {
        free = free && other != parameter;
      }
      for (size_t at = 0; free && at < block.instructions.size(); ++at) {
        if (position[at] <= position[made.index]) {
          continue;
        }
        for (const SsaValueId operand : block.instructions[at].operands) {
          free = free && operand != parameter;
        }
      }
      if (free) {
        fixedSlot_[argument] = static_cast<int64_t>(slotOf(parameter));
      }
    }
  }
}

bool FunctionWriter::bindArguments(std::string &error) {
  const SsaBlock &entry = ssa_.blocks[0];
  if (entry.params.size() != ssa_.parameterTypes.size()) {
    error = "function " + ssa_.name + ": the entry block does not take the function's parameters";
    return false;
  }
  for (size_t position = 0; position < entry.params.size(); ++position) {
    fixedSlot_[entry.params[position]] = static_cast<int64_t>(position);
  }
  const auto bound = [&](SsaValueId value) {
    return value != SsaNoValue && fixedSlot_[value] >= 0;
  };
  const auto fail = [&]() {
    error = "function " + ssa_.name +
            ": a parameter is read by something other than the store of the prologue";
    return false;
  };
  for (size_t blockId = 0; blockId < ssa_.blocks.size(); ++blockId) {
    const SsaBlock &block = ssa_.blocks[blockId];
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        if (!bound(operand)) {
          continue;
        }
        if (blockId != 0 || instruction.kind != SsaInstructionKind::Op ||
            instruction.op != IrOpcode::StoreLocal || instruction.operands.size() != 1 ||
            instruction.imm != static_cast<uint64_t>(fixedSlot_[operand])) {
          return fail();
        }
      }
    }
    const SsaTerminator &terminator = block.terminator;
    if (bound(terminator.value)) {
      return fail();
    }
    for (const SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
      for (const SsaValueId argument : edge->args) {
        if (bound(argument)) {
          return fail();
        }
      }
    }
  }
  return true;
}

void FunctionWriter::coalesceLocalAliases() {
  constexpr size_t MaxCoalesceBlocks = 512;
  constexpr size_t MaxCoalesceLocals = 512;
  constexpr size_t MaxTotalWalkVisits = 65536;
  if (slotBase_ == 0 || plan_.order.empty() || ssa_.blocks.size() > MaxCoalesceBlocks ||
      static_cast<size_t>(slotBase_) > MaxCoalesceLocals) {
    return;
  }

  // Conservatively skip functions that take any local address.
  for (const SsaBlockId blockId : plan_.order) {
    for (const SsaInstruction &instruction : ssa_.blocks[blockId].instructions) {
      if (instruction.kind == SsaInstructionKind::Op &&
          (instruction.op == IrOpcode::AddressOfLocal ||
           instruction.op == IrOpcode::AddressOfLocalBytes)) {
        return;
      }
    }
  }

  // Collect per-local type consistency, FileReadByte pins, and write positions.
  const size_t localCount = static_cast<size_t>(slotBase_);
  std::vector<uint8_t> hasType(localCount, 0);
  std::vector<SsaType> localType(localCount, SsaType::Void);
  std::vector<uint8_t> blocked(localCount, 0);

  struct WriteSite {
    SsaBlockId block;
    uint32_t step;
  };
  std::vector<std::vector<WriteSite>> writes(localCount);

  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = ssa_.blocks[blockId];
    const auto &order = plan_.instructionOrder[blockId];
    for (size_t step = 0; step < order.size(); ++step) {
      const SsaInstruction &inst = block.instructions[order[step]];
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      if (inst.op == IrOpcode::FileReadByte && inst.imm < slotBase_) {
        blocked[static_cast<size_t>(inst.imm)] = 1;
        continue;
      }
      if (inst.op == IrOpcode::StoreLocal && inst.imm < slotBase_) {
        const size_t slot = static_cast<size_t>(inst.imm);
        writes[slot].push_back({blockId, static_cast<uint32_t>(step)});
        if (inst.operands.size() == 1 && inst.operands[0] < ssa_.values.size()) {
          const SsaType t = ssa_.values[inst.operands[0]].type;
          if (!hasType[slot]) {
            hasType[slot] = 1;
            localType[slot] = t;
          } else if (localType[slot] != t) {
            blocked[slot] = 1;
          }
        } else {
          blocked[slot] = 1;
        }
      } else if (inst.op == IrOpcode::LoadLocal && inst.imm < slotBase_ &&
                 inst.result != SsaNoValue && inst.result < ssa_.values.size()) {
        const size_t slot = static_cast<size_t>(inst.imm);
        const SsaType t = ssa_.values[inst.result].type;
        if (!hasType[slot]) {
          hasType[slot] = 1;
          localType[slot] = t;
        } else if (localType[slot] != t) {
          blocked[slot] = 1;
        }
      }
    }
  }

  // Build predecessors over the reachable blocks.
  std::vector<std::vector<SsaBlockId>> preds(ssa_.blocks.size());
  for (const SsaBlockId blockId : plan_.order) {
    for (const SsaBlockId succ : ssaSuccessors(ssa_.blocks[blockId])) {
      if (succ < preds.size()) {
        preds[succ].push_back(blockId);
      }
    }
  }

  // Record the last step each value is read inside each block.
  constexpr uint32_t TerminatorStep = std::numeric_limits<uint32_t>::max();
  std::vector<std::vector<std::pair<SsaBlockId, uint32_t>>> valueUses(ssa_.values.size());
  const auto noteUse = [&](SsaValueId value, SsaBlockId blockId, uint32_t step) {
    if (value == SsaNoValue || value >= valueUses.size()) {
      return;
    }
    auto &list = valueUses[value];
    if (!list.empty() && list.back().first == blockId) {
      list.back().second = std::max(list.back().second, step);
    } else {
      list.push_back({blockId, step});
    }
  };
  for (const SsaBlockId blockId : plan_.order) {
    const SsaBlock &block = ssa_.blocks[blockId];
    const auto &order = plan_.instructionOrder[blockId];
    for (size_t step = 0; step < order.size(); ++step) {
      for (const SsaValueId operand : block.instructions[order[step]].operands) {
        noteUse(operand, blockId, static_cast<uint32_t>(step));
      }
    }
    for (const SsaValueId operand : ssaPlannedTerminatorOperands(block.terminator, empty_)) {
      noteUse(operand, blockId, TerminatorStep);
    }
    if (empty_ || (block.terminator.kind == SsaTerminatorKind::CondBr &&
                   !ssaSharesEdgeArguments(block.terminator))) {
      for (const SsaBranchTarget *edge : {&block.terminator.onTrue, &block.terminator.onFalse}) {
        if (edge->block == SsaNoBlock) {
          continue;
        }
        for (const SsaValueId arg : edge->args) {
          noteUse(arg, blockId, TerminatorStep);
        }
      }
    }
  }

  // Reuse scratch buffers across candidates.
  std::vector<uint8_t> liveIn(ssa_.blocks.size(), 0);
  std::vector<uint8_t> liveOut(ssa_.blocks.size(), 0);
  std::vector<SsaBlockId> touchedBlocks;
  std::vector<SsaBlockId> worklist;
  size_t totalWalkVisits = 0;

  for (const SsaBlockId defBlock : plan_.order) {
    if (totalWalkVisits >= MaxTotalWalkVisits) {
      break;
    }
    const SsaBlock &block = ssa_.blocks[defBlock];
    const auto &order = plan_.instructionOrder[defBlock];
    for (size_t defStep = 0; defStep < order.size(); ++defStep) {
      if (totalWalkVisits >= MaxTotalWalkVisits) {
        break;
      }
      const SsaInstruction &inst = block.instructions[order[defStep]];
      if (inst.kind != SsaInstructionKind::Op || inst.op != IrOpcode::LoadLocal ||
          inst.imm >= slotBase_ || inst.result == SsaNoValue ||
          plan_.home[inst.result] != SsaValueHome::Slot || fixedSlot_[inst.result] >= 0) {
        continue;
      }
      const size_t slot = static_cast<size_t>(inst.imm);
      if (blocked[slot]) {
        continue;
      }

      // Compute block-local live-in / live-out for inst.result via backward walk from uses.
      const SsaValueId value = inst.result;
      bool liveOutDef = false;
      uint32_t defLastUse = 0;
      bool hasDefUse = false;
      touchedBlocks.clear();
      worklist.clear();

      for (const auto &[useBlock, useStep] : valueUses[value]) {
        if (useBlock == defBlock) {
          if (!hasDefUse || useStep > defLastUse) {
            defLastUse = useStep;
            hasDefUse = true;
          }
          continue;
        }
        if (!liveIn[useBlock]) {
          liveIn[useBlock] = 1;
          touchedBlocks.push_back(useBlock);
          worklist.push_back(useBlock);
        }
      }

      while (!worklist.empty()) {
        if (++totalWalkVisits >= MaxTotalWalkVisits) {
          break;
        }
        const SsaBlockId b = worklist.back();
        worklist.pop_back();
        for (const SsaBlockId p : preds[b]) {
          if (p == defBlock) {
            liveOutDef = true;
            continue;
          }
          if (!liveOut[p]) {
            liveOut[p] = 1;
            if (!liveIn[p]) {
              liveIn[p] = 1;
              touchedBlocks.push_back(p);
              worklist.push_back(p);
            }
          }
        }
      }

      // Check whether any write to `slot` clobbers `value` while it is live.
      bool clobbered = totalWalkVisits >= MaxTotalWalkVisits;
      for (const WriteSite &w : writes[slot]) {
        if (clobbered) {
          break;
        }
        if (w.block == defBlock) {
          if (w.step > defStep && (liveOutDef || (hasDefUse && w.step < defLastUse))) {
            clobbered = true;
            break;
          }
        } else if (liveOut[w.block]) {
          clobbered = true;
          break;
        } else if (liveIn[w.block]) {
          // Find the last use in w.block (it must exist since liveIn && !liveOut).
          uint32_t lastStep = 0;
          for (const auto &[useBlock, useStep] : valueUses[value]) {
            if (useBlock == w.block && useStep > lastStep) {
              lastStep = useStep;
            }
          }
          if (w.step < lastStep) {
            clobbered = true;
            break;
          }
        }
      }

      for (const SsaBlockId b : touchedBlocks) {
        liveIn[b] = 0;
        liveOut[b] = 0;
      }

      if (!clobbered) {
        fixedSlot_[value] = static_cast<int64_t>(slot);
      }
    }
  }
}

void FunctionWriter::compactDeadLocalSlots() {
  uint64_t maxSlot = out_.parameterCount;
  for (const IrInstruction &inst : out_.instructions) {
    if (inst.op == IrOpcode::AddressOfLocal || inst.op == IrOpcode::AddressOfLocalBytes) {
      return; // Never renumber slots when frame addresses exist.
    }
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::FileReadByte) {
      maxSlot = std::max(maxSlot, inst.imm + 1);
    }
  }
  for (const IrLocalDebugSlot &debugSlot : out_.localDebugSlots) {
    maxSlot = std::max<uint64_t>(maxSlot, uint64_t{debugSlot.slotIndex} + 1);
  }
  if (maxSlot == 0) {
    return;
  }

  std::vector<uint8_t> used(static_cast<size_t>(maxSlot), 0);
  for (uint32_t param = 0; param < out_.parameterCount; ++param) {
    used[param] = 1;
  }
  for (const IrInstruction &inst : out_.instructions) {
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::FileReadByte) {
      used[static_cast<size_t>(inst.imm)] = 1;
    }
  }
  for (const IrLocalDebugSlot &debugSlot : out_.localDebugSlots) {
    used[debugSlot.slotIndex] = 1;
  }

  std::vector<uint32_t> remap(static_cast<size_t>(maxSlot), std::numeric_limits<uint32_t>::max());
  uint32_t nextSlot = 0;
  bool changed = false;
  for (size_t oldSlot = 0; oldSlot < used.size(); ++oldSlot) {
    if (!used[oldSlot]) {
      continue;
    }
    remap[oldSlot] = nextSlot;
    if (nextSlot != oldSlot) {
      changed = true;
    }
    ++nextSlot;
  }
  if (!changed) {
    return;
  }

  for (IrInstruction &inst : out_.instructions) {
    if (inst.op == IrOpcode::LoadLocal || inst.op == IrOpcode::StoreLocal ||
        inst.op == IrOpcode::FileReadByte) {
      inst.imm = remap[static_cast<size_t>(inst.imm)];
    }
  }
  for (IrLocalDebugSlot &debugSlot : out_.localDebugSlots) {
    debugSlot.slotIndex = remap[debugSlot.slotIndex];
  }
  if (layout_ != nullptr) {
    for (int64_t &slot : layout_->valueSlot) {
      if (slot >= 0 && static_cast<size_t>(slot) < remap.size()) {
        slot = static_cast<int64_t>(remap[static_cast<size_t>(slot)]);
      }
    }
  }
}

bool FunctionWriter::write(std::string &error) {
  out_.name = ssa_.name;
  out_.metadata = ssa_.metadata;
  out_.parameterCount = static_cast<uint32_t>(ssa_.parameterTypes.size());
  out_.localDebugSlots = ssa_.localDebugSlots;
  out_.isImport = ssa_.isImport;
  out_.importLibrary = ssa_.importLibrary;
  out_.instructions.clear();
  if (ssa_.isImport) {
    return true;
  }

  uint64_t usedSlots = 0;
  for (const SsaBlock &block : ssa_.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind == SsaInstructionKind::Op && isLocalOpcode(instruction.op)) {
        usedSlots = std::max(usedSlots, instruction.imm + 1);
      }
    }
  }
  for (const IrLocalDebugSlot &slot : ssa_.localDebugSlots) {
    usedSlots = std::max<uint64_t>(usedSlots, uint64_t{slot.slotIndex} + 1);
  }
  if (argumentsInLocals_) {
    usedSlots = std::max<uint64_t>(usedSlots, ssa_.parameterTypes.size());
  }
  slotBase_ = usedSlots;
  plan_ = planSsaStack(ssa_, empty_);
  fixedSlot_.assign(ssa_.values.size(), -1);
  if (argumentsInLocals_ && !bindArguments(error)) {
    return false;
  }
  if (!empty_) {
    coalesceLocalAliases();
  }
  if (empty_) {
    coalesceEdgeArguments();
  }
  if (empty_) {
    // A branch to the entry block would write the parameters that the entry takes off the stack.
    for (const SsaBlockId blockId : plan_.order) {
      for (const SsaBlockId successor : ssaSuccessors(ssa_.blocks[blockId])) {
        if (successor == 0) {
          error = "function " + ssa_.name + ": the entry block has a predecessor";
          return false;
        }
      }
    }
  }
  if (slotBase_ + plan_.slotCount >= std::numeric_limits<uint32_t>::max()) {
    error = "function " + ssa_.name + " has too many values for local slots";
    return false;
  }

  blockStart_.assign(ssa_.blocks.size(), 0);
  codeEnd_.assign(ssa_.blocks.size(), 0);
  trueEdgeBegin_.assign(ssa_.blocks.size(), 0);
  trueEdgeEnd_.assign(ssa_.blocks.size(), 0);
  falseEdgeBegin_.assign(ssa_.blocks.size(), 0);
  falseEdgeEnd_.assign(ssa_.blocks.size(), 0);
  for (size_t orderIndex = 0; orderIndex < plan_.order.size(); ++orderIndex) {
    if (!emitBlock(orderIndex, error)) {
      return false;
    }
  }
  for (const Fixup &fixup : fixups_) {
    out_.instructions[fixup.instruction].imm =
        fixup.block == SsaNoBlock ? out_.instructions.size() : blockStart_[fixup.block];
  }
  if (layout_ != nullptr) {
    layout_->blockStart.assign(ssa_.blocks.size(), SsaPsirLayout::Absent);
    layout_->codeEnd.assign(ssa_.blocks.size(), SsaPsirLayout::Absent);
    layout_->trueEdgeBegin.assign(ssa_.blocks.size(), SsaPsirLayout::Absent);
    layout_->trueEdgeEnd.assign(ssa_.blocks.size(), SsaPsirLayout::Absent);
    layout_->falseEdgeBegin.assign(ssa_.blocks.size(), SsaPsirLayout::Absent);
    layout_->falseEdgeEnd.assign(ssa_.blocks.size(), SsaPsirLayout::Absent);
    for (const SsaBlockId block : plan_.order) {
      layout_->blockStart[block] = blockStart_[block];
      layout_->codeEnd[block] = codeEnd_[block];
      layout_->trueEdgeBegin[block] = trueEdgeBegin_[block];
      layout_->trueEdgeEnd[block] = trueEdgeEnd_[block];
      layout_->falseEdgeBegin[block] = falseEdgeBegin_[block];
      layout_->falseEdgeEnd[block] = falseEdgeEnd_[block];
    }
    layout_->valueSlot.assign(ssa_.values.size(), -1);
    for (size_t value = 0; value < ssa_.values.size(); ++value) {
      if (value < plan_.home.size() && plan_.home[value] == SsaValueHome::Slot) {
        layout_->valueSlot[value] = static_cast<int64_t>(slotOf(static_cast<SsaValueId>(value)));
      }
    }
  }
  if (!empty_) {
    compactDeadLocalSlots();
  }
  return true;
}

} // namespace

// With `emptyStackBetweenBlocks` an edge copies its arguments to the slots of the target's parameters. A parameter that
// is always the same value needs none of it: every incoming edge passes one value `a` (or the parameter itself, round a
// loop), so the parameter is `a`. This covers a block with a single incoming edge and a join whose arms pass the same
// value. `a` dominates the block: it is read on an edge into the block, and a block that is not the entry is reached
// only through its edges. Renames each such parameter to its argument and drops it from the block and the edges, so the
// value stays in its own slot and nothing is copied. The value table keeps the dropped entries; they have no reader.
void forwardSinglePredecessorParameters(SsaFunction &function) {
  std::vector<uint32_t> incoming(function.blocks.size(), 0);
  for (const SsaBlock &block : function.blocks) {
    for (const SsaBlockId successor : ssaSuccessors(block)) {
      if (successor < incoming.size()) {
        ++incoming[successor];
      }
    }
  }
  std::vector<std::vector<const SsaBranchTarget *>> edges(function.blocks.size());
  for (const SsaBlock &block : function.blocks) {
    const SsaTerminator &terminator = block.terminator;
    if (terminator.kind != SsaTerminatorKind::Br && terminator.kind != SsaTerminatorKind::CondBr) {
      continue;
    }
    const size_t count = terminator.kind == SsaTerminatorKind::Br ? 1 : 2;
    const SsaBranchTarget *targets[2] = {&terminator.onTrue, &terminator.onFalse};
    for (size_t at = 0; at < count; ++at) {
      if (targets[at]->block < edges.size()) {
        edges[targets[at]->block].push_back(targets[at]);
      }
    }
  }
  std::vector<SsaValueId> alias(function.values.size(), SsaNoValue);
  const auto resolve = [&](SsaValueId value) {
    while (value != SsaNoValue && value < alias.size() && alias[value] != SsaNoValue) {
      value = alias[value];
    }
    return value;
  };
  bool changed = true;
  bool any = false;
  while (changed) {
    changed = false;
    for (size_t blockId = 1; blockId < function.blocks.size(); ++blockId) {
      const SsaBlock &block = function.blocks[blockId];
      // A block no path reaches has no incoming edge; one with an edge of another kind keeps its parameters.
      if (incoming[blockId] == 0 || edges[blockId].size() != incoming[blockId]) {
        continue;
      }
      for (size_t index = 0; index < block.params.size(); ++index) {
        const SsaValueId parameter = block.params[index];
        if (alias[parameter] != SsaNoValue) {
          continue;
        }
        SsaValueId only = SsaNoValue;
        bool constant = true;
        for (const SsaBranchTarget *edge : edges[blockId]) {
          if (edge->args.size() != block.params.size()) {
            constant = false;
            break;
          }
          const SsaValueId argument = resolve(edge->args[index]);
          if (argument == parameter) {
            continue;
          }
          if (only != SsaNoValue && only != argument) {
            constant = false;
            break;
          }
          only = argument;
        }
        if (!constant || only == SsaNoValue ||
            function.values[only].type != function.values[parameter].type) {
          continue;
        }
        alias[parameter] = only;
        changed = true;
        any = true;
      }
    }
  }
  if (!any) {
    return;
  }
  for (SsaBlock &block : function.blocks) {
    for (SsaInstruction &instruction : block.instructions) {
      for (SsaValueId &operand : instruction.operands) {
        operand = resolve(operand);
      }
    }
    SsaTerminator &terminator = block.terminator;
    terminator.value = resolve(terminator.value);
    for (SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
      for (SsaValueId &argument : edge->args) {
        argument = resolve(argument);
      }
    }
  }
  for (size_t blockId = 0; blockId < function.blocks.size(); ++blockId) {
    SsaBlock &block = function.blocks[blockId];
    std::vector<bool> drop(block.params.size(), false);
    bool dropAny = false;
    for (size_t index = 0; index < block.params.size(); ++index) {
      drop[index] = alias[block.params[index]] != SsaNoValue;
      dropAny = dropAny || drop[index];
    }
    if (!dropAny) {
      continue;
    }
    const auto keep = [&](std::vector<SsaValueId> &list) {
      std::vector<SsaValueId> kept;
      for (size_t index = 0; index < list.size(); ++index) {
        if (index >= drop.size() || !drop[index]) {
          kept.push_back(list[index]);
        }
      }
      list = std::move(kept);
    };
    keep(block.params);
    for (SsaBlock &source : function.blocks) {
      SsaTerminator &terminator = source.terminator;
      for (SsaBranchTarget *target : {&terminator.onTrue, &terminator.onFalse}) {
        if (target->block == blockId && !target->args.empty()) {
          keep(target->args);
        }
      }
    }
  }
}

std::optional<IrOpcode> invertIntegerComparison(IrOpcode op) {
  // Never invert float comparisons: !(NaN < x) is true whereas NaN >= x is false.
  switch (op) {
  case IrOpcode::CmpEqI32:
    return IrOpcode::CmpNeI32;
  case IrOpcode::CmpNeI32:
    return IrOpcode::CmpEqI32;
  case IrOpcode::CmpLtI32:
    return IrOpcode::CmpGeI32;
  case IrOpcode::CmpGeI32:
    return IrOpcode::CmpLtI32;
  case IrOpcode::CmpLeI32:
    return IrOpcode::CmpGtI32;
  case IrOpcode::CmpGtI32:
    return IrOpcode::CmpLeI32;
  case IrOpcode::CmpEqI64:
    return IrOpcode::CmpNeI64;
  case IrOpcode::CmpNeI64:
    return IrOpcode::CmpEqI64;
  case IrOpcode::CmpLtI64:
    return IrOpcode::CmpGeI64;
  case IrOpcode::CmpGeI64:
    return IrOpcode::CmpLtI64;
  case IrOpcode::CmpLeI64:
    return IrOpcode::CmpGtI64;
  case IrOpcode::CmpGtI64:
    return IrOpcode::CmpLeI64;
  case IrOpcode::CmpLtU64:
    return IrOpcode::CmpGeU64;
  case IrOpcode::CmpGeU64:
    return IrOpcode::CmpLtU64;
  case IrOpcode::CmpLeU64:
    return IrOpcode::CmpGtU64;
  case IrOpcode::CmpGtU64:
    return IrOpcode::CmpLeU64;
  default:
    return std::nullopt;
  }
}

std::vector<SsaBlockId> reachableBlockOrder(const SsaFunction &function) {
  std::vector<SsaBlockId> order;
  if (function.blocks.empty()) {
    return order;
  }
  std::vector<bool> reachable(function.blocks.size(), false);
  std::vector<SsaBlockId> work = {0};
  reachable[0] = true;
  while (!work.empty()) {
    const SsaBlockId block = work.back();
    work.pop_back();
    for (const SsaBlockId next : ssaSuccessors(function.blocks[block])) {
      if (next < reachable.size() && !reachable[next]) {
        reachable[next] = true;
        work.push_back(next);
      }
    }
  }
  for (SsaBlockId block = 0; block < reachable.size(); ++block) {
    if (reachable[block]) {
      order.push_back(block);
    }
  }
  return order;
}

// Finds single-use integer comparisons feeding a CondBr whose false edge is the
// fallthrough block (and true edge is not), so inverting the comparison and
// swapping the edges eliminates `JumpIfZero -> +2; Jump -> target`.
bool invertBranchesForFallthrough(const SsaFunction &input, SsaFunction &output) {
  const std::vector<SsaBlockId> order = reachableBlockOrder(input);
  if (order.size() < 2) {
    return false;
  }

  std::vector<uint32_t> uses(input.values.size(), 0);
  const auto noteUse = [&](SsaValueId value) {
    if (value != SsaNoValue && value < uses.size()) {
      ++uses[value];
    }
  };
  for (const SsaBlock &block : input.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      for (const SsaValueId operand : instruction.operands) {
        noteUse(operand);
      }
    }
    const SsaTerminator &terminator = block.terminator;
    noteUse(terminator.value);
    for (const SsaBranchTarget *edge : {&terminator.onTrue, &terminator.onFalse}) {
      for (const SsaValueId arg : edge->args) {
        noteUse(arg);
      }
    }
  }

  struct InversionCandidate {
    SsaBlockId branchBlock;
    SsaBlockId defBlock;
    uint32_t defIndex;
    IrOpcode invertedOp;
  };
  std::vector<InversionCandidate> candidates;

  for (size_t orderIndex = 0; orderIndex + 1 < order.size(); ++orderIndex) {
    const SsaBlockId blockId = order[orderIndex];
    const SsaBlockId next = order[orderIndex + 1];
    const SsaTerminator &terminator = input.blocks[blockId].terminator;
    if (terminator.kind != SsaTerminatorKind::CondBr ||
        terminator.onTrue.block == terminator.onFalse.block) {
      continue;
    }
    const bool sharedFallthrough = ssaSharesEdgeArguments(terminator) &&
                                   terminator.onTrue.block != next &&
                                   terminator.onFalse.block == next;
    // When only onFalse carries edge arguments, swapping eliminates the
    // Jump -> onTrue trampoline emitted before the false edge arguments.
    const bool asymmetricArgs = terminator.onTrue.args.empty() && !terminator.onFalse.args.empty();
    if (!sharedFallthrough && !asymmetricArgs) {
      continue;
    }
    const SsaValueId cond = terminator.value;
    if (cond == SsaNoValue || cond >= input.values.size() || uses[cond] != 1) {
      continue;
    }
    const SsaValue &defValue = input.values[cond];
    if (defValue.isBlockParam || defValue.block >= input.blocks.size() ||
        defValue.index >= input.blocks[defValue.block].instructions.size()) {
      continue;
    }
    const SsaInstruction &def = input.blocks[defValue.block].instructions[defValue.index];
    if (def.kind != SsaInstructionKind::Op) {
      continue;
    }
    const std::optional<IrOpcode> inverted = invertIntegerComparison(def.op);
    if (!inverted.has_value()) {
      continue;
    }
    candidates.push_back({blockId, defValue.block, defValue.index, *inverted});
  }

  if (candidates.empty()) {
    return false;
  }

  output = input;
  for (const InversionCandidate &candidate : candidates) {
    output.blocks[candidate.defBlock].instructions[candidate.defIndex].op = candidate.invertedOp;
    SsaTerminator &terminator = output.blocks[candidate.branchBlock].terminator;
    std::swap(terminator.onTrue, terminator.onFalse);
  }
  return true;
}

bool convertSsaFunctionToPsir(const SsaFunction &ssa,
                              IrFunction &out,
                              std::string &error,
                              const SsaToPsirOptions &options,
                              SsaPsirLayout *layout) {
  out = {};
  if (options.emptyStackBetweenBlocks) {
    SsaFunction forwarded = ssa;
    forwardSinglePredecessorParameters(forwarded);
    FunctionWriter writer(forwarded, out, options, layout);
    return writer.write(error);
  }
  SsaFunction inverted;
  if (invertBranchesForFallthrough(ssa, inverted)) {
    FunctionWriter writer(inverted, out, options, layout);
    return writer.write(error);
  }
  FunctionWriter writer(ssa, out, options, layout);
  return writer.write(error);
}

bool convertSsaFunctionToPsir(const SsaFunction &ssa, IrFunction &out, std::string &error) {
  return convertSsaFunctionToPsir(ssa, out, error, SsaToPsirOptions{}, nullptr);
}

bool convertSsaToPsir(const SsaModule &ssa, IrModule &out, std::string &error) {
  out = {};
  out.schemaVersion = ssa.schemaVersion;
  out.entryIndex = ssa.entryIndex;
  out.stringTable = ssa.stringTable;
  out.structLayouts = ssa.structLayouts;
  out.instructionSourceMap = ssa.instructionSourceMap;
  out.hostImports = ssa.hostImports;
  out.foreignImports = ssa.foreignImports;
  out.stringPushesMarked = ssa.stringPushesMarked;
  out.functions.resize(ssa.functions.size());
  for (size_t index = 0; index < ssa.functions.size(); ++index) {
    if (!convertSsaFunctionToPsir(ssa.functions[index], out.functions[index], error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
