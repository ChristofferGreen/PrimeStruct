#pragma once

#include "WasmEmitterInternal.h"

#include "primec/ir/ssa/SsaStructure.h"
#include "primec/ir/ssa/SsaToPsir.h"

#include <string>
#include <vector>

namespace primec {

// The control flow of one function as the SSA CFG structures it (primec/ir/ssa/SsaStructure.h), together with the PSIR
// layout (kept only for legacy `PRIMEC_WASM_CHECK_SSA_TYPES` cross-checking). Structured functions emit every opcode
// directly from `ssa` and `structure`.
struct WasmStructuredFunction {
  bool structured = false;
  SsaStructure structure;
  SsaPsirLayout layout;
  // The function the structure describes: its single-predecessor block parameters are forwarded
  // (forwardSinglePredecessorParameters).
  SsaFunction ssa;
};

// Converts the module to SSA, structures the functions named in `names`, and replaces each of them that can be
// structured by the PSIR of its blocks. `out[i]` describes function i; an import or a CFG the structure unit refuses
// leaves `structured` false.
void structureWasmModule(IrModule &module,
                         const std::vector<std::string> &names,
                         std::vector<WasmStructuredFunction> &out);

// Structures an existing SsaModule directly without an `SSA -> PSIR -> SSA` round-trip.
void structureWasmSsaModule(const SsaModule &ssa,
                            IrModule &outModule,
                            std::vector<WasmStructuredFunction> &out);

// Renumbers the IR locals after the parameters of a structured function so that those of one wasm type are next to
// each other, 64-bit ones first (the locals the emitter appends begin with `i32`, so the last run joins them): the
// declarations of the function need fewer runs. Both `function` (for layout) and `ssa` are renumbered,
// along with `localTypes`. Functions that take the address of a local are left ungrouped so slot order is preserved.
void groupStructuredLocalsByType(IrFunction &function,
                                 SsaFunction &ssa,
                                 std::vector<uint8_t> &localTypes);

// Emits the body of a structured function (everything after the prologue that binds the parameters) directly from
// `structured.ssa` and `structured.structure`, with types computed by `WasmEmitterSsaTypes`. Extra locals allocated by
// the structured emitter (block parameters, SSA temps, instruction scratch) are appended to `extraLocalTypes`.
// `endsInReturn` is set when the last thing the body does is end the function.
bool emitStructuredBody(const IrFunction &function,
                        const WasmStructuredFunction &structured,
                        const WasmLocalLayout &localLayout,
                        const std::vector<WasmFunctionType> &functionTypes,
                        const WasmRuntimeContext &runtime,
                        std::vector<uint8_t> &extraLocalTypes,
                        std::vector<uint8_t> &out,
                        std::string &error,
                        bool *endsInReturn);

} // namespace primec
