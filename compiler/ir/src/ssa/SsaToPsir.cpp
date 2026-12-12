#include "primec/ir/ssa/SsaToPsir.h"

#include "SsaStackPlan.h"
#include "primec/ir/IrOpcodeTable.h"

#include <algorithm>
#include <limits>

namespace primec {
namespace {

bool isLocalOpcode(IrOpcode op) {
  return op == IrOpcode::LoadLocal || op == IrOpcode::StoreLocal ||
         op == IrOpcode::AddressOfLocal || op == IrOpcode::FileReadByte;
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
  FunctionWriter(const SsaFunction &ssa, IrFunction &out) : ssa_(ssa), out_(out) {
  }

  bool write(std::string &error);

private:
  struct Fixup {
    size_t instruction;
    SsaBlockId block; // SsaNoBlock: the end of the function
  };

  uint64_t slotOf(SsaValueId value) const {
    return slotBase_ + plan_.slot[value];
  }
  void emit(IrOpcode op, uint64_t imm, uint32_t debugId, bool isStringLiteral = false);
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

  SsaBlockId nextBlock(size_t orderIndex) const {
    return orderIndex + 1 < plan_.order.size() ? plan_.order[orderIndex + 1] : SsaNoBlock;
  }

  const SsaFunction &ssa_;
  IrFunction &out_;
  SsaStackPlan plan_;
  uint64_t slotBase_ = 0;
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

bool FunctionWriter::emitLoads(const std::vector<SsaValueId> &operands,
                               size_t kept,
                               uint32_t debugId,
                               std::string &error) {
  for (size_t index = kept; index < operands.size(); ++index) {
    if (plan_.home[operands[index]] != SsaValueHome::Slot) {
      error = "function " + ssa_.name + ": a value read from the stack is not in a slot";
      return false;
    }
    emit(IrOpcode::LoadLocal, slotOf(operands[index]), debugId);
  }
  return true;
}

void FunctionWriter::emitResult(SsaValueId value, uint32_t debugId) {
  switch (plan_.home[value]) {
  case SsaValueHome::Stack:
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
  return emitLoads(edge.args, 0, debugId, error);
}

bool FunctionWriter::emitTerminator(size_t orderIndex, std::string &error) {
  const SsaBlockId blockId = plan_.order[orderIndex];
  const SsaTerminator &terminator = ssa_.blocks[blockId].terminator;
  const uint32_t debugId = terminator.debugId;
  const SsaBlockId next = nextBlock(orderIndex);
  const std::vector<SsaValueId> operands = ssaTerminatorOperands(terminator);
  const size_t kept = plan_.keptTerminator[blockId];
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    if (!emitLoads(operands, kept, debugId, error)) {
      return false;
    }
    if (terminator.onTrue.block != next) {
      emitJump(terminator.onTrue.block, debugId);
    }
    break;
  case SsaTerminatorKind::CondBr: {
    const bool shared = ssaSharesEdgeArguments(terminator);
    if (!emitLoads(operands, kept, debugId, error)) {
      return false;
    }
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
    if (!emitEdgeArguments(terminator.onTrue, debugId, error)) {
      return false;
    }
    if (terminator.onTrue.block != next || falseHasEdge) {
      emitJump(terminator.onTrue.block, debugId);
    }
    if (!falseHasEdge) {
      fixups_.push_back({zeroJump, terminator.onFalse.block});
      break;
    }
    out_.instructions[zeroJump].imm = out_.instructions.size();
    if (!emitEdgeArguments(terminator.onFalse, debugId, error)) {
      return false;
    }
    if (terminator.onFalse.block != next) {
      emitJump(terminator.onFalse.block, debugId);
    }
    break;
  }
  case SsaTerminatorKind::Ret:
    if (!emitLoads(operands, kept, debugId, error)) {
      return false;
    }
    emit(returnOpcode(ssa_.returnType), 0, debugId);
    break;
  case SsaTerminatorKind::RetVoid:
    emit(IrOpcode::ReturnVoid, 0, debugId);
    break;
  case SsaTerminatorKind::Trap:
    emit(IrOpcode::Trap, terminator.imm, debugId);
    break;
  case SsaTerminatorKind::End:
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
  for (size_t index = block.params.size(); index > plan_.keptParams[blockId]; --index) {
    emitResult(block.params[index - 1], 0);
  }
  for (const uint32_t index : plan_.instructionOrder[blockId]) {
    const SsaInstruction &instruction = block.instructions[index];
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
  slotBase_ = usedSlots;
  plan_ = planSsaStack(ssa_);
  if (slotBase_ + plan_.slotCount >= std::numeric_limits<uint32_t>::max()) {
    error = "function " + ssa_.name + " has too many values for local slots";
    return false;
  }

  blockStart_.assign(ssa_.blocks.size(), 0);
  for (size_t orderIndex = 0; orderIndex < plan_.order.size(); ++orderIndex) {
    if (!emitBlock(orderIndex, error)) {
      return false;
    }
  }
  for (const Fixup &fixup : fixups_) {
    out_.instructions[fixup.instruction].imm =
        fixup.block == SsaNoBlock ? out_.instructions.size() : blockStart_[fixup.block];
  }
  return true;
}

} // namespace

bool convertSsaFunctionToPsir(const SsaFunction &ssa, IrFunction &out, std::string &error) {
  out = {};
  FunctionWriter writer(ssa, out);
  return writer.write(error);
}

bool convertSsaToPsir(const SsaModule &ssa, IrModule &out, std::string &error) {
  out = {};
  out.schemaVersion = ssa.schemaVersion;
  out.entryIndex = ssa.entryIndex;
  out.stringTable = ssa.stringTable;
  out.structLayouts = ssa.structLayouts;
  out.instructionSourceMap = ssa.instructionSourceMap;
  out.hostImports = ssa.hostImports;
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
