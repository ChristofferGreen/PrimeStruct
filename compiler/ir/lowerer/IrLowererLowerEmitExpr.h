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
#include "IrLowererLowerEmitExprStorageHelpers.h"
      if (auto tryHelperResult = tryLowerEmitExprTryHelper(
              setupStage, stateOut, callResolutionAdapters, sumHelpers, expr, localsIn, error);
          tryHelperResult.has_value()) {
        return *tryHelperResult;
      }
      auto resolveResultLambdaValueExpr = [&](const Expr &lambdaExpr,
                                              LocalMap &lambdaLocals,
                                              const std::string &builtinName,
                                              const Expr *&mappedValueExprOut) -> bool {
        mappedValueExprOut = nullptr;
        for (size_t i = 0; i < lambdaExpr.bodyArguments().size(); ++i) {
          const Expr &bodyExpr = lambdaExpr.bodyArguments()[i];
          const bool isLast = (i + 1 == lambdaExpr.bodyArguments().size());
          if (bodyExpr.isBinding) {
            if (!emitStatement(bodyExpr, lambdaLocals)) {
              return false;
            }
            continue;
          }
          if (isSimpleCallName(bodyExpr, "return")) {
            if (bodyExpr.args().size() != 1) {
              error = "IR backends require " + builtinName + " lambda returns with a value";
              return false;
            }
            if (!isLast) {
              error = "IR backends require " + builtinName + " lambda returns to be final";
              return false;
            }
            mappedValueExprOut = &bodyExpr.args().front();
            break;
          }
          if (!isLast) {
            if (!emitStatement(bodyExpr, lambdaLocals)) {
              return false;
            }
            continue;
          }
          mappedValueExprOut = &bodyExpr;
        }
        if (mappedValueExprOut == nullptr) {
          error = "IR backends require " + builtinName + " lambdas to produce a value";
          return false;
        }
        return true;
      };
      auto resolvePackedResultPayloadInfo = [&](const Expr &valueExpr,
                                                const LocalMap &valueLocals,
                                                LocalInfo::ValueKind &packedKindOut,
                                                std::string &structTypeOut) -> bool {
        return ir_lowerer::resolvePackedResultPayloadInfo(
            packedResultPayloadServices, valueExpr, valueLocals, packedKindOut, structTypeOut);
      };
