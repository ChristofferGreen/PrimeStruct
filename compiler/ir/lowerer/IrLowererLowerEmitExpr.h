#include "primec/support/CollectionHelperNames.h"
  emitFileErrorWhy = {};
  if (!ir_lowerer::runLowerReturnCallsSetup(
          {
              .function = &function,
              .internString = internString,
          },
          emitFileErrorWhy,
          error)) {
    return false;
  }
  emitMovePassthroughCall = {};
  emitUploadPassthroughCall = {};
  emitReadbackPassthroughCall = {};
  if (!ir_lowerer::runLowerExprEmitSetup(
          {},
          emitMovePassthroughCall,
          emitUploadPassthroughCall,
          emitReadbackPassthroughCall,
          error)) {
    return false;
  }

  const ir_lowerer::ReturnedArrayHoistInput returnedArrayHoistInput{
      .setupStage = setupStage,
      .resolveDefinitionCall = resolveDefinitionCall,
      .getReturnInfo = getReturnInfo,
      .inferStructExprPath = inferStructExprPath,
      .allocTempLocal = [&]() { return allocTempLocal(); },
      .emitStatement =
          [&](const Expr &hiddenStmt, LocalMap &hiddenLocals) {
            return emitStatement(hiddenStmt, hiddenLocals);
          },
  };

  const ir_lowerer::StatementTemporaryServices statementTemporaryServices{
      setupStage,
      error,
      returnedArrayHoistInput,
      emitExpr,
      emitStatement,
      allocTempLocal,
      activeInlineContext,
      resolveDefinitionCall,
      resolveMethodCallDefinition,
      inferExprKind,
      inferStructExprPath,
      [&](const Expr &e, const LocalMap &m) { return ownedTemporaryStructPath(e, m); },
      stateOut.isTemporaryStructCopySource,
      pushFileScope,
      popFileScope,
      emitFileScopeCleanup};
  auto readsStatementVectorTemporary = [&](const Expr &candidate, const LocalMap &localsIn) {
    return ir_lowerer::readsStatementVectorTemporary(
        statementTemporaryServices, candidate, localsIn);
  };
  auto isPlaceInStatementVectorTemporary = [&](const Expr &place, const LocalMap &localsIn) {
    return ir_lowerer::isPlaceInStatementVectorTemporary(
        statementTemporaryServices, place, localsIn);
  };

  const ir_lowerer::FieldAccessServices fieldAccessServices{
      setupStage,
      callResolutionAdapters,
      error,
      nextLocal,
      emitExpr,
      emitStatement,
      allocTempLocal,
      emitInlineDefinitionCall,
      resolveStructTypeName,
      resolveStructSlotLayout,
      resolveStructFieldSlot,
      inferStructExprPath,
      [&](const Expr &e, const LocalMap &m) { return discardedTemporaryStructPath(e, m); },
      valueKindFromTypeName};

  const ir_lowerer::CallHeadServices callHeadServices{setupStage,
                                                      callResolutionAdapters,
                                                      error,
                                                      emitExpr,
                                                      resolveDefinitionCall,
                                                      sumHelpers,
                                                      readsStatementVectorTemporary};

  const ir_lowerer::NameLiteralServices nameLiteralServices{setupStage,
                                                            error,
                                                            allocTempLocal,
                                                            internString,
                                                            hasEntryArgs,
                                                            entryArgsName,
                                                            getMathConstantName};

  const ir_lowerer::PackedResultPayloadServices packedResultPayloadServices{
      function.name,
      error,
      callResolutionAdapters.semanticProductTargets,
      resolveExprPath,
      resolveDefinitionCall,
      inferExprKind,
      inferStructExprPath,
      valueKindFromTypeName,
      resolveStructTypeName,
      resolveStructSlotLayout};

  const ir_lowerer::ResultCombinatorServices resultCombinatorServices{setupStage,
                                                                      error,
                                                                      nextLocal,
                                                                      emitExpr,
                                                                      emitStatement,
                                                                      allocTempLocal,
                                                                      emitStructCopyFromPtrs,
                                                                      resolveResultExprInfo,
                                                                      resolveStructSlotLayout,
                                                                      packedResultPayloadServices};

  const ir_lowerer::ResultFileCallServices resultFileCallServices{setupStage,
                                                                  error,
                                                                  packedResultPayloadServices,
                                                                  emitExpr,
                                                                  allocTempLocal,
                                                                  resolveDefinitionCall,
                                                                  resolveResultExprInfo,
                                                                  emitInlineDefinitionCall,
                                                                  emitFileErrorWhy,
                                                                  emitUploadPassthroughCall,
                                                                  emitReadbackPassthroughCall,
                                                                  internString,
                                                                  getReturnInfo,
                                                                  bindingKind,
                                                                  resolveStringTableTarget,
                                                                  isEntryArgsName,
                                                                  resolveMethodCallDefinition};

  const ir_lowerer::StorageAccessServices storageAccessServices{setupStage,
                                                                nextLocal,
                                                                emitExpr,
                                                                emitStatement,
                                                                allocTempLocal,
                                                                emitStructCopyFromPtrs,
                                                                resolveUninitializedStorage,
                                                                resolveStructSlotLayout,
                                                                pushFileScope,
                                                                popFileScope,
                                                                emitFileScopeCleanup};
