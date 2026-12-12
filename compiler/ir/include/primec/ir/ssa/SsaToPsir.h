#pragma once

#include <string>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Converts a verified SsaModule back into a PSIR module that runs the same program.
//
// PSIR evaluates an expression on its operand stack, so the conversion keeps a value there when its one reader finds it
// on top of the stack (the way the PSIR it came from did) and gives a local slot, above the slots the function already
// uses, to every other value: it is stored where it is made and loaded where it is read. Slots of values that live in
// one block are shared. A block's parameters arrive on the operand stack, the first one deepest, and the ones that do
// not stay there are stored as the block begins; a branch pushes its arguments and jumps, and a conditional branch whose
// two edges pass different arguments pushes each edge's arguments after the test. Instructions keep their order. A value
// nobody reads is popped. A Cast copies nothing. The blocks keep their order, blocks no path from the entry reaches are
// left out, a jump to the block that follows is dropped, and `end` becomes a jump to the end of the function (or nothing,
// for the last block). Source maps are carried by the debug ids the instructions keep.
//
// `ssa` must pass verifySsaModule; the conversion reports a module that does not fit PSIR (a function with more
// values than a local slot index holds) in `error`.
bool convertSsaToPsir(const SsaModule &ssa, IrModule &out, std::string &error);

// The same for one function, which is how an optimizer writes back the functions it changed. The function needs nothing
// of the module around it.
bool convertSsaFunctionToPsir(const SsaFunction &ssa, IrFunction &out, std::string &error);

} // namespace primec
