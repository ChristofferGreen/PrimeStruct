#include "primec/support/CollectionHelperNames.h"
        const SemanticProductIndex *const tailDispatchSemanticIndexPtr =
            semanticProgram == nullptr ? nullptr
                                       : &callResolutionAdapters.semanticProductTargets.semanticIndex;
        const SemanticProductIndex *const tailDispatchKeyValueSemanticIndexPtr =
            tailDispatchSemanticIndexPtr;
        Expr inlineDispatchExpr = expr;
        Expr rewrittenBuiltinKeyValueInsertBuiltinExpr;
        if (tailDispatchHelpers.rewriteBuiltinKeyValueInsertBuiltinExpr(expr, rewrittenBuiltinKeyValueInsertBuiltinExpr, localsIn)) {
          inlineDispatchExpr = rewrittenBuiltinKeyValueInsertBuiltinExpr;
        }
        std::string inlineDispatchRawPath =
            tailDispatchHelpers.resolveTailDispatchDirectHelperPath(inlineDispatchExpr);
        if (const size_t generatedSuffix = inlineDispatchRawPath.find(
                "__", inlineDispatchRawPath.find_last_of('/') + 1);
            generatedSuffix != std::string::npos) {
          inlineDispatchRawPath.erase(generatedSuffix);
        }
        if (const std::optional<bool> soaCountResult = ir_lowerer::tryEmitSoaCountRule(
                inlineDispatchExpr, inlineDispatchRawPath, localsIn, emitTailRuleContext);
            soaCountResult.has_value()) {
          return *soaCountResult;
        }
        if (const std::optional<bool> soaElementResult = ir_lowerer::tryEmitSoaElementRule(
                inlineDispatchExpr, inlineDispatchRawPath, localsIn, emitTailRuleContext);
            soaElementResult.has_value()) {
          return *soaElementResult;
        }
        Expr rewrittenSameFamilyKeyValueCountExpr;
        if (tailDispatchHelpers.rewriteSameFamilyKeyValueCountExpr(
                inlineDispatchExpr, rewrittenSameFamilyKeyValueCountExpr, localsIn)) {
          inlineDispatchExpr = rewrittenSameFamilyKeyValueCountExpr;
        }
        Expr rewrittenCanonicalExperimentalKeyValueHelperExpr;
        if (tailDispatchHelpers.rewriteCanonicalKeyValueHelperForExperimentalReceiverExpr(
                inlineDispatchExpr, rewrittenCanonicalExperimentalKeyValueHelperExpr, localsIn)) {
          inlineDispatchExpr = rewrittenCanonicalExperimentalKeyValueHelperExpr;
        }
        Expr rewrittenInlineExplicitKeyValueHelperExpr;
        if (tailDispatchHelpers.rewriteExplicitKeyValueHelperBuiltinExpr(
                inlineDispatchExpr, rewrittenInlineExplicitKeyValueHelperExpr, localsIn)) {
          inlineDispatchExpr = rewrittenInlineExplicitKeyValueHelperExpr;
        }
        Expr rewrittenMethodCanonicalKeyValueHelperDefinitionExpr;
        if (tailDispatchHelpers.rewriteCanonicalKeyValueHelperDefinitionExpr(
                inlineDispatchExpr,
                rewrittenMethodCanonicalKeyValueHelperDefinitionExpr, localsIn)) {
          inlineDispatchExpr = rewrittenMethodCanonicalKeyValueHelperDefinitionExpr;
        }
        if (const std::optional<bool> metadataResult = ir_lowerer::tryEmitInternalSoaMetadataRule(
                inlineDispatchExpr, localsIn, emitTailRuleContext);
            metadataResult.has_value()) {
          return *metadataResult;
        }
        if (const std::optional<bool> vectorAccessResult =
                ir_lowerer::tryEmitVectorIndexedAccessRule(
                    inlineDispatchExpr, localsIn, emitTailRuleContext);
            vectorAccessResult.has_value()) {
          return *vectorAccessResult;
        }
        if (!inlineDispatchExpr.isMethodCall && inlineDispatchExpr.args().size() == 1) {
          std::string vectorMetadataHelperName;
          const std::string vectorMetadataPath =
              resolveExprPath(inlineDispatchExpr);
          if ((resolveVectorHelperAliasName(
                   inlineDispatchExpr, vectorMetadataHelperName) &&
               (vectorMetadataHelperName == "count" ||
                vectorMetadataHelperName == "capacity")) ||
              (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCount &&
               (vectorMetadataHelperName = "count", true)) ||
              (vectorMetadataPath == primec::collection_helpers::kCanonicalVectorCapacity &&
               (vectorMetadataHelperName = "capacity", true))) {
            const Definition *directVectorMetadataCallee =
                tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(inlineDispatchExpr);
            if (directVectorMetadataCallee == nullptr) {
              auto directDefIt = defMap.find(vectorMetadataPath);
              if (directDefIt != defMap.end()) {
                directVectorMetadataCallee = directDefIt->second;
              }
            }
            if (directVectorMetadataCallee != nullptr &&
                inlineDispatchExpr.args().front().kind() == Expr::Kind::Call) {
              if (!emitInlineDefinitionCall(
                      inlineDispatchExpr,
                      *directVectorMetadataCallee,
                      localsIn,
                      true)) {
                return false;
              }
              return true;
            }
            if (directVectorMetadataCallee != nullptr &&
                !directVectorMetadataCallee->parameters.empty()) {
              std::string receiverTypeName;
              std::vector<std::string> receiverTemplateArgs;
              if (ir_lowerer::extractFirstBindingTypeTransform(
                      directVectorMetadataCallee->parameters.front(),
                      receiverTypeName,
                      receiverTemplateArgs) &&
                  (ir_lowerer::normalizeCollectionBindingTypeName(
                       receiverTypeName) == "map" ||
                   ir_lowerer::normalizeCollectionBindingTypeName(
                       receiverTypeName) == "vector" ||
                   ir_lowerer::isBuiltinCollectionTypeName(receiverTypeName, "array"))) {
                if (!emitInlineDefinitionCall(
                        inlineDispatchExpr,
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
        const auto inlineDispatchResult = ir_lowerer::tryEmitInlineCallDispatchWithLocals(
            inlineDispatchExpr,
            localsIn,
            [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return primec::ir_lowerer::isArrayCountCall(callExpr,
                                                          localMap,
                                                          hasEntryArgs,
                                                          entryArgsName,
                                                          semanticProgram,
                                                          tailDispatchSemanticIndexPtr);
            },
            [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return primec::ir_lowerer::isStringCountCall(callExpr,
                                                           localMap,
                                                           semanticProgram,
                                                           tailDispatchSemanticIndexPtr);
            },
            [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return primec::ir_lowerer::isVectorCapacityCall(callExpr,
                                                              localMap,
                                                              semanticProgram,
                                                              tailDispatchSemanticIndexPtr);
            },
            [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return resolveMethodCallDefinition(callExpr, localMap);
            },
            [&](const Expr &callExpr) {
              return tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(callExpr);
            },
            [&](const Expr &callExpr, const Definition &callee, const ir_lowerer::LocalMap &localMap) {
              return emitInlineDefinitionCall(callExpr, callee, localMap, true);
            },
            error,
            semanticProgram,
            [&](const Expr &candidateExpr, const ir_lowerer::LocalMap &localMap) {
              return inferExprKind(candidateExpr, localMap);
            },
            tailDispatchSemanticIndexPtr);
        if (inlineDispatchResult == ir_lowerer::InlineCallDispatchResult::Emitted) {
          return true;
        }
        if (inlineDispatchResult == ir_lowerer::InlineCallDispatchResult::Error) {
          if (error.empty()) {
            if (inlineDispatchExpr.isMethodCall && semanticProgram != nullptr) {
              const std::string semanticTarget =
                  findSemanticProductMethodCallTarget(semanticProgram, inlineDispatchExpr);
              if (!semanticTarget.empty()) {
                error = "semantic-product method-call target missing lowered definition: " +
                        semanticTarget;
              }
            }
            if (error.empty()) {
              error = "inline dispatch failed without diagnostic: " + inlineDispatchExpr.name();
            }
          }
          return false;
        }
        Expr nativeTailExpr = inlineDispatchExpr;
        Expr rewrittenExplicitKeyValueHelperExpr;
        if (tailDispatchHelpers.rewriteExplicitKeyValueHelperBuiltinExpr(nativeTailExpr, rewrittenExplicitKeyValueHelperExpr, localsIn)) {
          nativeTailExpr = rewrittenExplicitKeyValueHelperExpr;
        }
        Expr rewrittenBorrowedKeyValueReceiverExpr;
        if (tailDispatchHelpers.rewriteImplicitBorrowedKeyValueReceiverExpr(nativeTailExpr, rewrittenBorrowedKeyValueReceiverExpr, localsIn)) {
          nativeTailExpr = rewrittenBorrowedKeyValueReceiverExpr;
        }
        auto emitInternalSoaMetadataCall = [&]() -> std::optional<bool> {
          const std::string metadataLeaf =
              tailDispatchHelpers.internalSoaMetadataCallLeaf(nativeTailExpr);
          if (metadataLeaf.empty() || nativeTailExpr.args().size() != 1 ||
              !tailDispatchHelpers.isInternalSoaMetadataReceiver(
                  nativeTailExpr.args().front(), nativeTailExpr, localsIn)) {
            return std::nullopt;
          }
          if (!emitExpr(nativeTailExpr.args().front(), localsIn)) {
            return false;
          }
          const uint64_t slotOffset =
              metadataLeaf == "field_capacity" ? IrSlotBytes * 2 : IrSlotBytes;
          function.instructions.push_back({IrOpcode::PushI64, slotOffset});
          function.instructions.push_back({IrOpcode::AddI64, 0});
          function.instructions.push_back({IrOpcode::LoadIndirect, 0});
          return true;
        };
        if (const std::optional<bool> metadataResult =
                emitInternalSoaMetadataCall();
            metadataResult.has_value()) {
          return *metadataResult;
        }

        const auto nativeTailResult = ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(nativeTailExpr, localsIn, NativeCallTailDispatchHooks{
                .tryGetMathBuiltinName = [&](const Expr &callExpr, std::string &mathBuiltinName) {
              return tailDispatchHelpers.resolveCanonicalMathBuiltinName(callExpr, mathBuiltinName);
            },
                .isSupportedMathBuiltinName = [&](const std::string &mathBuiltinName) {
              return ir_lowerer::isSupportedMathBuiltinName(mathBuiltinName);
            },
                .isArrayCountCall = [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return primec::ir_lowerer::isArrayCountCall(callExpr,
                                                          localMap,
                                                          hasEntryArgs,
                                                          entryArgsName,
                                                          semanticProgram,
                                                          tailDispatchSemanticIndexPtr);
            },
                .isVectorCapacityCall = [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return primec::ir_lowerer::isVectorCapacityCall(callExpr,
                                                              localMap,
                                                              semanticProgram,
                                                              tailDispatchSemanticIndexPtr);
            },
                .isStringCountCall = [&](const Expr &callExpr, const ir_lowerer::LocalMap &localMap) {
              return primec::ir_lowerer::isStringCountCall(callExpr,
                                                           localMap,
                                                           semanticProgram,
                                                           tailDispatchSemanticIndexPtr);
            },
                .isEntryArgsName = [&](const Expr &targetExpr, const ir_lowerer::LocalMap &localMap) {
              return isEntryArgsName(targetExpr, localMap);
            },
                .resolveStringTableTarget = [&](const Expr &targetExpr,
                const ir_lowerer::LocalMap &localMap,
                int32_t &stringIndexOut,
                size_t &lengthOut) {
              return resolveStringTableTarget(targetExpr, localMap, stringIndexOut, lengthOut);
            },
                .stringTableCount = stringTable.size() | (setupStage.allowDynamicStrings ? ir_lowerer::DynamicStringTableFlag : size_t{0}),
                .emitExpr = [&](const Expr &valueExpr, const ir_lowerer::LocalMap &localMap) {
              return emitExpr(valueExpr, localMap);
            },
                .resolveCallCollectionPairTypeInfo = [&](const Expr &targetCallExpr, ir_lowerer::CollectionPairTypeInfo &targetInfoOut) {
              targetInfoOut = ir_lowerer::resolveCollectionPairTypeInfo(
                  targetCallExpr,
                  localsIn,
                  [&](const Expr &keyValueTargetExpr, ir_lowerer::CollectionPairTypeInfo &keyValueTargetInfoOut) {
                    return tailDispatchHelpers.inferCallKeyValueTargetInfo(
                        keyValueTargetExpr, keyValueTargetInfoOut, localsIn);
                  },
                  semanticProgram,
                  tailDispatchKeyValueSemanticIndexPtr);
              return targetInfoOut.isKeyValueTarget;
            },
                .resolveCallArrayVectorAccessTargetInfo = [&](const Expr &targetCallExpr, ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
              targetInfoOut = {};
              auto resolveSpecializedVectorElementKind = [&](const std::string &typeText,
                                                            ir_lowerer::LocalInfo::ValueKind &elemKindOut) {
                elemKindOut = ir_lowerer::LocalInfo::ValueKind::Unknown;
                std::string normalized = ir_lowerer::trimTemplateTypeText(typeText);
                if (!normalized.empty() && normalized.front() != '/') {
                  normalized.insert(normalized.begin(), '/');
                }
                if (!matchesGeneratedSpecializedType(normalized, "vector", "Vector")) {
                  return false;
                }
                Expr syntheticExpr;
                syntheticExpr.setKind(Expr::Kind::Call);
                syntheticExpr.setName(normalized);
                const Definition *structDef = resolveDefinitionCall(syntheticExpr);
                if (structDef == nullptr || !ir_lowerer::isStructDefinition(*structDef)) {
                  return false;
                }
                for (const auto &fieldExpr : structDef->statements) {
                  if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
                    continue;
                  }
                  std::string typeName;
                  std::vector<std::string> templateArgs;
                  if (!ir_lowerer::extractFirstBindingTypeTransform(fieldExpr, typeName, templateArgs) ||
                      ir_lowerer::normalizeCollectionBindingTypeName(typeName) != "Pointer" ||
                      templateArgs.size() != 1) {
                    continue;
                  }
                  std::string elementType = ir_lowerer::trimTemplateTypeText(templateArgs.front());
                  if (!ir_lowerer::extractTopLevelUninitializedTypeText(elementType, elementType)) {
                    continue;
                  }
                  elemKindOut = ir_lowerer::valueKindFromTypeName(elementType);
                  return elemKindOut != ir_lowerer::LocalInfo::ValueKind::Unknown;
                }
                return false;
              };
              auto populateNativeTailArrayVectorTargetFromElementType =
                  [&](const std::string &collectionName,
                      const std::string &elementTypeText,
                      ir_lowerer::ArrayVectorAccessTargetInfo &targetInfo) {
                    const std::string normalizedElementType =
                        ir_lowerer::trimTemplateTypeText(elementTypeText);
                    if (normalizedElementType.empty()) {
                      return false;
                    }
                    ir_lowerer::ArrayVectorAccessTargetInfo candidate;
                    candidate.isArrayOrVectorTarget = true;
                    candidate.isVectorTarget = (collectionName == "vector");
                    candidate.isSoaVector = (collectionName == "soa");
                    candidate.elemKind =
                        ir_lowerer::valueKindFromTypeName(normalizedElementType);
                    if (candidate.elemKind ==
                            ir_lowerer::LocalInfo::ValueKind::Unknown &&
                        !candidate.isSoaVector) {
                      // An array of structs keeps each element's slots inline after the count.
                      candidate.elemSlotCount = collectionName == "array"
                                                    ? ir_lowerer::arrayStructElementSlots(
                                                          normalizedElementType,
                                                          targetCallExpr.namespacePrefix(),
                                                          resolveStructTypeName,
                                                          resolveStructSlotLayout)
                                                    : 0;
                      if (candidate.elemSlotCount <= 0) {
                        return false;
                      }
                    }
                    if (candidate.isVectorTarget) {
                      candidate.structTypeName =
                          specializedCollectionVectorRecordPathForElementType(
                              normalizedElementType);
                    } else if (candidate.isSoaVector) {
                      candidate.structTypeName =
                          specializedExperimentalSoaVectorStructPathForElementType(
                              normalizedElementType);
                    }
                    targetInfo = candidate;
                    return true;
                  };
              std::function<bool(const std::string &,
                                 ir_lowerer::ArrayVectorAccessTargetInfo &)>
                  inferNativeTailArrayVectorTargetFromTypeText;
              inferNativeTailArrayVectorTargetFromTypeText =
                  [&](const std::string &typeText,
                      ir_lowerer::ArrayVectorAccessTargetInfo &targetInfo) {
                    const std::string normalized =
                        ir_lowerer::trimTemplateTypeText(typeText);
                    if (normalized.empty()) {
                      return false;
                    }
                    std::string normalizedPath = normalized;
                    if (!normalizedPath.empty() && normalizedPath.front() != '/') {
                      normalizedPath.insert(normalizedPath.begin(), '/');
                    }
                    if (matchesGeneratedSpecializedType(
                            normalizedPath, "vector", "Vector")) {
                      ir_lowerer::LocalInfo::ValueKind elemKind;
                      if (!resolveSpecializedVectorElementKind(normalizedPath,
                                                              elemKind)) {
                        return false;
                      }
                      ir_lowerer::ArrayVectorAccessTargetInfo candidate;
                      candidate.isArrayOrVectorTarget = true;
                      candidate.isVectorTarget = true;
                      candidate.elemKind = elemKind;
                      candidate.structTypeName = normalizedPath;
                      targetInfo = candidate;
                      return true;
                    }
                    if (normalizedPath.rfind(
                            collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName),
                            0) == 0) {
                      ir_lowerer::ArrayVectorAccessTargetInfo candidate;
                      candidate.isArrayOrVectorTarget = true;
                      candidate.isVectorTarget = false;
                      candidate.isSoaVector = true;
                      candidate.structTypeName = normalizedPath;
                      targetInfo = candidate;
                      return true;
                    }
                    std::string base;
                    std::string argText;
                    if (!splitTemplateTypeName(normalized, base, argText)) {
                      return false;
                    }
                    const std::string normalizedBase =
                        ir_lowerer::trimTemplateTypeText(base);
                    if (normalizedBase == "Reference" ||
                        normalizedBase == "/Reference" ||
                        normalizedBase == "Pointer" ||
                        normalizedBase == "/Pointer") {
                      std::vector<std::string> wrappedArgs;
                      if (!splitTemplateArgs(argText, wrappedArgs) ||
                          wrappedArgs.size() != 1) {
                        return false;
                      }
                      return inferNativeTailArrayVectorTargetFromTypeText(
                          wrappedArgs.front(), targetInfo);
                    }
                    const std::string collectionName =
                        normalizedBase == primec::collection_helpers::kRootedArray
                            ? "array"
                            : ir_lowerer::normalizeCollectionBindingTypeName(
                                  normalizedBase);
                    if (collectionName != "array" &&
                        collectionName != "vector" &&
                        collectionName != "soa") {
                      return false;
                    }
                    std::vector<std::string> args;
                    if (!splitTemplateArgs(argText, args) || args.size() != 1) {
                      return false;
                    }
                    return populateNativeTailArrayVectorTargetFromElementType(
                        collectionName, args.front(), targetInfo);
                  };
              auto tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText =
                  [&](const std::string &typeText,
                      SymbolId typeTextId,
                      ir_lowerer::ArrayVectorAccessTargetInfo &targetInfo) {
                    return inferNativeTailArrayVectorTargetFromTypeText(
                        tailDispatchHelpers.resolveSemanticReceiverTypeText(typeText, typeTextId),
                        targetInfo);
                  };
              auto tryPopulateNativeTailArrayVectorTargetFromSemanticCollection =
                  [&](const SemanticProductIndex &semanticIndex) {
                    const auto *collectionFact =
                        ir_lowerer::findSemanticProductCollectionSpecialization(
                            semanticIndex, targetCallExpr);
                    if (collectionFact == nullptr) {
                      return false;
                    }
                    const std::string collectionFamily =
                        tailDispatchHelpers.resolveSemanticReceiverTypeText(
                            collectionFact->collectionFamily,
                            collectionFact->collectionFamilyId);
                    const std::string collectionName =
                        collectionFamily == primec::collection_helpers::kRootedArray
                            ? "array"
                            : ir_lowerer::normalizeCollectionBindingTypeName(
                                  collectionFamily);
                    if (collectionName != "array" &&
                        collectionName != "vector" &&
                        collectionName != "soa") {
                      return false;
                    }
                    std::string elementTypeText =
                        tailDispatchHelpers.resolveSemanticReceiverTypeText(
                            collectionFact->elementTypeText,
                            collectionFact->elementTypeTextId);
                    if (elementTypeText.empty()) {
                      elementTypeText =
                          tailDispatchHelpers.resolveSemanticReceiverTypeText(
                              collectionFact->valueTypeText,
                              collectionFact->valueTypeTextId);
                    }
                    return populateNativeTailArrayVectorTargetFromElementType(
                        collectionName, elementTypeText, targetInfoOut);
                  };
              auto tryPopulateArrayVectorFromSemanticReceiverFacts = [&]() {
                if (semanticProgram == nullptr || tailDispatchSemanticIndexPtr == nullptr) {
                  return false;
                }
                const SemanticProductIndex &semanticIndex =
                    *tailDispatchSemanticIndexPtr;
                if (tryPopulateNativeTailArrayVectorTargetFromSemanticCollection(
                        semanticIndex)) {
                  return true;
                }
                const auto *queryFact =
                    ir_lowerer::findSemanticProductQueryFact(semanticProgram, semanticIndex, targetCallExpr);
                if (queryFact != nullptr) {
                  if (tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
                          queryFact->bindingTypeText,
                          queryFact->bindingTypeTextId,
                          targetInfoOut) ||
                      tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
                          queryFact->queryTypeText,
                          queryFact->queryTypeTextId,
                          targetInfoOut) ||
                      tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
                          queryFact->receiverBindingTypeText,
                          queryFact->receiverBindingTypeTextId,
                          targetInfoOut)) {
                    return true;
                  }
                  const std::string bindingType = tailDispatchHelpers.resolveSemanticQueryFactTypeText(*queryFact);
                  if (tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
                          bindingType,
                          InvalidSymbolId,
                          targetInfoOut)) {
                    return true;
                  }
                }
                if (const auto *bindingFact =
                        ir_lowerer::findSemanticProductBindingFact(
                            semanticIndex, targetCallExpr);
                    bindingFact != nullptr &&
                    tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
                        bindingFact->bindingTypeText,
                        bindingFact->bindingTypeTextId,
                        targetInfoOut)) {
                  return true;
                }
                if (const auto *localAutoFact =
                        ir_lowerer::findSemanticProductLocalAutoFact(
                            semanticProgram, semanticIndex, targetCallExpr);
                    localAutoFact != nullptr &&
                    tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
                        localAutoFact->bindingTypeText,
                        localAutoFact->bindingTypeTextId,
                        targetInfoOut)) {
                  return true;
                }
                return false;
              };
              if (tryPopulateArrayVectorFromSemanticReceiverFacts()) {
                return true;
              }
              if (targetCallExpr.isFieldAccess && targetCallExpr.args().size() == 1) {
                const std::string receiverStruct =
                    inferStructExprPath(targetCallExpr.args().front(), localsIn);
                if (!receiverStruct.empty()) {
                  StructSlotFieldInfo fieldInfo;
                  // An `array<T>` field holds a pointer to its own array value (count, elements inline).
                  if (resolveStructFieldSlot(receiverStruct, targetCallExpr.name(), fieldInfo) &&
                      ir_lowerer::isOwnedArrayField(fieldInfo)) {
                    targetInfoOut.isArrayOrVectorTarget = true;
                    targetInfoOut.isVectorTarget = false;
                    targetInfoOut.elemKind = fieldInfo.arrayElementKind;
                    targetInfoOut.elemSlotCount =
                        fieldInfo.arrayElementKind == ir_lowerer::LocalInfo::ValueKind::Unknown
                            ? fieldInfo.arrayElementSlotCount
                            : 0;
                    return true;
                  }
                  if (resolveStructFieldSlot(receiverStruct, targetCallExpr.name(), fieldInfo) &&
                      tailDispatchHelpers.isVectorStructPath(fieldInfo.structPath)) {
                    targetInfoOut.isArrayOrVectorTarget = true;
                    targetInfoOut.isVectorTarget = true;
                    targetInfoOut.elemKind = fieldInfo.valueKind;
                    targetInfoOut.structTypeName = fieldInfo.structPath;
                    // A field spelled `Vector<Item>` holds the stdlib record and has no collection fact to
                    // size a struct element with (a scalar element was classified above): the builtin
                    // access would load one slot as the element, so `at` goes to the real helper, as for a
                    // local of that type. A `vector<Item>` field keeps the builtin access.
                    targetInfoOut.isStructBoxedRecordTarget =
                        ir_lowerer::isCollectionVectorRecordPath(fieldInfo.structPath);
                    return true;
                  }
                }
              }
              const std::string inferredReceiverStruct =
                  inferStructExprPath(targetCallExpr, localsIn);
              if (matchesGeneratedSpecializedType(
                      inferredReceiverStruct, "vector", "Vector")) {
                ir_lowerer::LocalInfo::ValueKind elemKind;
                const bool scalarElement =
                    resolveSpecializedVectorElementKind(inferredReceiverStruct, elemKind);
                // The record behind `dereference(r)` of a `Reference<Vector<T>>` with a struct element is
                // read by the real `at`, as a local of that type is.
                const bool dereferencedRecord =
                    !scalarElement && isSimpleCallName(targetCallExpr, "dereference") &&
                    ir_lowerer::isCollectionVectorRecordPath(inferredReceiverStruct);
                if (!scalarElement && !dereferencedRecord) {
                  return false;
                }
                targetInfoOut.isArrayOrVectorTarget = true;
                targetInfoOut.isVectorTarget = true;
                targetInfoOut.elemKind =
                    scalarElement ? elemKind : ir_lowerer::LocalInfo::ValueKind::Unknown;
                targetInfoOut.isStructBoxedRecordTarget = dereferencedRecord;
                targetInfoOut.structTypeName = inferredReceiverStruct;
                return true;
              }
              if (inferredReceiverStruct.rfind(
                      collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0 ||
                  normalizeCollectionBindingTypeName(inferredReceiverStruct) ==
                      "soa") {
                targetInfoOut.isArrayOrVectorTarget = true;
                targetInfoOut.isVectorTarget = false;
                targetInfoOut.isSoaVector = true;
                targetInfoOut.structTypeName = inferredReceiverStruct;
                return true;
              }
              const Definition *callee =
                  tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(targetCallExpr);
              if (callee == nullptr) {
                return false;
              }
              std::string collectionName;
              std::vector<std::string> collectionArgs;
              if (!ir_lowerer::inferDeclaredReturnCollection(*callee, collectionName, collectionArgs)) {
                return false;
              }
              if ((collectionName != "array" && collectionName != "vector" &&
                   collectionName != "soa") ||
                  collectionArgs.size() != 1) {
                return false;
              }
              targetInfoOut.isArrayOrVectorTarget = true;
              targetInfoOut.isVectorTarget = (collectionName == "vector");
              targetInfoOut.isSoaVector = (collectionName == "soa");
              targetInfoOut.elemKind = ir_lowerer::valueKindFromTypeName(collectionArgs.front());
              if (collectionName == "array" &&
                  targetInfoOut.elemKind == ir_lowerer::LocalInfo::ValueKind::Unknown) {
                // An array of structs keeps each element's slots inline after the count.
                targetInfoOut.elemSlotCount =
                    ir_lowerer::arrayStructElementSlots(collectionArgs.front(),
                                                        callee->namespacePrefix,
                                                        resolveStructTypeName,
                                                        resolveStructSlotLayout);
              }
              if (targetInfoOut.isSoaVector) {
                std::string elementTypeName = trimTemplateTypeText(collectionArgs.front());
                if (!elementTypeName.empty() && elementTypeName.front() == '/') {
                  elementTypeName.erase(elementTypeName.begin());
                }
                targetInfoOut.structTypeName =
                    specializedExperimentalSoaVectorStructPathForElementType(
                        elementTypeName);
              }
              return true;
            },
                .tryGetPrintBuiltinName = [&](const Expr &callExpr, std::string &builtinName) {
              PrintBuiltin printBuiltin;
              if (!getPrintBuiltin(callExpr, printBuiltin)) {
                return false;
              }
              builtinName = printBuiltin.name;
              return true;
            },
                .inferExprKind = [&](const Expr &lookupKeyExpr, const ir_lowerer::LocalMap &localMap) {
              return inferExprKind(lookupKeyExpr, localMap);
            },
                .allocTempLocal = [&]() { return allocTempLocal(); },
                .emitStringIndexOutOfBounds = [&]() { emitStringIndexOutOfBounds(); },
                .emitMapKeyNotFound = [&]() { emitMapKeyNotFound(); },
                .emitArrayIndexOutOfBounds = [&]() { emitArrayIndexOutOfBounds(); },
                .instructionCount = [&]() { return function.instructions.size(); },
                .emitInstruction = [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
                .patchInstructionImm = [&](size_t instructionIndex, uint64_t imm) { function.instructions[instructionIndex].imm = imm; }}, error, semanticProgram, tailDispatchSemanticIndexPtr);
        if (nativeTailResult == ir_lowerer::NativeCallTailDispatchResult::Emitted) {
          return true;
        }
        if (nativeTailResult == ir_lowerer::NativeCallTailDispatchResult::Error) {
          return false;
        }
        if (expr.isMethodCall && semanticProgram != nullptr) {
          const std::string semanticTarget =
              findSemanticProductMethodCallTarget(semanticProgram, expr);
          if (!semanticTarget.empty()) {
            if (((semanticTarget == primec::collection_helpers::kRootedStringCount ||
                  semanticTarget == primec::collection_helpers::kCanonicalVectorCount) &&
                 expr.args().size() == 1 && isSimpleCallName(expr, "count")) ||
                (semanticTarget == primec::collection_helpers::kCanonicalVectorCapacity &&
                 expr.args().size() == 1 && isSimpleCallName(expr, "capacity")) ||
                (semanticTarget == primec::collection_helpers::kCanonicalSoaToAos &&
                 expr.args().size() == 1 && isSimpleCallName(expr, "to_aos"))) {
              // Builtin bridge forms are emitted by fallback paths below.
            } else {
              error = "semantic-product method-call target missing lowered definition: " +
                      semanticTarget;
              return false;
            }
          }
        }
