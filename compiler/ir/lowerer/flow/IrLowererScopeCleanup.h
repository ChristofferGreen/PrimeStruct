#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// What the cleanup of the lowerer's scopes needs: the function being emitted, the drop entries and open scopes of the
// set-up state, and the struct and inline-call emitters. Built once per lowering; the emitters are references because
// the lowerer assigns them after the services exist.
struct ScopeCleanupServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  SumHelpersContext &sumHelpers;
  const ResolveStructSlotLayoutFn &resolveStructSlotLayout;
  const Int32ProviderFn &allocTempLocal;
  const LowerReturnEmitInlineDefinitionCallFn &emitInlineDefinitionCall;
};

// Destroys each element of the builtin vector record `entry` owns and frees its data buffer.
bool emitBuiltinVectorDropEntry(const LowerSetupStageState::DropEntry &entry,
                                const ScopeCleanupServices &services);

// Destroys the owning local of `entry` when its drop flag is still set, then clears the flag, so a cleanup that runs
// again on another exit path is a no-op.
bool emitDropEntryCleanup(const LowerSetupStageState::DropEntry &entry,
                          const ScopeCleanupServices &services);

// Cleans up one scope, last declaration first.
void emitScopeCleanup(const std::vector<int32_t> &scopeRef, const ScopeCleanupServices &services);

// Cleans up every open scope, innermost first.
void emitAllScopesCleanup(const ScopeCleanupServices &services);

} // namespace primec::ir_lowerer
