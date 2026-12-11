#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

StatementServices::StatementServices(LowerSetupStageState &setupStageIn,
                                     LowerReturnEmitStageState &stateOutIn,
                                     SumHelpersContext &sumHelpersIn,
                                     std::string &errorIn,
                                     const StatementHelpers &helpersIn)
    : helpers(helpersIn), setupStage(setupStageIn), stateOut(stateOutIn), error(errorIn),
      sumHelpers(sumHelpersIn),
      callResolutionAdapters(
          setupStageIn.setupLocalsOrchestration.entryCallOnErrorSetup.callResolutionAdapters),
      semanticProgram(callResolutionAdapters.semanticProgram), defMap(setupStageIn.defMap),
      structNames(setupStageIn.structNames), function(setupStageIn.function),
      sawReturn(setupStageIn.sawReturn), nextLocal(setupStageIn.nextLocal),
      fileScopeStack(setupStageIn.fileScopeStack),
      currentReturnResult(setupStageIn.currentReturnResult),
      returnsVoid(setupStageIn.setupLocalsOrchestration.entryReturnConfig.returnsVoid),
      realCallStructReturnLocal(
          setupStageIn.setupLocalsOrchestration.entryReturnConfig.realCallStructReturnLocal),
      activeInlineContext(stateOutIn.activeInlineContext),
      isBindingMutable(setupStageIn.setupLocalsOrchestration.bindingTypeAdapters.isBindingMutable),
      setReferenceArrayInfo(
          setupStageIn.setupLocalsOrchestration.bindingTypeAdapters.setReferenceArrayInfo),
      bindingKind(setupStageIn.setupLocalsOrchestration.bindingTypeAdapters.bindingKind),
      hasExplicitBindingTypeTransform(stateOutIn.hasExplicitBindingTypeTransform),
      isStringBinding(setupStageIn.setupLocalsOrchestration.bindingTypeAdapters.isStringBinding),
      isFileErrorBinding(
          setupStageIn.setupLocalsOrchestration.bindingTypeAdapters.isFileErrorBinding),
      bindingValueKind(setupStageIn.setupLocalsOrchestration.bindingTypeAdapters.bindingValueKind),
      valueKindFromTypeName(setupStageIn.setupLocalsOrchestration.setupTypeAndStructTypeAdapters
                                .valueKindFromTypeName),
      resolveStructTypeName(setupStageIn.setupLocalsOrchestration.setupTypeAndStructTypeAdapters
                                .structTypeResolutionAdapters.resolveStructTypeName),
      applyStructArrayInfo(
          setupStageIn.setupLocalsOrchestration.structArrayInfoAdapters.applyStructArrayInfo),
      applyStructValueInfo(setupStageIn.setupLocalsOrchestration.applyStructValueInfo),
      resolveStructSlotLayout(setupStageIn.setupLocalsOrchestration.structSlotResolutionAdapters
                                  .resolveStructSlotLayout),
      resolveStructFieldSlot(setupStageIn.setupLocalsOrchestration.structSlotResolutionAdapters
                                 .resolveStructFieldSlot),
      resolveUninitializedTypeInfo(
          setupStageIn.setupLocalsOrchestration.uninitializedResolutionAdapters
              .resolveUninitializedTypeInfo),
      resolveUninitializedStorage(setupStageIn.setupLocalsOrchestration
                                      .uninitializedResolutionAdapters.resolveUninitializedStorage),
      inferStructExprPath(setupStageIn.setupLocalsOrchestration.uninitializedResolutionAdapters
                              .inferStructExprPath),
      getReturnInfo(setupStageIn.inferenceSetupBootstrap.getReturnInfo),
      inferExprKind(setupStageIn.inferenceSetupBootstrap.inferExprKind),
      inferArrayElementKind(setupStageIn.inferenceSetupBootstrap.inferArrayElementKind),
      resolveMethodCallDefinition(setupStageIn.inferenceSetupBootstrap.resolveMethodCallDefinition),
      resolveExprPath(callResolutionAdapters.resolveExprPath),
      isEntryArgsName(
          setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.classifiers.isEntryArgsName),
      isArrayCountCall(
          setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.classifiers.isArrayCountCall),
      isStringCountCall(setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.classifiers
                            .isStringCountCall),
      isVectorCapacityCall(setupStageIn.setupLocalsOrchestration.entryCountAccessSetup.classifiers
                               .isVectorCapacityCall),
      internString(setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
                       .stringLiteralHelpers.internString),
      emitArrayIndexOutOfBounds(
          setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
              .runtimeErrorEmitters.emitArrayIndexOutOfBounds),
      emitVectorCapacityExceeded(
          setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
              .runtimeErrorEmitters.emitVectorCapacityExceeded),
      emitVectorPopOnEmpty(setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
                               .runtimeErrorEmitters.emitVectorPopOnEmpty),
      emitVectorIndexOutOfBounds(
          setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
              .runtimeErrorEmitters.emitVectorIndexOutOfBounds),
      emitVectorReserveNegative(
          setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
              .runtimeErrorEmitters.emitVectorReserveNegative),
      emitVectorReserveExceeded(
          setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
              .runtimeErrorEmitters.emitVectorReserveExceeded),
      emitLoopCountNegative(setupStageIn.setupLocalsOrchestration.runtimeErrorAndStringLiteralSetup
                                .runtimeErrorEmitters.emitLoopCountNegative),
      emitExpr(stateOutIn.emitExpr), emitStatement(stateOutIn.emitStatement),
      emitInlineDefinitionCall(stateOutIn.emitInlineDefinitionCall),
      allocTempLocal(stateOutIn.allocTempLocal),
      emitStructCopyFromPtrs(stateOutIn.emitStructCopyFromPtrs),
      emitStructCopySlots(stateOutIn.emitStructCopySlots),
      emitFileScopeCleanup(stateOutIn.emitFileScopeCleanup),
      emitFileScopeCleanupAll(stateOutIn.emitFileScopeCleanupAll),
      pushFileScope(stateOutIn.pushFileScope), popFileScope(stateOutIn.popFileScope),
      emitBlock(stateOutIn.emitBlock), emitPrintArg(stateOutIn.emitPrintArg),
      resolveDefinitionCall(stateOutIn.resolveDefinitionCall),
      isTemporaryStructCopySource(stateOutIn.isTemporaryStructCopySource),
      returnedArrayHoistInput(helpers.returnedArrayHoistInput),
      scopeCleanupServices(helpers.scopeCleanupServices),
      isPlaceInStatementVectorTemporary(helpers.isPlaceInStatementVectorTemporary),
      discardedTemporaryStructPath(helpers.discardedTemporaryStructPath),
      discardedTemporarySumPath(helpers.discardedTemporarySumPath),
      emitBuiltinVectorDrop(helpers.emitBuiltinVectorDrop),
      emitBuiltinVectorSlotInit(helpers.emitBuiltinVectorSlotInit),
      emitPushedVectorCopy(helpers.emitPushedVectorCopy),
      resolveDroppedVectorElementStructPath(helpers.resolveDroppedVectorElementStructPath),
      emitStructDestroyFromPtr(helpers.emitStructDestroyFromPtr),
      bindingLocalInfoServices{callResolutionAdapters,
                               error,
                               defMap,
                               isBindingMutable,
                               hasExplicitBindingTypeTransform,
                               resolveMethodCallDefinition,
                               resolveDefinitionCall,
                               getReturnInfo,
                               inferExprKind,
                               inferStructExprPath,
                               resolveStructTypeName,
                               resolveStructSlotLayout,
                               setReferenceArrayInfo,
                               applyStructArrayInfo,
                               applyStructValueInfo,
                               isFileErrorBinding,
                               valueKindFromTypeName},
      taskSpawnBindingServices{setupStage,
                               error,
                               sumHelpers,
                               resolveDefinitionCall,
                               resolveMethodCallDefinition,
                               emitExpr,
                               emitStatement,
                               allocTempLocal,
                               isTemporaryStructCopySource,
                               resolveStructSlotLayout},
      returnPrepServices{
          sumHelpers,
          defMap,
          resolveStructTypeName,
          resolveStructSlotLayout,
          emitStructCopySlots,
          emitStructCopyFromPtrs,
          [this]() { return allocTempLocal(); },
          emitInlineDefinitionCall,
          [this](const Expr &e, const LocalMap &m) { return emitExpr(e, m); },
          [this](const Expr &e, const LocalMap &m) { return isTemporaryStructCopySource(e, m); },
          [this](const Expr &e, const LocalMap &m) { return inferStructExprPath(e, m); }},
      loopStatementServices{setupStage.function,
                            error,
                            emitExpr,
                            helpers.emitScopedValueExpr,
                            inferExprKind,
                            allocTempLocal,
                            emitLoopCountNegative,
                            pushFileScope,
                            popFileScope,
                            emitFileScopeCleanup,
                            fileScopeStack,
                            emitStatement,
                            nextLocal,
                            callResolutionAdapters,
                            activeInlineContext,
                            isBindingMutable,
                            bindingKind,
                            hasExplicitBindingTypeTransform,
                            bindingValueKind,
                            inferStructExprPath,
                            applyStructArrayInfo,
                            applyStructValueInfo},
      exprStatementServices{setupStage,
                            error,
                            sumHelpers,
                            returnedArrayHoistInput,
                            emitExpr,
                            emitStatement,
                            allocTempLocal,
                            resolveDefinitionCall,
                            emitInlineDefinitionCall,
                            pushFileScope,
                            popFileScope,
                            emitFileScopeCleanup,
                            resolveMethodCallDefinition,
                            resolveExprPath,
                            getReturnInfo,
                            isArrayCountCall,
                            isStringCountCall,
                            isVectorCapacityCall,
                            discardedTemporaryStructPath,
                            discardedTemporarySumPath,
                            resolveStructTypeName,
                            resolveStructSlotLayout,
                            emitBuiltinVectorDrop} {
}

} // namespace primec::ir_lowerer
