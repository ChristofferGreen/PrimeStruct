#include "primec/ir/ssa/SsaToPsir.h"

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
    return slotBase_ + value;
  }
  void emit(IrOpcode op, uint64_t imm, uint32_t debugId, bool isStringLiteral = false);
  void emitLoad(SsaValueId value, uint32_t debugId);
  void emitStore(SsaValueId value, uint32_t debugId);
  void emitJump(SsaBlockId target, uint32_t debugId);
  void emitEdge(const SsaBranchTarget &target, uint32_t debugId);
  void emitInstruction(const SsaInstruction &instruction);
  void emitTerminator(size_t blockIndex);

  const SsaFunction &ssa_;
  IrFunction &out_;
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

void FunctionWriter::emitLoad(SsaValueId value, uint32_t debugId) {
  emit(IrOpcode::LoadLocal, slotOf(value), debugId);
}

void FunctionWriter::emitStore(SsaValueId value, uint32_t debugId) {
  emit(IrOpcode::StoreLocal, slotOf(value), debugId);
}

void FunctionWriter::emitJump(SsaBlockId target, uint32_t debugId) {
  fixups_.push_back({out_.instructions.size(), target});
  emit(IrOpcode::Jump, 0, debugId);
}

// The arguments go on the operand stack first and into the parameter slots from the last parameter down, so an argument
// that is itself a parameter of the target is read before any slot changes.
void FunctionWriter::emitEdge(const SsaBranchTarget &target, uint32_t debugId) {
  for (const SsaValueId arg : target.args) {
    emitLoad(arg, debugId);
  }
  const std::vector<SsaValueId> &params = ssa_.blocks[target.block].params;
  for (size_t index = params.size(); index > 0; --index) {
    emitStore(params[index - 1], debugId);
  }
}

void FunctionWriter::emitInstruction(const SsaInstruction &instruction) {
  for (const SsaValueId operand : instruction.operands) {
    emitLoad(operand, instruction.debugId);
  }
  if (instruction.kind == SsaInstructionKind::Op) {
    emit(instruction.op, instruction.imm, instruction.debugId, instruction.isStringLiteral);
  }
  if (instruction.result != SsaNoValue) {
    emitStore(instruction.result, instruction.debugId);
  }
}

void FunctionWriter::emitTerminator(size_t blockIndex) {
  const SsaTerminator &terminator = ssa_.blocks[blockIndex].terminator;
  const uint32_t debugId = terminator.debugId;
  const SsaBlockId next = static_cast<SsaBlockId>(blockIndex + 1);
  switch (terminator.kind) {
  case SsaTerminatorKind::Br:
    emitEdge(terminator.onTrue, debugId);
    if (terminator.onTrue.block != next) {
      emitJump(terminator.onTrue.block, debugId);
    }
    break;
  case SsaTerminatorKind::CondBr: {
    emitLoad(terminator.value, debugId);
    const size_t zeroJump = out_.instructions.size();
    emit(IrOpcode::JumpIfZero, 0, debugId);
    emitEdge(terminator.onTrue, debugId);
    emitJump(terminator.onTrue.block, debugId);
    out_.instructions[zeroJump].imm = out_.instructions.size();
    emitEdge(terminator.onFalse, debugId);
    if (terminator.onFalse.block != next) {
      emitJump(terminator.onFalse.block, debugId);
    }
    break;
  }
  case SsaTerminatorKind::Ret:
    emitLoad(terminator.value, debugId);
    emit(returnOpcode(ssa_.returnType), 0, debugId);
    break;
  case SsaTerminatorKind::RetVoid:
    emit(IrOpcode::ReturnVoid, 0, debugId);
    break;
  case SsaTerminatorKind::Trap:
    emit(IrOpcode::Trap, terminator.imm, debugId);
    break;
  case SsaTerminatorKind::End:
    if (blockIndex + 1 < ssa_.blocks.size()) {
      emitJump(SsaNoBlock, debugId);
    }
    break;
  case SsaTerminatorKind::None:
    break;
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
  slotBase_ = usedSlots;
  if (slotBase_ + ssa_.values.size() >= std::numeric_limits<uint32_t>::max()) {
    error = "function " + ssa_.name + " has too many values for local slots";
    return false;
  }

  blockStart_.assign(ssa_.blocks.size(), 0);
  for (size_t blockIndex = 0; blockIndex < ssa_.blocks.size(); ++blockIndex) {
    const SsaBlock &block = ssa_.blocks[blockIndex];
    blockStart_[blockIndex] = out_.instructions.size();
    if (blockIndex == 0) {
      // The caller leaves the arguments on the operand stack, the first one deepest.
      for (size_t index = block.params.size(); index > 0; --index) {
        emitStore(block.params[index - 1], 0);
      }
    }
    for (const SsaInstruction &instruction : block.instructions) {
      emitInstruction(instruction);
    }
    emitTerminator(blockIndex);
  }
  for (const Fixup &fixup : fixups_) {
    out_.instructions[fixup.instruction].imm =
        fixup.block == SsaNoBlock ? out_.instructions.size() : blockStart_[fixup.block];
  }
  return true;
}

} // namespace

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
    FunctionWriter writer(ssa.functions[index], out.functions[index]);
    if (!writer.write(error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
