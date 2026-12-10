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

  const ir_lowerer::ResultFileCallServices resultFileCallServices{
      setupStage,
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

  emitExpr = [&, semanticProgram](const Expr &expr, const LocalMap &localsIn) -> bool {
    if (expr.isLambda) {
      error = "IR backends do not support lambdas";
      return false;
    }
    if (const std::optional<bool> temporaryReadResult =
            ir_lowerer::tryEmitStatementTemporaryRead(statementTemporaryServices, expr, localsIn);
        temporaryReadResult.has_value()) {
      return *temporaryReadResult;
    }
    const auto moveResult = ir_lowerer::runLowerExprEmitMovePassthroughStep(
        expr,
        localsIn,
        emitMovePassthroughCall,
        [&](const Expr &argExpr, const LocalMap &argLocals) { return emitExpr(argExpr, argLocals); },
        error);
    if (moveResult != ir_lowerer::UnaryPassthroughCallResult::NotMatched) {
      if (moveResult == ir_lowerer::UnaryPassthroughCallResult::Emitted &&
          expr.args().size() == 1 && expr.args().front().kind() == Expr::Kind::Name) {
        ir_lowerer::emitReleaseDropFlag(
            localsIn, expr.args().front().name(), [&](IrOpcode op, uint64_t imm) {
              function.instructions.push_back({op, imm});
            });
      }
      return moveResult == ir_lowerer::UnaryPassthroughCallResult::Emitted;
    }
    switch (expr.kind()) {
    case Expr::Kind::Literal:
      return ir_lowerer::emitIntegerLiteral(nameLiteralServices, expr);
    case Expr::Kind::FloatLiteral:
      return emitFloatLiteral(expr);
    case Expr::Kind::StringLiteral:
      return ir_lowerer::emitStringLiteral(nameLiteralServices, expr);
    case Expr::Kind::BoolLiteral:
      return ir_lowerer::emitBoolLiteral(nameLiteralServices, expr);
    case Expr::Kind::Name:
      return ir_lowerer::emitNameExpr(nameLiteralServices, expr, localsIn);
    case Expr::Kind::Call: {
      if (const std::optional<bool> callHeadResult =
              ir_lowerer::tryEmitCallHeadRule(callHeadServices, expr, localsIn);
          callHeadResult.has_value()) {
        return *callHeadResult;
      }
      if (expr.isFieldAccess) {
        return ir_lowerer::emitFieldAccess(fieldAccessServices, expr, localsIn);
      }
      if (const std::optional<bool> aliasResult =
              ir_lowerer::tryEmitKeyValueHelperAlias(callHeadServices, expr, localsIn);
          aliasResult.has_value()) {
        return *aliasResult;
      }
      if (const std::optional<bool> storageResult =
              ir_lowerer::tryEmitStorageTakeOrBorrow(storageAccessServices, expr, localsIn);
          storageResult.has_value()) {
        return *storageResult;
      }
      if (const std::optional<bool> bodyResult =
              ir_lowerer::tryEmitCallWithBody(storageAccessServices, expr, localsIn);
          bodyResult.has_value()) {
        return *bodyResult;
      }
      if (auto tryHelperResult = tryLowerEmitExprTryHelper(
              setupStage, stateOut, callResolutionAdapters, sumHelpers, expr, localsIn, error);
          tryHelperResult.has_value()) {
        return *tryHelperResult;
      }