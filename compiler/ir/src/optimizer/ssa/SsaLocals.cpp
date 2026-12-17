#include "SsaLocals.h"

namespace primec::ir_opt {

IrLocalEscapeInfo ssaLocalEscape(const SsaFunction &function) {
  // The escape analysis reads only the local instructions; hand it those.
  IrFunction locals;
  for (const SsaBlock &block : function.blocks) {
    for (const SsaInstruction &instruction : block.instructions) {
      if (instruction.kind != SsaInstructionKind::Op) {
        continue;
      }
      switch (instruction.op) {
      case IrOpcode::LoadLocal:
      case IrOpcode::StoreLocal:
      case IrOpcode::AddressOfLocal:
      case IrOpcode::AddressOfLocalBytes:
      case IrOpcode::FileReadByte: {
        IrInstruction copy;
        copy.op = instruction.op;
        copy.imm = instruction.imm;
        locals.instructions.push_back(copy);
        break;
      }
      default:
        break;
      }
    }
  }
  return analyzeIrLocalEscape(locals);
}

} // namespace primec::ir_opt
