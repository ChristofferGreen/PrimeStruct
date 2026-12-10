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
      auto appendTypeTextCandidate = [&](std::vector<std::string> &candidateTypeTexts,
                                         const std::string &typeText,
                                         SymbolId typeTextId) {
        ir_lowerer::appendSemanticProductTypeTextCandidate(
            callResolutionAdapters.semanticProductTargets,
            candidateTypeTexts,
            typeText,
            typeTextId);
      };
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
      auto isFileHandleExpr = [&](const Expr &valueExpr, const LocalMap &valueLocals) {
        if (valueExpr.kind() != Expr::Kind::Name) {
          return false;
        }
        auto localIt = valueLocals.find(valueExpr.name());
        return localIt != valueLocals.end() && localIt->second.isFileHandle;
      };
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
          packedKindOut = LocalInfo::ValueKind::Unknown;
          structTypeOut.clear();
          auto isBufferHandleCall = [&](const Expr &candidate) {
            if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
                candidate.isBinding) {
              return false;
            }
            const std::string scopedName = resolveExprPath(candidate);
            return scopedName == "Buffer" || scopedName == "/std/gfx/Buffer" ||
                   scopedName == "/std/gfx/experimental/Buffer" ||
                   scopedName.rfind("/std/gfx/Buffer__t", 0) == 0 ||
                   scopedName.rfind("/std/gfx/experimental/Buffer__t", 0) == 0;
          };
          auto resolveCollectionPayload = [&](LocalInfo::Kind &collectionKindOut,
                                             LocalInfo::ValueKind &collectionValueKindOut) {
            collectionKindOut = LocalInfo::Kind::Value;
            collectionValueKindOut = LocalInfo::ValueKind::Unknown;
            if (valueExpr.kind() == Expr::Kind::Name) {
              auto localIt = valueLocals.find(valueExpr.name());
              if (localIt == valueLocals.end() ||
                  (!ir_lowerer::isSupportedPackedResultCollectionKind(localIt->second.kind) &&
                   !hasKeyValueKinds(localIt->second))) {
                return false;
              }
              collectionKindOut = localIt->second.kind;
              collectionValueKindOut = localIt->second.valueKind;
              return collectionValueKindOut != LocalInfo::ValueKind::Unknown;
            }
            if (valueExpr.kind() != Expr::Kind::Call) {
              return false;
            }
            std::string collectionName;
            if (!valueExpr.isMethodCall && getBuiltinCollectionName(valueExpr, collectionName) &&
                ((((collectionName == "array" || collectionName == "vector") &&
                   valueExpr.templateArgs().size() == 1) ||
                  (collectionName == "Buffer" && valueExpr.templateArgs().size() == 1) ||
                  (collectionName == "map" && valueExpr.templateArgs().size() == 2)))) {
              if (collectionName == "array") {
                collectionKindOut = LocalInfo::Kind::Array;
              } else if (collectionName == "vector") {
                collectionKindOut = LocalInfo::Kind::Vector;
              } else if (collectionName == "Buffer") {
                collectionKindOut = LocalInfo::Kind::Buffer;
              } else if (collectionName == "map") {
                if (valueKindFromTypeName(trimTemplateTypeText(valueExpr.templateArgs().front())) ==
                    LocalInfo::ValueKind::Unknown) {
                  return false;
                }
                collectionKindOut = LocalInfo::Kind::Value;
              } else {
                return false;
              }
              collectionValueKindOut = valueKindFromTypeName(
                  trimTemplateTypeText(collectionName == "map" ? valueExpr.templateArgs().back()
                                                               : valueExpr.templateArgs().front()));
              return collectionValueKindOut != LocalInfo::ValueKind::Unknown;
            }
            if (!valueExpr.isMethodCall && isBufferHandleCall(valueExpr) &&
                valueExpr.templateArgs().size() == 1) {
              collectionKindOut = LocalInfo::Kind::Buffer;
              collectionValueKindOut =
                  valueKindFromTypeName(trimTemplateTypeText(valueExpr.templateArgs().front()));
              return collectionValueKindOut != LocalInfo::ValueKind::Unknown;
            }
            if (!valueExpr.isMethodCall) {
              std::string normalized = resolveExprPath(valueExpr);
              if (!normalized.empty() && normalized.front() == '/') {
                normalized.erase(normalized.begin());
              }
