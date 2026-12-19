#include "flow/IrLowererTryContext.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

TryContext::TryContext(LowerSetupStageState &setupStageIn,
                       LowerReturnEmitStageState &stateOutIn,
                       const CallResolutionAdapters &callResolutionAdaptersIn,
                       SumHelpersContext &sumHelpersIn,
                       const HirExprView &exprIn,
                       const LocalMap &localsInIn,
                       std::string &errorIn)
    : setupStage(setupStageIn), stateOut(stateOutIn),
      callResolutionAdapters(callResolutionAdaptersIn), sumHelpers(sumHelpersIn), expr(exprIn),
      localsIn(localsInIn), error(errorIn), function(setupStageIn.function),
      nextLocal(setupStageIn.nextLocal), structFieldInfoByName(setupStageIn.structFieldInfoByName),
      defMap(setupStageIn.defMap), onErrorTempCounter(setupStageIn.onErrorTempCounter),
      currentOnError(setupStageIn.currentOnError),
      currentReturnResult(setupStageIn.currentReturnResult),
      activeInlineContext(stateOutIn.activeInlineContext),
      emitInlineDefinitionCall(stateOutIn.emitInlineDefinitionCall),
      emitFileScopeCleanupAll(stateOutIn.emitFileScopeCleanupAll),
      fileScopeStack(setupStageIn.fileScopeStack),
      emitFileScopeCleanup(stateOutIn.emitFileScopeCleanup),
      setupLocalsOrchestration(setupStageIn.setupLocalsOrchestration),
      returnsVoid(setupStageIn.setupLocalsOrchestration.entryReturnConfig.returnsVoid),
      getReturnInfo(setupStageIn.inferenceSetupBootstrap.getReturnInfo),
      resolveMethodCallDefinition(setupStageIn.inferenceSetupBootstrap.resolveMethodCallDefinition),
      inferExprKind(setupStageIn.inferenceSetupBootstrap.inferExprKind),
      resolveStructSlotLayout(setupStageIn.setupLocalsOrchestration.structSlotResolutionAdapters
                                  .resolveStructSlotLayout),
      inferStructExprPath(setupStageIn.setupLocalsOrchestration.uninitializedResolutionAdapters
                              .inferStructExprPath),
      emitExpr(stateOutIn.emitExpr), allocTempLocal(stateOutIn.allocTempLocal),
      resolveDefinitionCall(stateOutIn.resolveDefinitionCall),
      emitStructCopyFromPtrs(stateOutIn.emitStructCopyFromPtrs),
      resolveStructTypeName(setupStageIn.setupLocalsOrchestration.setupTypeAndStructTypeAdapters
                                .structTypeResolutionAdapters.resolveStructTypeName) {
}

void TryContext::emitNestedScopeCleanupForInlineExit(const InlineContext &context) const {
  for (size_t depth = fileScopeStack.size(); depth > context.bodyScopeDepth; --depth) {
    emitFileScopeCleanup(fileScopeStack[depth - 1]);
  }
}

} // namespace primec::ir_lowerer
