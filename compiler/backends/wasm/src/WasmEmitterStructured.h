#pragma once

#include "WasmEmitterInternal.h"

#include "primec/ir/ssa/SsaStructure.h"
#include "primec/ir/ssa/SsaToPsir.h"

#include <string>
#include <vector>

namespace primec {

// The control flow of one function as the SSA CFG structures it (primec/ir/ssa/SsaStructure.h), together with the PSIR
// the structure indexes: every block is a straight run of instructions that begins and ends with an empty operand
// stack, and the edges pass their arguments through local slots.
struct WasmStructuredFunction {
  bool structured = false;
  SsaStructure structure;
  SsaPsirLayout layout;
  // The function the structure and the layout describe: its single-predecessor block parameters are forwarded
  // (forwardSinglePredecessorParameters), so every value's id and PSIR slot (`layout.valueSlot`) are those of it.
  SsaFunction ssa;
};

// Converts the module to SSA, structures the functions named in `names`, and replaces each of them that can be
// structured by the PSIR of its blocks. `out[i]` describes function i; a function that cannot be structured (an import, a function that
// takes the address of a local, a CFG the structure unit refuses) keeps its PSIR and `structured` stays false, and
// the emitter reads its control flow from the jump pattern as before. A module that cannot be converted keeps all of
// its functions.
void structureWasmModule(IrModule &module,
                         const std::vector<std::string> &names,
                         std::vector<WasmStructuredFunction> &out);

// Renumbers the IR locals after the parameters of a structured function so that those of one wasm type are next to
// each other, 64-bit ones first (the locals the emitter appends begin with `i32`, so the last run joins them): the
// declarations of the function need fewer runs. `localTypes` is renumbered with them. A structured function takes no
// address of a local, so no code depends on the order of its locals.
void groupStructuredLocalsByType(IrFunction &function, std::vector<uint8_t> &localTypes);

// Emits the body of a structured function (everything after the prologue that binds the parameters): a block's code
// through the instruction emission, `block`/`loop`/`if`/`br` from the nesting of the structure. `endsInReturn` is set
// when the last thing the body does is end the function.
bool emitStructuredBody(const IrFunction &function,
                        const WasmStructuredFunction &structured,
                        WasmLocalLayout &localLayout,
                        const std::vector<WasmFunctionType> &functionTypes,
                        const WasmRuntimeContext &runtime,
                        std::vector<uint8_t> &out,
                        std::string &error,
                        bool *endsInReturn);

} // namespace primec
