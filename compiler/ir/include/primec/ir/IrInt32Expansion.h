#pragma once

#include "primec/ir/Ir.h"

namespace primec {

// The I64 form of an I32 arithmetic opcode (AddI32 is AddI64, and so on), or `op` itself for any other opcode.
IrOpcode irInt32ArithmeticWideForm(IrOpcode op);

// True when a function of `module` has an I32 add, sub, mul, div or negate.
bool irModuleHasInt32Arithmetic(const IrModule &module);

// Replaces each AddI32, SubI32, MulI32, DivI32 and NegI32 by the I64 form of the opcode followed by ConvertI64ToI32
// (the low 32 bits, sign-extended), for a backend whose arithmetic instructions work on the whole 64-bit slot. The
// result is the canonical i32 slot the I32 opcode defines (primec/ir/IrPureSemantics.h); jump targets are renumbered.
void expandInt32Arithmetic(IrModule &module);

} // namespace primec
