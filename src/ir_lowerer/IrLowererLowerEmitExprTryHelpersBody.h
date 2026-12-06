          if (((!resultInfo.isResult &&
                !ir_lowerer::resolveResultExprInfoFromLocals(
                   expr.args.front(),
                   localsIn,
                   [&](const Expr &callExpr, const LocalMap &callLocals) {
                     return resolveMethodCallDefinition(callExpr, callLocals);
                   },
                   [&](const Expr &callExpr) { return resolveDefinitionCall(callExpr); },
                   [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
                     return getReturnInfo && getReturnInfo(definitionPath, returnInfoOut);
                   },
                   [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                     return inferExprKind(valueExpr, valueLocals);
                   },
                   resultInfo,
                   callResolutionAdapters.semanticProgram,
                   &callResolutionAdapters.semanticProductTargets.semanticIndex,
                   &error)) ||
               !resultInfo.isResult) &&
              !resolveResultFieldInfo(expr.args.front(), resultInfo)) {
            if (error.empty()) {
              error = !semanticTryFactError.empty() ? semanticTryFactError
                                                    : "try requires Result argument";
            }
            return false;
          }
          if (resultInfo.isResult && resultInfo.hasValue &&
              resultInfo.valueCollectionKind == LocalInfo::Kind::Value &&
              resultInfo.valueMapKeyKind == LocalInfo::ValueKind::Unknown &&
              resultInfo.valueStructType.empty() &&
              !resultInfo.valueIsFileHandle) {
            (void)applySemanticOperandResultType(expr.args.front(), resultInfo);
            if (resultInfo.valueStructType.empty()) {
              (void)applyBuiltinCombinatorStructFallback(expr.args.front(), resultInfo);
            }
            (void)applyBuiltinCombinatorValueKindFallback(expr.args.front(), resultInfo);
          }
          auto normalizeSpecializedMapResultInfo = [&](ResultExprInfo &valueResultInfo) {
            if (valueResultInfo.valueCollectionKind != LocalInfo::Kind::Value ||
                valueResultInfo.valueKind != LocalInfo::ValueKind::Unknown ||
                valueResultInfo.valueStructType.empty()) {
              return;
            }
            auto resolveSpecializedVectorElementKind = [&](const std::string &typeText,
                                                           LocalInfo::ValueKind &elemKindOut) {
              elemKindOut = LocalInfo::ValueKind::Unknown;
              std::string normalized = trimTemplateTypeText(typeText);
              if (!normalized.empty() && normalized.front() != '/') {
                normalized.insert(normalized.begin(), '/');
              }
              if (!matchesGeneratedSpecializedType(normalized, "vector", "Vector")) {
                return false;
              }
              Expr syntheticExpr;
              syntheticExpr.kind = Expr::Kind::Call;
              syntheticExpr.name = normalized;
              const Definition *structDef = resolveDefinitionCall(syntheticExpr);
              if (structDef == nullptr || !isStructDefinition(*structDef)) {
                return false;
              }
              for (const auto &fieldExpr : structDef->statements) {
                if (!fieldExpr.isBinding || fieldExpr.name != "data") {
                  continue;
                }
                for (const auto &transform : fieldExpr.transforms) {
                  if (transform.name == "effects" || transform.name == "capabilities" ||
                      isLayoutQualifierName(transform.name) || !transform.arguments.empty()) {
                    continue;
                  }
                  if (normalizeCollectionBindingTypeName(transform.name) != "Pointer" ||
                      transform.templateArgs.size() != 1) {
                    break;
                  }
                  std::string elementType = trimTemplateTypeText(transform.templateArgs.front());
                  if (!extractTopLevelUninitializedTypeText(elementType, elementType)) {
                    break;
                  }
                  elemKindOut = valueKindFromTypeName(elementType);
                  return elemKindOut != LocalInfo::ValueKind::Unknown;
                }
              }
              return false;
            };
            auto resolveSpecializedMapTypeKinds = [&](const std::string &typeText,
                                                      LocalInfo::ValueKind &keyKindOut,
                                                      LocalInfo::ValueKind &valueKindOut) {
              keyKindOut = LocalInfo::ValueKind::Unknown;
              valueKindOut = LocalInfo::ValueKind::Unknown;
              std::string normalized = trimTemplateTypeText(typeText);
              if (!normalized.empty() && normalized.front() != '/') {
                normalized.insert(normalized.begin(), '/');
              }
              if (normalized.rfind(
                      keyValueStorageStructRootPath() + "__",
                      0) != 0) {
                return false;
              }
              Expr syntheticExpr;
              syntheticExpr.kind = Expr::Kind::Call;
              syntheticExpr.name = normalized;
              const Definition *structDef = resolveDefinitionCall(syntheticExpr);
              if (structDef == nullptr || !isStructDefinition(*structDef)) {
                return false;
              }
              for (const auto &fieldExpr : structDef->statements) {
                if (!fieldExpr.isBinding) {
                  continue;
                }
                for (const auto &transform : fieldExpr.transforms) {
                  if (transform.name == "effects" || transform.name == "capabilities" ||
                      isLayoutQualifierName(transform.name) || !transform.arguments.empty()) {
                    continue;
                  }
                  const std::string rawTypeName = transform.name;
                  if (normalizeCollectionBindingTypeName(rawTypeName) != "vector") {
                    break;
                  }
                  LocalInfo::ValueKind fieldKind = LocalInfo::ValueKind::Unknown;
                  if (transform.templateArgs.size() == 1) {
                    fieldKind = valueKindFromTypeName(trimTemplateTypeText(transform.templateArgs.front()));
                  } else if (!resolveSpecializedVectorElementKind(rawTypeName, fieldKind)) {
                    break;
                  }
                  if (fieldKind == LocalInfo::ValueKind::Unknown) {
                    break;
                  }
                  if (fieldExpr.name == "keys") {
                    keyKindOut = fieldKind;
                  } else if (fieldExpr.name == "payloads") {
                    valueKindOut = fieldKind;
                  }
                  break;
                }
              }
              return keyKindOut != LocalInfo::ValueKind::Unknown &&
                     valueKindOut != LocalInfo::ValueKind::Unknown;
            };
            LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
            LocalInfo::ValueKind payloadKind = LocalInfo::ValueKind::Unknown;
            if (!resolveSpecializedMapTypeKinds(valueResultInfo.valueStructType, keyKind, payloadKind)) {
              return;
            }
            valueResultInfo.valueCollectionKind = LocalInfo::Kind::Value;
            valueResultInfo.valueMapKeyKind = keyKind;
            valueResultInfo.valueKind = payloadKind;
            valueResultInfo.valueStructType.clear();
          };
          normalizeSpecializedMapResultInfo(resultInfo);
          // A `Result<vector<T>, E>` sum stores its ok payload as the specialized vector record.
          auto payloadIsVectorRecordOfResultValue = [&](const LoweredSumPayloadStorageInfo &payload) {
            if (resultInfo.valueCollectionKind != LocalInfo::Kind::Vector ||
                resultInfo.valueMapKeyKind != LocalInfo::ValueKind::Unknown ||
                resultInfo.valueIsFileHandle || !resultInfo.valueStructType.empty() ||
                !payload.isAggregate) {
              return false;
            }
            const std::string elementType = typeNameForValueKind(resultInfo.valueKind);
            return !elementType.empty() &&
                   payload.structPath == specializedCollectionVectorRecordPathForElementType(elementType);
          };
          auto stdlibResultSumMatchesTryInfo = [&](const Definition &candidateDef) -> bool {
            if (!sumHelpers.isStdlibResultSumDefinition(candidateDef)) {
              return false;
            }
            const SumVariant *candidateOk = sumHelpers.findSumVariantByName(candidateDef, "ok");
            const SumVariant *candidateError = sumHelpers.findSumVariantByName(candidateDef, "error");
            if (candidateOk == nullptr || candidateError == nullptr ||
                !candidateError->hasPayload ||
                candidateOk->hasPayload != resultInfo.hasValue) {
              return false;
            }
            LoweredSumPayloadStorageInfo candidateOkPayload;
            LoweredSumPayloadStorageInfo candidateErrorPayload;
            if (candidateOk->hasPayload &&
                !sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                    candidateDef, *candidateOk, "try candidate ok payload", candidateOkPayload)) {
              return false;
            }
            if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                    candidateDef, *candidateError, "try candidate error payload", candidateErrorPayload)) {
              return false;
            }
            auto payloadMatchesValue = [&](const LoweredSumPayloadStorageInfo &payload) {
              if (payloadIsVectorRecordOfResultValue(payload)) {
                return true;
              }
              if (resultInfo.valueCollectionKind != LocalInfo::Kind::Value ||
                  resultInfo.valueMapKeyKind != LocalInfo::ValueKind::Unknown ||
                  resultInfo.valueIsFileHandle) {
                return false;
              }
              if (payload.isAggregate) {
                return !resultInfo.valueStructType.empty() &&
                       payload.structPath == resultInfo.valueStructType;
              }
              return resultInfo.valueStructType.empty() &&
                     payload.valueKind == resultInfo.valueKind;
            };
            auto payloadMatchesError = [&](const LoweredSumPayloadStorageInfo &payload) {
              std::string errorStructPath;
              if (resolveStructTypeName(
                      resultInfo.errorType, expr.namespacePrefix, errorStructPath)) {
                return payload.isAggregate && payload.structPath == errorStructPath;
              }
              const LocalInfo::ValueKind errorKind = valueKindFromTypeName(resultInfo.errorType);
              return errorKind != LocalInfo::ValueKind::Unknown && !payload.isAggregate &&
                     payload.valueKind == errorKind;
            };
            return (!resultInfo.hasValue || payloadMatchesValue(candidateOkPayload)) &&
                   payloadMatchesError(candidateErrorPayload);
          };
          auto hasSingleStdlibResultSumForTryInfo = [&]() -> bool {
            std::vector<const Definition *> candidates;
            for (const auto &entry : defMap) {
              const Definition *candidateDef = entry.second;
              if (candidateDef == nullptr || !stdlibResultSumMatchesTryInfo(*candidateDef)) {
                if (!error.empty()) {
                  return false;
                }
                continue;
              }
              candidates.push_back(candidateDef);
            }
            std::sort(candidates.begin(),
                      candidates.end(),
                      [](const Definition *left, const Definition *right) {
                        return left->fullPath < right->fullPath;
                      });
            candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
            return candidates.size() == 1;
          };
          auto tryEmitDereferencedStdlibResultPointerOperand = [&]() -> bool {
            const Expr &operandExpr = expr.args.front();
            if (!(operandExpr.kind == Expr::Kind::Call &&
                  isSimpleCallName(operandExpr, "dereference") &&
                  operandExpr.args.size() == 1 &&
                  operandExpr.args.front().kind == Expr::Kind::Name)) {
              return false;
            }
            auto localIt = localsIn.find(operandExpr.args.front().name);
            if (localIt == localsIn.end() ||
                (localIt->second.kind != LocalInfo::Kind::Reference &&
                 localIt->second.kind != LocalInfo::Kind::Pointer) ||
                !localIt->second.isResult ||
                localIt->second.resultHasValue != resultInfo.hasValue ||
                trimTemplateTypeText(localIt->second.resultErrorType) !=
                    trimTemplateTypeText(resultInfo.errorType) ||
                !hasSingleStdlibResultSumForTryInfo()) {
              return false;
            }
            function.instructions.push_back(
                {IrOpcode::LoadLocal, static_cast<uint64_t>(localIt->second.index)});
            return true;
          };
          const bool emittedDereferencedStdlibResultPointerOperand =
              tryEmitDereferencedStdlibResultPointerOperand();
          if (!emittedDereferencedStdlibResultPointerOperand) {
            if (!error.empty()) {
              return false;
            }
            if (!emitExpr(expr.args.front(), localsIn)) {
              return false;
            }
          }
          const int32_t resultLocal = allocTempLocal();
          function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal)});

          auto emitOnErrorHandlerCall = [&](int32_t errorLocal) -> bool {
            const OnErrorHandler &handler = *currentOnError;
            auto defIt = defMap.find(handler.handlerPath);
            if (defIt == defMap.end()) {
              error = "unknown on_error handler: " + handler.handlerPath;
              return false;
            }
            std::string errorName = "__on_error_err_" + std::to_string(onErrorTempCounter++);
            LocalInfo errorInfo;
            errorInfo.index = errorLocal;
            errorInfo.isMutable = false;
            errorInfo.kind = LocalInfo::Kind::Value;
            errorInfo.valueKind = LocalInfo::ValueKind::Int32;
            LocalMap handlerLocals = localsIn;
            handlerLocals.emplace(errorName, errorInfo);

            Expr errorExpr;
            errorExpr.kind = Expr::Kind::Name;
            errorExpr.name = errorName;
            errorExpr.namespacePrefix = expr.namespacePrefix;

            Expr handlerErrorExpr = errorExpr;
            std::string errorStructPath;
            if (resolveStructTypeName(handler.errorType, expr.namespacePrefix, errorStructPath)) {
              StructSlotLayoutInfo layout;
              if (!resolveStructSlotLayout(errorStructPath, layout)) {
                return false;
              }
              if (layout.fields.size() != 1 || layout.fields.front().slotOffset < 0 ||
                  !layout.fields.front().structPath.empty() ||
                  layout.fields.front().valueKind != LocalInfo::ValueKind::Int32) {
                error = "on_error requires int-backed error type";
                return false;
              }
              Expr ctorExpr;
              ctorExpr.kind = Expr::Kind::Call;
              ctorExpr.name = errorStructPath;
              ctorExpr.namespacePrefix = expr.namespacePrefix;
              ctorExpr.isMethodCall = false;
              ctorExpr.isBinding = false;
              ctorExpr.isBraceConstructor = true;
              ctorExpr.args.push_back(errorExpr);
              ctorExpr.argNames.push_back(std::nullopt);
              handlerErrorExpr = std::move(ctorExpr);
            }

            Expr callExpr;
            callExpr.kind = Expr::Kind::Call;
            callExpr.name = handler.handlerPath;
            callExpr.namespacePrefix = expr.namespacePrefix;
            callExpr.isMethodCall = false;
            callExpr.isBinding = false;
            callExpr.args.reserve(handler.boundArgs.size() + 1);
            callExpr.args.push_back(handlerErrorExpr);
            for (const auto &argExpr : handler.boundArgs) {
              callExpr.args.push_back(argExpr);
            }
            ReturnInfo handlerReturn;
            if (!getReturnInfo(defIt->second->fullPath, handlerReturn)) {
              return false;
            }
            if (!emitInlineDefinitionCall(callExpr, *defIt->second, handlerLocals, false)) {
              return false;
            }
            ir_lowerer::dropInlinedStatementResult(function.instructions,
                                                   handlerReturn.returnsVoid);
            return true;
          };

          auto emitOnErrorReturn = [&](int32_t errorLocal) -> bool {
            if (!emitOnErrorHandlerCall(errorLocal)) {
              return false;
            }
            const bool returnHasValue = currentReturnResult.has_value() && currentReturnResult->hasValue;
            if (activeInlineContext) {
              InlineContext &context = *activeInlineContext;
              if (context.returnLocal < 0) {
                error = "native backend missing inline return local";
                return false;
              }
              emitNestedScopeCleanupForInlineExit(context);
              function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal)});
              if (returnHasValue) {
                function.instructions.push_back({IrOpcode::PushI64, 4294967296ull});
                function.instructions.push_back({IrOpcode::MulI64, 0});
              }
              function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal)});
              ir_lowerer::emitInlineExitOperandStackPop(
                  function,
                  setupStage.outModule,
                  &setupStage.placeholderCallPopsByInstruction,
                  context.returnJumps,
                  context.bodyStartInstructionIndex);
              size_t jumpIndex = function.instructions.size();
              function.instructions.push_back({IrOpcode::Jump, 0});
              context.returnJumps.push_back(jumpIndex);
              return true;
            }
            emitFileScopeCleanupAll();
            function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal)});
            if (returnHasValue) {
              function.instructions.push_back({IrOpcode::PushI64, 4294967296ull});
              function.instructions.push_back({IrOpcode::MulI64, 0});
              function.instructions.push_back({IrOpcode::ReturnI64, 0});
            } else {
              function.instructions.push_back({IrOpcode::ReturnI32, 0});
            }
            return true;
          };

          auto tryEmitStdlibResultSumTry = [&](bool &emittedOut) -> bool {
            emittedOut = false;
            const Definition *sumDef = nullptr;
            const SumVariant *okVariant = nullptr;
            const SumVariant *errorVariant = nullptr;
            LoweredSumPayloadStorageInfo okPayload;
            LoweredSumPayloadStorageInfo errorPayload;

            auto resultValueMatchesPayload =
                [&](const LoweredSumPayloadStorageInfo &payload) -> bool {
              if (payloadIsVectorRecordOfResultValue(payload)) {
                return true;
              }
              if (resultInfo.valueCollectionKind != LocalInfo::Kind::Value ||
                  resultInfo.valueMapKeyKind != LocalInfo::ValueKind::Unknown ||
                  resultInfo.valueIsFileHandle) {
                return false;
              }
              if (payload.isAggregate) {
                return !resultInfo.valueStructType.empty() &&
                       payload.structPath == resultInfo.valueStructType;
              }
              return resultInfo.valueStructType.empty() &&
                     payload.valueKind == resultInfo.valueKind;
            };

            auto resultErrorMatchesPayload =
                [&](const LoweredSumPayloadStorageInfo &payload) -> bool {
              std::string errorStructPath;
              if (resolveStructTypeName(
                      resultInfo.errorType, expr.namespacePrefix, errorStructPath)) {
                return payload.isAggregate && payload.structPath == errorStructPath;
              }
              const LocalInfo::ValueKind errorKind = valueKindFromTypeName(resultInfo.errorType);
              return errorKind != LocalInfo::ValueKind::Unknown && !payload.isAggregate &&
                     payload.valueKind == errorKind;
            };

            auto stdlibResultSumMatchesResultInfo = [&](const Definition &candidateDef) -> bool {
              if (!sumHelpers.isStdlibResultSumDefinition(candidateDef)) {
                return false;
              }
              const SumVariant *candidateOk = sumHelpers.findSumVariantByName(candidateDef, "ok");
              const SumVariant *candidateError = sumHelpers.findSumVariantByName(candidateDef, "error");
              if (candidateOk == nullptr || candidateError == nullptr ||
                  !candidateError->hasPayload) {
                return false;
              }
              if (resultInfo.hasValue != candidateOk->hasPayload) {
                return false;
              }
              LoweredSumPayloadStorageInfo candidateOkPayload;
              LoweredSumPayloadStorageInfo candidateErrorPayload;
              if (candidateOk->hasPayload &&
                  !sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                      candidateDef, *candidateOk, "try operand candidate ok payload", candidateOkPayload)) {
                return false;
              }
              if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                      candidateDef,
                      *candidateError,
                      "try operand candidate error payload",
                      candidateErrorPayload)) {
                return false;
              }
              return (!resultInfo.hasValue || resultValueMatchesPayload(candidateOkPayload)) &&
                     resultErrorMatchesPayload(candidateErrorPayload);
            };

            auto resolveStdlibResultSumDefinitionForOperand =
                [&](const Expr &operandExpr) -> const Definition * {
              auto returnInfoUsesPackedScalarResult =
                  [&](const ReturnInfo &returnInfo) {
                if (!returnInfo.isResult || returnInfo.returnsArray) {
                  return false;
                }
                const bool valueUsesPackedScalar =
                    !returnInfo.resultHasValue ||
                    (returnInfo.resultValueCollectionKind == LocalInfo::Kind::Value &&
                     returnInfo.resultValueStructType.empty() &&
                     returnInfo.resultValueKind != LocalInfo::ValueKind::Unknown);
                const bool errorUsesPackedScalar =
                    valueKindFromTypeName(returnInfo.resultErrorType) !=
                    LocalInfo::ValueKind::Unknown;
                return valueUsesPackedScalar && errorUsesPackedScalar;
              };
              if (operandExpr.kind == Expr::Kind::Name) {
                auto operandIt = localsIn.find(operandExpr.name);
                if (operandIt != localsIn.end()) {
                  const Definition *localSumDef = sumHelpers.resolveSumDefinitionForLocalInfo(operandIt->second);
                  if (localSumDef != nullptr && stdlibResultSumMatchesResultInfo(*localSumDef)) {
                    return localSumDef;
                  }
                  if (!error.empty()) {
                    return nullptr;
                  }
                }
                return nullptr;
              }

              if (operandExpr.kind == Expr::Kind::Call) {
                if (const Definition *calleeDef = resolveDefinitionCall(operandExpr);
                    calleeDef != nullptr) {
                  // A definition declared to return the stdlib Result sum returns its storage.
                  if (const Definition *returnSumDef =
                          sumHelpers.declaredStdlibResultSumReturn(*calleeDef);
                      returnSumDef != nullptr && stdlibResultSumMatchesResultInfo(*returnSumDef)) {
                    return returnSumDef;
                  }
                  if (!error.empty()) {
                    return nullptr;
                  }
                  ReturnInfo operandReturnInfo;
                  if (getReturnInfo(calleeDef->fullPath, operandReturnInfo) &&
                      returnInfoUsesPackedScalarResult(operandReturnInfo)) {
                    return nullptr;
                  }
                }
              }

              std::string operandStructPath = inferStructExprPath(operandExpr, localsIn);
              if (!operandStructPath.empty()) {
                const Definition *operandSumDef =
                    sumHelpers.resolveSumDefinitionForTypeText(operandStructPath, operandExpr.namespacePrefix);
                if (operandSumDef != nullptr && stdlibResultSumMatchesResultInfo(*operandSumDef)) {
                  return operandSumDef;
                }
                if (!error.empty()) {
                  return nullptr;
                }
              }
              if (operandExpr.kind != Expr::Kind::Call) {
                return nullptr;
              }

              if (const Definition *calleeDef = resolveDefinitionCall(operandExpr);
                  calleeDef != nullptr) {
                for (const auto &transform : calleeDef->transforms) {
                  if (transform.name != "return" ||
                      transform.templateArgs.size() != 1) {
                    continue;
                  }
                  const Definition *returnSumDef =
                      sumHelpers.resolveSumDefinitionForTypeText(
                          trimTemplateTypeText(transform.templateArgs.front()),
                          calleeDef->namespacePrefix);
                  if (returnSumDef != nullptr &&
                      stdlibResultSumMatchesResultInfo(*returnSumDef)) {
                    return returnSumDef;
                  }
                  if (!error.empty()) {
                    return nullptr;
                  }
                }
              }

              std::vector<const Definition *> candidates;
              for (const auto &entry : defMap) {
                const Definition *candidateDef = entry.second;
                if (candidateDef == nullptr || !stdlibResultSumMatchesResultInfo(*candidateDef)) {
                  if (!error.empty()) {
                    return nullptr;
                  }
                  continue;
                }
                candidates.push_back(candidateDef);
              }
              std::sort(candidates.begin(),
                        candidates.end(),
                        [](const Definition *left, const Definition *right) {
                          return left->fullPath < right->fullPath;
                        });
              candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
              if (candidates.size() > 1) {
                error = "native backend try found ambiguous stdlib Result sum operand";
                return nullptr;
              }
              return candidates.empty() ? nullptr : candidates.front();
            };

            auto resolveCurrentStdlibResultReturnSumDefinition = [&]() -> const Definition * {
              if (!currentReturnResult.has_value()) {
                return nullptr;
              }
              const std::string &definitionPath =
                  activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
              auto defIt = defMap.find(definitionPath);
              if (defIt == defMap.end() || defIt->second == nullptr) {
                return nullptr;
              }
              for (const auto &transform : defIt->second->transforms) {
                if (transform.name != "return" || transform.templateArgs.size() != 1) {
                  continue;
                }
                const Definition *returnSumDef =
                    sumHelpers.resolveSumDefinitionForTypeText(trimTemplateTypeText(transform.templateArgs.front()),
                                                    defIt->second->namespacePrefix);
                if (returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
                  return returnSumDef;
                }
                break;
              }
              const auto &semanticTargets = callResolutionAdapters.semanticProductTargets;
              if (semanticTargets.hasSemanticProduct) {
                const SemanticProgramReturnFact *returnFact =
                    findSemanticProductReturnFactByPath(semanticTargets, definitionPath);
                if (returnFact != nullptr) {
                  auto resolveSemanticReturnSum =
                      [&](const std::string &typeText, SymbolId typeTextId) -> const Definition * {
                    return sumHelpers.resolveSumDefinitionForTypeText(
                        resolveSemanticProductTypeText(semanticTargets.semanticProgram,
                                                       typeText,
                                                       typeTextId),
                        defIt->second->namespacePrefix);
                  };
                  if (const Definition *returnSumDef =
                          resolveSemanticReturnSum(returnFact->structPath,
                                                   returnFact->structPathId);
                      returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
                    return returnSumDef;
                  }
                  if (const Definition *returnSumDef =
                          resolveSemanticReturnSum(returnFact->bindingTypeText,
                                                   returnFact->bindingTypeTextId);
                      returnSumDef != nullptr && sumHelpers.isStdlibResultSumDefinition(*returnSumDef)) {
                    return returnSumDef;
                  }
                }
              }
              return nullptr;
            };

            sumDef = resolveStdlibResultSumDefinitionForOperand(expr.args.front());
            if (sumDef == nullptr) {
              return error.empty();
            }
            okVariant = sumHelpers.findSumVariantByName(*sumDef, "ok");
            errorVariant = sumHelpers.findSumVariantByName(*sumDef, "error");
            if (okVariant == nullptr || errorVariant == nullptr ||
                okVariant->hasPayload != resultInfo.hasValue ||
                !errorVariant->hasPayload) {
              error = resultInfo.hasValue
                          ? "native backend requires stdlib Result ok/error payload variants"
                          : "native backend requires status-only stdlib Result unit ok and error payload variants";
              return false;
            }
            if (okVariant->hasPayload &&
                !sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                    *sumDef, *okVariant, "try source ok payload", okPayload)) {
              if (error.empty()) {
                error = sumHelpers.unsupportedSumPayloadError(*sumDef, *okVariant);
              }
              return false;
            }
            if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                    *sumDef, *errorVariant, "try source error payload", errorPayload)) {
              if (error.empty()) {
                error = sumHelpers.unsupportedSumPayloadError(*sumDef, *errorVariant);
              }
              return false;
            }

            auto emitLoadIntBackedErrorPayload = [&](int32_t sumPtrLocal) -> bool {
              if (!errorPayload.isAggregate) {
                if (errorPayload.valueKind != LocalInfo::ValueKind::Int32) {
                  error =
                      "native backend requires int-backed stdlib Result error payloads (try over " +
                      sumDef->fullPath + ")";
                  return false;
                }
                sumHelpers.emitLoadSumSlotIndirect(sumPtrLocal, 2);
                return true;
              }
              StructSlotLayoutInfo layout;
              if (!resolveStructSlotLayout(errorPayload.structPath, layout)) {
                return false;
              }
              if (layout.fields.size() != 1 || layout.fields.front().slotOffset < 0 ||
                  !layout.fields.front().structPath.empty() ||
                  layout.fields.front().valueKind != LocalInfo::ValueKind::Int32) {
                error =
                    "native backend requires int-backed stdlib Result error payloads (try over " +
                    sumDef->fullPath + ")";
                return false;
              }
              sumHelpers.emitLoadSumSlotIndirect(sumPtrLocal, 2 + layout.fields.front().slotOffset);
              return true;
            };

            auto emitLoadOkPayload = [&](int32_t sumPtrLocal) -> bool {
              if (!okVariant->hasPayload) {
                function.instructions.push_back({IrOpcode::PushI32, 0});
                return true;
              }
              if (okPayload.isAggregate) {
                function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal)});
                function.instructions.push_back({IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes});
                function.instructions.push_back({IrOpcode::AddI64, 0});
                return true;
              }
              sumHelpers.emitLoadSumSlotIndirect(sumPtrLocal, 2);
              return true;
            };

            auto emitCopyTryResultErrorPayload =
                [&](const Definition &sourceSumDef,
                    const SumVariant &sourceErrorVariant,
                    const Definition &targetSumDef,
                    const SumVariant &targetErrorVariant,
                    int32_t sourceSumPtrLocal,
                    int32_t targetBaseLocal) -> bool {
              LoweredSumPayloadStorageInfo sourcePayload;
              LoweredSumPayloadStorageInfo targetPayload;
              if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                      sourceSumDef,
                      sourceErrorVariant,
                      "try source error payload copy",
                      sourcePayload)) {
                if (error.empty()) {
                  error = sumHelpers.unsupportedSumPayloadError(sourceSumDef, sourceErrorVariant);
                }
                return false;
              }
              if (!sumHelpers.resolveSemanticProductSumPayloadStorageInfo(
                      targetSumDef,
                      targetErrorVariant,
                      "try target error payload copy",
                      targetPayload)) {
                if (error.empty()) {
                  error = sumHelpers.unsupportedSumPayloadError(targetSumDef, targetErrorVariant);
                }
                return false;
              }
              if (sourcePayload.isAggregate != targetPayload.isAggregate ||
                  sourcePayload.valueKind != targetPayload.valueKind ||
                  sourcePayload.structPath != targetPayload.structPath ||
                  sourcePayload.slotCount != targetPayload.slotCount) {
                error = "native backend try requires matching stdlib Result error payload storage";
                return false;
              }
              if (sourcePayload.isAggregate) {
                const int32_t srcPtrLocal = allocTempLocal();
                function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(sourceSumPtrLocal)});
                function.instructions.push_back({IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes});
                function.instructions.push_back({IrOpcode::AddI64, 0});
                function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
                const int32_t destPtrLocal = allocTempLocal();
                function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(targetBaseLocal + 2)});
                function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal)});
                return emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, sourcePayload.slotCount);
              }
              sumHelpers.emitLoadSumSlotIndirect(sourceSumPtrLocal, 2);
              function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(targetBaseLocal + 2)});
              return true;
            };

            auto emitReturnStdlibResultErrorPayload =
                [&](int32_t sourceSumPtrLocal,
                    const Definition &sourceSumDef,
                    const SumVariant &sourceErrorVariant,
                    const Definition &targetSumDef) -> bool {
              const SumVariant *targetErrorVariant = sumHelpers.findSumVariantByName(targetSumDef, "error");
              if (targetErrorVariant == nullptr || !targetErrorVariant->hasPayload) {
                error = "native backend requires stdlib Result error payload variant";
                return false;
              }
              int32_t totalSlots = 0;
              if (!sumHelpers.loweredSumSlotCount(targetSumDef, totalSlots)) {
                if (!error.empty()) {
                  return false;
                }
                error = "native backend does not support sum payload type on " +
                        targetSumDef.fullPath;
                return false;
              }
              const int32_t baseLocal = nextLocal;
              nextLocal += totalSlots;
              const int32_t ptrLocal = nextLocal++;
              sumHelpers.emitLoweredSumHeader(baseLocal, totalSlots);
              function.instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
              function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
              int32_t targetErrorTag = 0;
              if (!sumHelpers.resolveSemanticProductSumVariantTag(
                      targetSumDef, *targetErrorVariant, "try target error", targetErrorTag)) {
                return false;
              }
              function.instructions.push_back(
                  {IrOpcode::PushI32, static_cast<uint64_t>(targetErrorTag)});
              function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + 1)});
              if (!emitCopyTryResultErrorPayload(sourceSumDef,
                                                 sourceErrorVariant,
                                                 targetSumDef,
                                                 *targetErrorVariant,
                                                 sourceSumPtrLocal,
                                                 baseLocal)) {
                return false;
              }
              if (activeInlineContext) {
                InlineContext &context = *activeInlineContext;
                if (context.returnLocal < 0) {
                  error = "native backend missing inline return local";
                  return false;
                }
                emitNestedScopeCleanupForInlineExit(context);
                function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal)});
                function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(context.returnLocal)});
                ir_lowerer::emitInlineExitOperandStackPop(
                    function,
                    setupStage.outModule,
                    &setupStage.placeholderCallPopsByInstruction,
                    context.returnJumps,
                    context.bodyStartInstructionIndex);
                size_t jumpIndex = function.instructions.size();
                function.instructions.push_back({IrOpcode::Jump, 0});
                context.returnJumps.push_back(jumpIndex);
                return true;
              }
              // A real call returns the error in the block of its caller, as a `return` of a struct does.
              const int32_t callerBlockLocal =
                  setupLocalsOrchestration.entryReturnConfig.realCallStructReturnLocal;
              if (callerBlockLocal >= 0) {
                if (!emitStructCopyFromPtrs(callerBlockLocal, ptrLocal, totalSlots)) {
                  return false;
                }
                emitFileScopeCleanupAll();
                function.instructions.push_back(
                    {IrOpcode::LoadLocal, static_cast<uint64_t>(callerBlockLocal)});
                function.instructions.push_back({IrOpcode::ReturnI64, 0});
                return true;
              }
              emitFileScopeCleanupAll();
              function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal)});
              function.instructions.push_back({IrOpcode::ReturnI64, 0});
              return true;
            };

            const Definition *returnSumDef = resolveCurrentStdlibResultReturnSumDefinition();

            const int32_t sumPtrLocal = resultLocal;
            int32_t sourceOkTag = 0;
            if (!sumHelpers.resolveSemanticProductSumVariantTag(*sumDef, *okVariant, "try source ok", sourceOkTag)) {
              return false;
            }
            sumHelpers.emitSumTagComparison(sumPtrLocal, sourceOkTag);
            size_t jumpError = function.instructions.size();
            function.instructions.push_back({IrOpcode::JumpIfZero, 0});
            if (!emitLoadOkPayload(sumPtrLocal)) {
              return false;
            }
            size_t jumpEnd = function.instructions.size();
            function.instructions.push_back({IrOpcode::Jump, 0});
            size_t errorIndex = function.instructions.size();
            function.instructions[jumpError].imm = static_cast<int32_t>(errorIndex);
            const int32_t errorLocal = allocTempLocal();
            if (!emitLoadIntBackedErrorPayload(sumPtrLocal)) {
              return false;
            }
            function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal)});
            if (returnSumDef != nullptr) {
              if (!emitOnErrorHandlerCall(errorLocal)) {
                return false;
              }
              if (!emitReturnStdlibResultErrorPayload(sumPtrLocal, *sumDef, *errorVariant, *returnSumDef)) {
                return false;
              }
            } else if (!emitOnErrorReturn(errorLocal)) {
              return false;
            }
            size_t endIndex = function.instructions.size();
            function.instructions[jumpEnd].imm = static_cast<int32_t>(endIndex);
            emittedOut = true;
            return true;
          };

