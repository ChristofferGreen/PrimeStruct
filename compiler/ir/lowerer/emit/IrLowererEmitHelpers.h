#pragma once

#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "flow/IrLowererScopeCleanup.h"

namespace primec::ir_lowerer {

// What the emit helpers of a lowering are built from: the setup stage (the function being built, the type and
// call adapters), the stage state they are stored in, and the scope cleanup services.
struct EmitHelperServices {
  LowerSetupStageState &setupStage;
  LowerReturnEmitStageState &state;
  std::string &error;
  const CallResolutionAdapters &callResolutionAdapters;
  const ScopeCleanupServices &scopeCleanup;
};

// Stores into `services.state` the helpers every later part of the lowering calls: temporary locals, struct slot
// copies, the owned array element helpers, file scope cleanup and the shared return exits, blocks, float literals,
// comparisons with zero, definition and Result resolution, and the string value of a call argument. The services
// and what they refer to must outlive the stored helpers.
void installEmitHelpers(const EmitHelperServices &services);

} // namespace primec::ir_lowerer
