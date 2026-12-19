#pragma once

#include <string>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <type_traits>

#include "inline/IrLowererLowerInlineCalls.h"

namespace primec::ir_lowerer {

// What lowering one call of a definition reads and writes: the call, and the stage state under the names the
// lowering functions use for it.
struct InlineCallContext {
  InlineCallContext(LowerSetupStageState &setupStage,
                    LowerReturnEmitStageState &stateOut,
                    const CallResolutionAdapters &callResolutionAdapters,
                    OnErrorByDefinition *onErrorByDefPtr,
                    const HirExprView &callExpr,
                    const HirDefinitionView &callee,
                    const LocalMap &callerLocals,
                    bool requireValue,
                    std::string &error);

  LowerSetupStageState &setupStage;
  LowerReturnEmitStageState &stateOut;
  const CallResolutionAdapters &callResolutionAdapters;
  const HirExprView callExpr;
  const HirDefinitionView &callee;
  const LocalMap &callerLocals;
  const bool requireValue;
  std::string &error;

  OnErrorByDefinition &onErrorByDef;
  decltype((stateOut.activeInlineContext)) activeInlineContext;
  decltype((stateOut.inlineStack)) inlineStack;
  decltype((setupStage.function)) function;
  decltype((setupStage.nextLocal)) nextLocal;
  decltype((setupStage.structNames)) structNames;
  decltype((setupStage.fileScopeStack)) fileScopeStack;
  decltype((setupStage.currentOnError)) currentOnError;
  decltype((setupStage.currentReturnResult)) currentReturnResult;
  decltype((setupStage.realCallReservationIndex)) realCallReservationIndex;
  decltype((setupStage.setupLocalsOrchestration)) setupLocalsOrchestration;
  const std::remove_reference_t<decltype((
      setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup))>
      &runtimeErrorAndStringLiteralSetup;
  const std::remove_reference_t<decltype((runtimeErrorAndStringLiteralSetup.stringLiteralHelpers))>
      &stringLiteralHelpers;
  decltype((stringLiteralHelpers.internString)) internString;
  decltype((stringLiteralHelpers.resolveStringTableTarget)) resolveStringTableTarget;
  const std::remove_reference_t<decltype((runtimeErrorAndStringLiteralSetup.runtimeErrorEmitters))>
      &runtimeErrorEmitters;
  decltype((runtimeErrorEmitters.emitArrayIndexOutOfBounds)) emitArrayIndexOutOfBounds;
  const std::remove_reference_t<decltype((setupLocalsOrchestration.bindingTypeAdapters))>
      &bindingTypeAdapters;
  decltype((bindingTypeAdapters.isBindingMutable)) isBindingMutable;
  decltype((bindingTypeAdapters.setReferenceArrayInfo)) setReferenceArrayInfo;
  decltype((bindingTypeAdapters.bindingKind)) bindingKind;
  decltype((bindingTypeAdapters.isStringBinding)) isStringBinding;
  decltype((bindingTypeAdapters.isFileErrorBinding)) isFileErrorBinding;
  decltype((bindingTypeAdapters.bindingValueKind)) bindingValueKind;
  const std::remove_reference_t<decltype((setupLocalsOrchestration.structArrayInfoAdapters))>
      &structArrayInfoAdapters;
  decltype((structArrayInfoAdapters.applyStructArrayInfo)) applyStructArrayInfo;
  decltype((setupLocalsOrchestration.applyStructValueInfo)) applyStructValueInfo;
  decltype((setupStage.inferenceSetupBootstrap.getReturnInfo)) getReturnInfo;
  decltype((
      setupStage.inferenceSetupBootstrap.resolveMethodCallDefinition)) resolveMethodCallDefinition;
  decltype((setupStage.inferenceSetupBootstrap.inferExprKind)) inferExprKind;
  decltype((stateOut.appendInstructionSourceRange)) appendInstructionSourceRange;
  decltype((stateOut.pushFileScope)) pushFileScope;
  decltype((stateOut.popFileScope)) popFileScope;
  const std::remove_reference_t<decltype((setupLocalsOrchestration.structSlotResolutionAdapters))>
      &structSlotResolutionAdapters;
  decltype((structSlotResolutionAdapters.resolveStructSlotLayout)) resolveStructSlotLayout;
  const std::remove_reference_t<decltype((
      setupLocalsOrchestration.uninitializedResolutionAdapters))> &uninitializedResolutionAdapters;
  decltype((uninitializedResolutionAdapters.inferStructExprPath)) inferStructExprPath;
  decltype((stateOut.emitExpr)) emitExpr;
  decltype((stateOut.emitStatement)) emitStatement;
  decltype((stateOut.emitStringValueForCall)) emitStringValueForCall;
  decltype((stateOut.allocTempLocal)) allocTempLocal;
  decltype((stateOut.resolveDefinitionCall)) resolveDefinitionCall;
  const std::remove_reference_t<decltype((
      setupLocalsOrchestration.setupTypeAndStructTypeAdapters.structTypeResolutionAdapters))>
      &structTypeResolutionAdapters;
  decltype((structTypeResolutionAdapters.resolveStructTypeName)) resolveStructTypeName;
  decltype((stateOut.emitStructCopySlots)) emitStructCopySlots;
  decltype((stateOut.emitFileScopeCleanup)) emitFileScopeCleanup;
};

} // namespace primec::ir_lowerer
