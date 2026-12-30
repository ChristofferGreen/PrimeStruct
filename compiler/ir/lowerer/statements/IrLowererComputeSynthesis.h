#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererSharedTypes.h"
#include "pipeline/IrLowererLowerStatementsCallsStage.h"
#include "primec/ir/Ir.h"
#include "statements/IrLowererComputeLowerContext.h"

namespace primec::ir_lowerer {

using FinalizeComputeFunctionMetadataFn =
    std::function<void(IrFunction &, const LocalMap &, const std::vector<IrValueType> &)>;

bool parseComputeWorkgroupSize(const HirDefinitionView &def,
                               uint32_t &wxOut,
                               uint32_t &wyOut,
                               uint32_t &wzOut);

bool extractComputeKernelParams(const HirDefinitionView &def,
                                std::vector<IrComputeParamInfo> &paramsOut);

void emitAtomicAddBoundsCheckedBody(const HirExprView &stmt,
                                    const LocalMap &localsIn,
                                    bool isFloat,
                                    LocalInfo::ValueKind indexKind,
                                    const ExprLocalsPredicateFn &emitExpr,
                                    const Int32ProviderFn &allocTempLocal,
                                    std::vector<IrInstruction> &instructions,
                                    bool &okOut);

// Synthesizes GPU helper stubs (`/__ps_gpu_sync`, `/__ps_gpu_atomic_add_f32`,
// `/__ps_gpu_atomic_add_i32`), standalone `[compute]` kernels for Metal MSL
// translation, and dispatch wrapper functions containing the CPU triple-loop
// fallback. Patches all tagged GPU CallVoid placeholders in `input.outModule`.
bool synthesizeComputeAndGpuHelpers(const LowerStatementsCallsStageInput &input,
                                    ComputeLowerContext &computeCtx,
                                    const FinalizeComputeFunctionMetadataFn &finalizeMetadata,
                                    std::string &errorOut);

} // namespace primec::ir_lowerer
