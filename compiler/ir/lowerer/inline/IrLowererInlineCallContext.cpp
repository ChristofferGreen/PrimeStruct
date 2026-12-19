#include "inline/IrLowererInlineCallContext.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

InlineCallContext::InlineCallContext(LowerSetupStageState &setupStage,
                                     LowerReturnEmitStageState &stateOut,
                                     const CallResolutionAdapters &callResolutionAdapters,
                                     OnErrorByDefinition *onErrorByDefPtr,
                                     const HirExprView &callExpr,
                                     const HirDefinitionView &callee,
                                     const LocalMap &callerLocals,
                                     bool requireValue,
                                     std::string &error)
    : setupStage(setupStage), stateOut(stateOut), callResolutionAdapters(callResolutionAdapters),
      callExpr(callExpr), callee(callee), callerLocals(callerLocals), requireValue(requireValue),
      error(error), onErrorByDef(*onErrorByDefPtr),
      activeInlineContext(stateOut.activeInlineContext), inlineStack(stateOut.inlineStack),
      function(setupStage.function), nextLocal(setupStage.nextLocal),
      structNames(setupStage.structNames), fileScopeStack(setupStage.fileScopeStack),
      currentOnError(setupStage.currentOnError),
      currentReturnResult(setupStage.currentReturnResult),
      realCallReservationIndex(setupStage.realCallReservationIndex),
      setupLocalsOrchestration(setupStage.setupLocalsOrchestration),
      runtimeErrorAndStringLiteralSetup(setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup),
      stringLiteralHelpers(runtimeErrorAndStringLiteralSetup.stringLiteralHelpers),
      internString(stringLiteralHelpers.internString),
      resolveStringTableTarget(stringLiteralHelpers.resolveStringTableTarget),
      runtimeErrorEmitters(runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters),
      emitArrayIndexOutOfBounds(runtimeErrorEmitters.emitArrayIndexOutOfBounds),
      bindingTypeAdapters(setupLocalsOrchestration.bindingTypeAdapters),
      isBindingMutable(bindingTypeAdapters.isBindingMutable),
      setReferenceArrayInfo(bindingTypeAdapters.setReferenceArrayInfo),
      bindingKind(bindingTypeAdapters.bindingKind),
      isStringBinding(bindingTypeAdapters.isStringBinding),
      isFileErrorBinding(bindingTypeAdapters.isFileErrorBinding),
      bindingValueKind(bindingTypeAdapters.bindingValueKind),
      structArrayInfoAdapters(setupLocalsOrchestration.structArrayInfoAdapters),
      applyStructArrayInfo(structArrayInfoAdapters.applyStructArrayInfo),
      applyStructValueInfo(setupLocalsOrchestration.applyStructValueInfo),
      getReturnInfo(setupStage.inferenceSetupBootstrap.getReturnInfo),
      resolveMethodCallDefinition(setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition),
      inferExprKind(setupStage.inferenceSetupBootstrap.inferExprKind),
      appendInstructionSourceRange(stateOut.appendInstructionSourceRange),
      pushFileScope(stateOut.pushFileScope), popFileScope(stateOut.popFileScope),
      structSlotResolutionAdapters(setupLocalsOrchestration.structSlotResolutionAdapters),
      resolveStructSlotLayout(structSlotResolutionAdapters.resolveStructSlotLayout),
      uninitializedResolutionAdapters(setupLocalsOrchestration.uninitializedResolutionAdapters),
      inferStructExprPath(uninitializedResolutionAdapters.inferStructExprPath),
      emitExpr(stateOut.emitExpr), emitStatement(stateOut.emitStatement),
      emitStringValueForCall(stateOut.emitStringValueForCall),
      allocTempLocal(stateOut.allocTempLocal),
      resolveDefinitionCall(stateOut.resolveDefinitionCall),
      structTypeResolutionAdapters(
          setupLocalsOrchestration.setupTypeAndStructTypeAdapters.structTypeResolutionAdapters),
      resolveStructTypeName(structTypeResolutionAdapters.resolveStructTypeName),
      emitStructCopySlots(stateOut.emitStructCopySlots),
      emitFileScopeCleanup(stateOut.emitFileScopeCleanup) {
}

} // namespace primec::ir_lowerer
