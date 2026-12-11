#pragma once

#include <string>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Converts a verified SsaModule back into a PSIR module that runs the same program.
//
// This is the simple correct lowering, not an optimizing one: every SSA value gets a local slot above the slots the
// function already uses, an instruction loads its operands from their slots, runs the opcode and stores its result,
// and a branch writes its arguments into the parameter slots of the target (through the operand stack, so a swap of two
// parameters is a parallel copy) before it jumps. A Cast copies a slot. The blocks keep their order, a jump to the
// block that follows is dropped, and `end` becomes a jump to the end of the function (or nothing, for the last block).
// What it gives is a PSIR module that the VM and every PSIR backend run, which is what the corpus round-trip check
// compares against the module the SSA form was made from. Source maps are carried by the debug ids the instructions
// keep.
//
// `ssa` must pass verifySsaModule; the conversion reports a module that does not fit PSIR (a function with more
// values than a local slot index holds) in `error`.
bool convertSsaToPsir(const SsaModule &ssa, IrModule &out, std::string &error);

} // namespace primec
