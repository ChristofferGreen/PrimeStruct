#include "IrLowererLowerInlineCalls.h"
#include "IrLowererInlineBuiltinHelperCalls.h"
#include "IrLowererInlineCallContext.h"
#include "IrLowererInlineExpansion.h"
#include "IrLowererInlineHostCall.h"
#include "IrLowererInlineIntrinsicCalls.h"
#include "IrLowererInlineRealCall.h"
#include "IrLowererFunctionAddress.h"
#include "strings/IrLowererStringPushMarks.h"
#include "IrLowererCollectionRecordShapes.h"
#include "IrLowererCountAccessClassifiers.h"
#include "IrLowererLowerSumHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "IrLowererInlineCallContextHelpers.h"
#include "IrLowererInlineParamHelpers.h"
#include "IrLowererInlineStructArgHelpers.h"
#include "IrLowererLowerInlineCallActiveContextStep.h"
#include "IrLowererLowerInlineCallCleanupStep.h"
#include "IrLowererLowerInlineCallContextSetupStep.h"
#include "IrLowererLowerInlineCallGpuLocalsStep.h"
#include "IrLowererLowerInlineCallReturnValueStep.h"
#include "IrLowererLowerInlineCallStatementStep.h"
#include "IrLowererOwnedArrayLocal.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "IrLowererSetupTypeCollectionHelpers.h"
#include "IrLowererSetupTypeHelpers.h"
#include "IrLowererStructLayoutHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "IrLowererVectorRecordLayoutHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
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
                                  const Expr &callExpr,
                                  const Definition &callee,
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
