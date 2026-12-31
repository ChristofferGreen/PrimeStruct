#pragma once

#include "primec/ir/Ir.h"
#include "primec/support/GpuMathOps.h"

#include <array>
#include <cstdint>

namespace primec::ir_lowerer {

// Synthesizes pure `effects(none)` f32 IR fallback helper functions (`/__ps_gpu_math_<op>`)
// for every GPU math op whose bit is set in `usedMask`. These execute accurately on the
// PrimeStruct VM, host C++, and `PRIMESTRUCT_GPU=cpu`, while `IrToOptCppComputeMsl`
// recognizes calls to them and emits 1-cycle `metal::<op>(...)` intrinsics.
void synthesizeGpuMathHelpers(IrModule &outModule,
                              uint32_t usedMask,
                              std::array<uint64_t, static_cast<size_t>(GpuMathOp::Count)> &fnIndicesOut);

} // namespace primec::ir_lowerer
