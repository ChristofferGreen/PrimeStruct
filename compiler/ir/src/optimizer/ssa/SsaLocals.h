#pragma once

#include "primec/ir/ssa/SsaLocalEscape.h"

namespace primec::ir_opt {

using primec::ssaLocalEscape;

// True for the instructions that write the local their immediate names: StoreLocal and FileReadByte.
inline bool ssaWritesLocal(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op &&
         (instruction.op == IrOpcode::StoreLocal || instruction.op == IrOpcode::FileReadByte);
}

inline bool ssaIsLocalLoad(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op && instruction.op == IrOpcode::LoadLocal;
}

} // namespace primec::ir_opt
