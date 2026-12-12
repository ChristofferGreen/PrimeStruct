#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "SsaTypeTable.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrCfg.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Converts the body of one PSIR function into the blocks of an SsaFunction.
//
// The operand stack is simulated block by block: every instruction that pushes defines an SSA value, every instruction
// that pops reads the values on top of the simulated stack, Dup copies a reference and Pop drops one. The stack a block
// is entered with becomes its parameters, and a branch passes the whole stack as arguments, so no value lives on a
// stack across a block boundary. Blocks are converted in reverse post-order, which gives every block a predecessor
// converted before it; the first such predecessor decides the types of the block's parameters, and an argument of
// another type is read through a Cast when the edges are completed at the end.
//
// `module` is the PSIR module, `ssa` is the module under construction with the signature (parameter and return types)
// of every function already set, `table` is what is known about untyped parameters and slots, and `observed` receives
// what this conversion saw, for the next round of the conversion driver.
struct SsaFunctionConversion {
  const IrModule &module;
  size_t functionIndex;
  const SsaTypeTable &table;
  SsaTypeTable &observed;
  SsaModule &ssa;
  // Counts the Cast instructions the conversion inserted.
  size_t &castCount;
  // See SsaConversionOptions::foldConstantBranches.
  bool foldConstantBranches = false;
};

// Fills ssa.functions[functionIndex].blocks. Returns false with `error` for a body the conversion cannot follow (a
// block the stack depth analysis rejects, or an opcode with no instruction form in a position that needs one).
bool convertPsirFunctionBody(const SsaFunctionConversion &conversion, std::string &error);

} // namespace primec
