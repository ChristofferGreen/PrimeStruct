#pragma once

#include <cstddef>
#include <string>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// What a conversion produced, for tests and for a dump that wants to say how much typing the module needed.
struct SsaConversionStats {
  size_t functions = 0;
  size_t blocks = 0;
  size_t instructions = 0;
  size_t values = 0;
  // Cast instructions: the places where a PSIR slot that holds one type is used as another.
  size_t casts = 0;
  // Rounds of type inference the conversion ran.
  size_t rounds = 0;
};

struct SsaConversionOptions {
  // A `JumpIfZero` right after a constant push, with no other jump to it, has one outcome: the conversion follows only
  // that edge, so the arm that is never entered does not have to agree with the live one on the operand stack depth at
  // a join. The default keeps both edges, as the PSIR shows them.
  bool foldConstantBranches = false;
};

// Converts a PSIR module into typed SSA form. The module must be one the IR validator accepts; the conversion reports
// what it cannot follow (a body whose operand stack depth is not consistent, a function that returns two kinds of value)
// in `error`.
//
// Each reachable basic block of a function (primec/ir/IrCfg.h) becomes a block whose parameters are the operand stack it
// is entered with; a jump becomes a `br` or `cond_br` that passes the stack; Dup and Pop disappear into value
// references; the locals stay LoadLocal, StoreLocal and AddressOfLocal instructions. Unreachable blocks are dropped. A
// function whose first instruction is a loop target gets an entry block of its own, because the entry block of an SSA
// function has no predecessor.
//
// A PSIR slot has no type; the converted module types each value from the opcode that makes it, and from a table the
// conversion infers (what was stored in each local and passed in each parameter) where the opcode does not say. It
// repeats the conversion until the table stops changing, at most a few rounds, and every use that still disagrees with
// the type of its operand reads it through a Cast.
bool convertPsirToSsa(const IrModule &module,
                      SsaModule &out,
                      std::string &error,
                      SsaConversionStats *stats = nullptr,
                      const SsaConversionOptions &options = {});

} // namespace primec
