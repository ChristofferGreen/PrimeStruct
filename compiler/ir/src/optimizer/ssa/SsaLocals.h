#pragma once

#include "primec/ir/IrLocalEscape.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::ir_opt {

// Which local slots of `function` can be reached through memory (see primec/ir/IrLocalEscape.h), read off the local
// instructions of the SSA form.
IrLocalEscapeInfo ssaLocalEscape(const SsaFunction &function);

// True for the instructions that write the local their immediate names: StoreLocal and FileReadByte.
inline bool ssaWritesLocal(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op &&
         (instruction.op == IrOpcode::StoreLocal || instruction.op == IrOpcode::FileReadByte);
}

inline bool ssaIsLocalLoad(const SsaInstruction &instruction) {
  return instruction.kind == SsaInstructionKind::Op && instruction.op == IrOpcode::LoadLocal;
}

} // namespace primec::ir_opt
