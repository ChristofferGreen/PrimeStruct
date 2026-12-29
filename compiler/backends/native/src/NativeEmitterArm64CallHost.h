#pragma once

#include "NativeEmitterEmitInternal.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace primec::native_emitter {

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
void planArm64RegisterAllocation(const IrModule &module,
                                 const SsaModule *ssa,
                                 const Arm64Emitter &emitter,
                                 bool argRegsFree,
                                 std::vector<RegAllocFunctionPlan> &regAllocPlans,
                                 std::vector<IrFunction> &opStreams,
                                 std::vector<bool> &registerAllocated,
                                 NativeEmitterInstrumentation *instrumentation);

bool emitArm64CallHost(Arm64Emitter &emitter,
                       const IrModule &module,
                       const IrInstruction &inst,
                       const NativeEmitterFunctionLayout &layout,
                       uint64_t stringTableOffsetDelta,
                       std::vector<size_t> &stringTableFixups,
                       NativeEmitterHostImports &hostImports,
                       std::string &error);
#endif

} // namespace primec::native_emitter
