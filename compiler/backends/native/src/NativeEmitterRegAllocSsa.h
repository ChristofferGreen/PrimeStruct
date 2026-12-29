#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "NativeEmitterRegAlloc.h"
#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::native_emitter {

// The register allocation plan of an SsaFunction (NativeEmitterRegAlloc.h describes the plan itself).
//
// The plan is built from the SSA values, not from a simulation of the PSIR operand stack: an SSA value is a plan value,
// a block parameter is a value written by the edge moves of the branches into its block, a constant is an immediate, a
// Cast names the value it reinterprets, and a local no memory access reaches (primec/ir/IrLocalEscape.h) is held in
// values that the edge moves carry from block to block, as the PSIR front end does for the same function.
//
// Plan entries are keyed by a position in a flat view of the function (`opStream`): the blocks that the entry block
// reaches, in block id order, each as its instructions (one position per instruction that is not a Cast) and then the
// instruction its terminator stands for. A `Br` to the block that follows adds no position (it falls through), a `CondBr`
// is a `JumpIfZero` to its false target followed, unless the true target follows, by a `Jump` to it (a folded entry: the
// emitter's handling of the `JumpIfZero` covers it), `Ret`
// and `RetVoid` are the return of the function's type, `Trap` is a `Trap` and `End` is a jump to the end of the function
// unless it is the last block. `Jump` and `JumpIfZero` carry the first position of their target block. A block that would
// otherwise be empty gets the jump anyway, so every plan block owns at least one position and a position names one block.
//
// A `CondBr` whose two edges go to one block is a plain branch when the edges pass the same arguments and is reported
// unsupported otherwise (the plan finds an edge by its successor). The edges of a `CondBr` block are the false edge (taken
// when the condition is zero), then the true edge.
struct RegAllocSsaPosition {
  static constexpr uint32_t Terminator = 0xFFFFFFFFu;
  SsaBlockId block = SsaNoBlock;
  // The index of the instruction in the block, or `Terminator`.
  uint32_t instruction = Terminator;
};

struct RegAllocSsaPlan {
  RegAllocFunctionPlan plan;
  // Entry `irIndex` of the plan is a position of this function: its instruction has the opcode and immediate of the SSA
  // instruction (or the terminator's stand-in) there. It reads no operand stack; the entries name the values.
  IrFunction opStream;
  // Plan block index to SsaBlockId, and stream position to where the instruction came from.
  std::vector<SsaBlockId> blockIds;
  std::vector<RegAllocSsaPosition> positions;
  // Indexed by SSA value id: the plan value that holds it (the canonical one, which has the location), or
  // `SsaNoValue` for a value of a block no path reaches.
  std::vector<uint32_t> valueOf;
};

// Plans `function` over the registers in `pool`; `floatRegisters` and `promoteLocals` are those of
// planNativeRegisterAllocation. Returns false, with a reason in `error`, for a function the plan cannot describe: the
// caller then emits it the template way.
bool planNativeRegisterAllocationFromSsa(
    const SsaFunction &function,
    const std::vector<uint8_t> &pool,
    RegAllocSsaPlan &out,
    std::string &error,
    bool promoteLocals = true,
    const RegAllocFloatRegisters &floatRegisters = X64RegAllocFloatRegisters,
    const RegAllocSimdRegisters &simdRegisters = NoRegAllocSimdRegisters);

// Plans function `functionIndex` of `module` for arm64: from the SSA function of the same index when `ssa` has one that
// matches, and from the PSIR of the module otherwise. `opStream` is then the flat view the plan's entries name
// positions of, and stays empty when the plan came from PSIR.
bool planNativeFunction(const IrModule &module,
                        const SsaModule *ssa,
                        size_t functionIndex,
                        const std::vector<uint8_t> &pool,
                        RegAllocFunctionPlan &plan,
                        IrFunction &opStream,
                        std::string &error,
                        const RegAllocFloatRegisters &floatRegisters,
                        const RegAllocSimdRegisters &simdRegisters = NoRegAllocSimdRegisters);

} // namespace primec::native_emitter
