if (bool keyValueCountHandled = false; !statementsExprHelpers.tryEmitKeyValueCountFastPath(
        expr, countAccessExpr, localsIn, emitInlineDefinitionCall, keyValueCountHandled)) {
  return false;
} else if (keyValueCountHandled) {
  return true;
}
        }  // end if (!expr.isMethodCall && expr.args.size() == 1) [key-value count fast path]

        if (!countAccessExpr.isMethodCall && countAccessExpr.args().size() == 1) {
          std::string vectorMetadataHelperName;
          const std::string vectorMetadataPath = resolveExprPath(countAccessExpr);
          if ((resolveVectorHelperAliasName(
                countAccessExpr, vectorMetadataHelperName) &&
              (vectorMetadataHelperName == "count" ||
                vectorMetadataHelperName == "capacity")) ||
            (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCount &&
              (vectorMetadataHelperName = "count", true)) ||
            (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCapacity &&
              (vectorMetadataHelperName = "capacity", true))) {
            if (const Definition *directVectorMetadataCallee =
              statementsExprHelpers.resolveDirectHelperDefinition(countAccessExpr);
              directVectorMetadataCallee != nullptr &&
              !directVectorMetadataCallee->parameters.empty()) {
              std::string receiverTypeName;
              std::vector<std::string> receiverTemplateArgs;
              if (extractFirstBindingTypeTransform(
                  directVectorMetadataCallee->parameters.front(),
                  receiverTypeName,
                  receiverTemplateArgs) &&
                normalizeCollectionBindingTypeName(receiverTypeName) ==
                "map") {
                if (!emitInlineDefinitionCall(
                    countAccessExpr,
                    *directVectorMetadataCallee,
                    localsIn,
                    true)) {
                  return false;
                }
                return true;
              }
            }
          }
        }

        const auto countAccessResult = tryEmitCountAccessCall(
          countAccessExpr,
          localsIn,
          isArrayCountCall,
          isVectorCapacityCall,
          isStringCountCall,
          isEntryArgsName,
          [&](const Expr &targetExpr, const LocalMap &targetLocals) {
            if (semanticProgram != nullptr) {
              if (const auto *queryFact =
                ir_lowerer::findSemanticProductQueryFact(
                  semanticProgram,
                  callResolutionAdapters.semanticProductTargets
                  .semanticIndex,
                  targetExpr);
                queryFact != nullptr) {
                auto resolveFactTypeText = [&](SymbolId typeTextId,
                  const std::string &fallback) {
                  if (typeTextId != InvalidSymbolId) {
                    const std::string resolvedTypeText =
                    std::string(semanticProgramResolveCallTargetString(
                        *semanticProgram, typeTextId));
                    if (!resolvedTypeText.empty()) {
                      return trimTemplateTypeText(resolvedTypeText);
                    }
                  }
                  return trimTemplateTypeText(fallback);
                };
                const std::string queryType = resolveFactTypeText(
                  queryFact->queryTypeTextId, queryFact->queryTypeText);
                const std::string bindingType = resolveFactTypeText(
                  queryFact->bindingTypeTextId,
                  queryFact->bindingTypeText);
                if (queryType == "string" || queryType == primec::collection_helpers::kRootedString ||
                  bindingType == "string" || bindingType == primec::collection_helpers::kRootedString) {
                  return false;
                }
              }
            }
            const auto targetInfo =
            ir_lowerer::resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              [&](const Expr &targetCallExpr, ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                  targetCallExpr, targetInfoOut, targetLocals);
            });
            const std::string structPath = inferStructExprPath(targetExpr, targetLocals);
            const bool isCollectionVectorTarget =
            statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
            const bool isExperimentalKeyValueTarget =
            structPath == keyValueStorageStructRootPath() ||
            statementsExprHelpers.matchesGeneratedSpecializedType(structPath, "map", "Map");
            const bool isSemanticKeyValueTarget =
            ir_lowerer::resolveCollectionPairTypeInfo(
              targetExpr,
              targetLocals,
              {},
              semanticProgram,
              &callResolutionAdapters.semanticProductTargets.semanticIndex)
            .isKeyValueTarget;
            const bool isExperimentalSoaVectorTarget =
            structPath == collection_paths::memberPath(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName) ||
            structPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0;
            return targetInfo.isArrayOrVectorTarget || structPath == primec::collection_helpers::kRootedArray ||
            structPath == primec::collection_helpers::kRootedVector || structPath == "/Buffer" || structPath == primec::collection_helpers::kRootedMap ||
            structPath == primec::collection_helpers::kRootedSoa || isCollectionVectorTarget ||
            isExperimentalKeyValueTarget || isSemanticKeyValueTarget ||
            isExperimentalSoaVectorTarget;
          },
          [&](const Expr &targetExpr, const LocalMap &targetLocals) {
            const auto targetInfo =
            ir_lowerer::resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              [&](const Expr &targetCallExpr, ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                  targetCallExpr, targetInfoOut, targetLocals);
            });
            const std::string structPath = inferStructExprPath(targetExpr, targetLocals);
            return (targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget) ||
            statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
          },
          [&](const Expr &targetExpr, const LocalMap &targetLocals) {
            const auto targetInfo =
            ir_lowerer::resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              [&](const Expr &targetCallExpr, ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
                return statementsExprHelpers.resolveHelperReturnedArrayVectorAccessTargetInfo(
                  targetCallExpr, targetInfoOut, targetLocals);
            });
            const std::string structPath = inferStructExprPath(targetExpr, targetLocals);
            return (targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget) ||
            statementsExprHelpers.isCollectionVectorRecordTypePath(structPath);
          },
          inferExprKind,
          resolveStringTableTarget,
          [&](const Expr &valueExpr, const LocalMap &valueLocals) { return emitExpr(valueExpr, valueLocals); },
          [&](IrOpcode opcode, uint64_t imm) { function.instructions.push_back({opcode, imm}); },
          error,
          semanticProgram,
          &callResolutionAdapters.semanticProductTargets.semanticIndex);
        if (countAccessResult == CountAccessCallEmitResult::Emitted) {
          return true;
        }
        if (countAccessResult == CountAccessCallEmitResult::Error) {
          return false;
        }
        const auto countFallbackResult = tryEmitNonMethodCountFallback(
          expr,
          [&](const Expr &callExpr) { return isArrayCountCall(callExpr, localsIn); },
          [&](const Expr &callExpr) { return isStringCountCall(callExpr, localsIn); },
          [&](const Expr &callExpr) {
            return resolveMethodCallDefinition(callExpr, localsIn);
          },
          [&](const Expr &callExpr, const Definition &callee) {
            return emitInlineDefinitionCall(callExpr, callee, localsIn, true);
          },
          error);
        if (countFallbackResult == CountMethodFallbackResult::Emitted) {
          return true;
        }
        if (countFallbackResult == CountMethodFallbackResult::Error) {
          return false;
        }
        if (const std::optional<bool> methodCallResult =
                ir_lowerer::tryLowerMethodDefinitionCall(methodDefinitionCallServices, expr, localsIn);
            methodCallResult.has_value()) {
          return *methodCallResult;
        }
        return ir_lowerer::lowerCollectionAccessCall(collectionAccessServices, expr, localsIn);
      }
      default:
      error = "native backend only supports literals, names, and calls";
      return false;
    }
  };
