#include "inline/IrLowererLowerInlineCalls.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "inline/IrLowererInlineBuiltinHelperCalls.h"
#include "inline/IrLowererInlineCallContext.h"
#include "inline/IrLowererInlineExpansion.h"
#include "inline/IrLowererInlineForeignCall.h"
#include "inline/IrLowererInlineHostCall.h"
#include "inline/IrLowererInlineIntrinsicCalls.h"
#include "inline/IrLowererInlineRealCall.h"
#include "calls/IrLowererFunctionAddress.h"
#include "strings/IrLowererStringPushMarks.h"
#include "collections/IrLowererCollectionRecordShapes.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "inline/IrLowererLowerInlineCallActiveContextStep.h"
#include "inline/IrLowererLowerInlineCallCleanupStep.h"
#include "inline/IrLowererLowerInlineCallContextSetupStep.h"
#include "inline/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "inline/IrLowererLowerInlineCallReturnValueStep.h"
#include "inline/IrLowererLowerInlineCallStatementStep.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/semantics/ExternDefinitions.h"
#include "primec/semantics/HostDefinitions.h"
#include "primec/semantics/ImportedDefinitions.h"
#include "core/IrLowererLocalDebugNames.h"
#include "primec/support/SourceLocationMapper.h"

#include <limits>
#include <optional>

namespace primec::ir_lowerer {
using count_access_detail::isCollectionVectorConstructor;
using count_access_detail::isInternalSoaMetadataInlineHelper;
using count_access_detail::isInternalSoaMetadataOwner;

bool emitInlineDefinitionCallImpl(LowerSetupStageState &setupStage,
                                  LowerReturnEmitStageState &stateOut,
                                  const CallResolutionAdapters &callResolutionAdapters,
                                  DiagnosticSinkReport *diagnosticInfo,
                                  OnErrorByDefinition *onErrorByDefPtr,
                                  const HirExprView &callExpr,
                                  const HirDefinitionView &callee,
                                  const LocalMap &callerLocals,
                                  bool requireValue,
                                  std::string &error) {
  InlineCallContext callContext(setupStage,
                                stateOut,
                                callResolutionAdapters,
                                onErrorByDefPtr,
                                callExpr,
                                callee,
                                callerLocals,
                                requireValue,
                                error);
  if (isFunctionAddressDefinition(callee)) {
    return lowerFunctionAddressCall(
        callee, setupStage, callContext.function.instructions, requireValue, error);
  }
  if (const std::optional<bool> emitted = tryEmitInlineIntrinsicCall(callContext);
      emitted.has_value()) {
    return *emitted;
  }
  if (isHostDefinition(callee)) {
    return emitInlineHostCall(callContext);
  }
  if (semantics::isExternDefinition(callee.toDefinition())) {
    return emitInlineForeignCall(callContext);
  }
  std::optional<uint64_t> addressAbiCallImm;
  if (!prepareRealCall(callContext, addressAbiCallImm)) {
    return false;
  }
  if (const std::optional<bool> emitted = tryEmitScalarAbiRealCall(callContext, addressAbiCallImm);
      emitted.has_value()) {
    return *emitted;
  }
  if (const std::optional<bool> emitted = tryEmitInlineBuiltinHelperCall(callContext);
      emitted.has_value()) {
    return *emitted;
  }
  InlineExpansion expansion(callContext, diagnosticInfo, addressAbiCallImm);
  return expansion.run();
}

} // namespace primec::ir_lowerer
