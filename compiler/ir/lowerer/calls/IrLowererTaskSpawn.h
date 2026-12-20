#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirDefinitionView.h"
#include <string>

#include "core/IrLowererRecursionAnalysis.h"
#include "pipeline/IrLowererLowerSetupStage.h"

namespace primec::ir_lowerer {

// `[spawn] f(...)` on the targets whose runtime runs tasks (the vm target, serialized bytecode and the optimized C++
// emitter, docs/spec/vm-design.md, Tasks): f becomes a real call that TaskSpawn starts when a real call takes its
// parameters and result and none of them names a place of the spawner; `shapeOut` says how each crosses to the task.
// Otherwise `reasonOut` says why the spawned call runs inline, which is a legal schedule.
bool taskSpawnRunsOnScheduler(const HirDefinitionView &callee,
                              const LowerSetupStageState &setupStage,
                              TaskSpawnShape &shapeOut,
                              std::string &reasonOut);

// The reservation index of `callee` as a real call, reserving it first if no call site has: TaskSpawn needs the
// function even when every plain call of it is inlined. TaskSpawn takes `(1 << 32) | index` until the function table
// is final.
uint64_t reserveTaskSpawnTarget(LowerSetupStageState &setupStage, const HirDefinitionView &callee);

} // namespace primec::ir_lowerer
