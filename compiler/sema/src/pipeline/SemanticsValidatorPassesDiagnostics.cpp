#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CollectionHelperNames.h"

#include <string>
#include <string_view>

namespace primec::semantics {

namespace {

bool isBuiltinCollectionHelperName(std::string_view helperName) {
  return helperName == "count" || helperName == "capacity" || helperName == "contains" ||
         helperName == collection_helpers::kCountRef ||
         helperName == collection_helpers::kContainsRef ||
         collection_helpers::isTryAtHelperName(helperName) ||
         collection_helpers::isAtHelperName(helperName) ||
         collection_helpers::isAtUnsafeHelperName(helperName) || helperName == "insert" ||
         collection_helpers::isGetHelperName(helperName) ||
         collection_helpers::isRefHelperName(helperName) ||
         helperName == collection_helpers::kInsertRef || helperName == "push" ||
         helperName == "pop" || helperName == "reserve" || helperName == "clear" ||
         helperName == "remove_at" || helperName == "remove_swap" || helperName == "to_soa" ||
         collection_helpers::isToAosHelperName(helperName);
}

// TODO-4809: rooted same-path map count/count_ref user shadow. The prefix
// is assembled rather than spelled literally, matching the vector and map
// same-path branch in TemplateMonomorphExpressionRewrite.cpp.
bool isRootedKeyValueCountShadowPath(const std::string &path) {
  static const std::string rootedPrefix = "/" + std::string("map") + "/";
  return path == rootedPrefix + "count" || path == rootedPrefix + collection_helpers::kCountRef;
}

bool isFlowEffectDiagnosticMessage(const std::string &message) {
  return message.rfind("execution effects must be a subset of enclosing effects on ", 0) == 0 ||
         message.rfind("capability requires matching effect on ", 0) == 0 ||
         message.rfind("duplicate effects transform on ", 0) == 0 ||
         message.rfind("duplicate capabilities transform on ", 0) == 0;
}

bool isLoopBlockEnvelope(const Expr &candidate) {
  if (candidate.kind() != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall) {
    return false;
  }
  if (!candidate.args().empty() || !candidate.templateArgs().empty()) {
    return false;
  }
  if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
    return false;
  }
  return true;
}

bool isCanonicalKeyValueAccessHelperPath(std::string_view path) {
  std::string normalizedPath(path);
  if (const size_t suffix = normalizedPath.find("__"); suffix != std::string::npos) {
    normalizedPath.erase(suffix);
  }
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  const std::string canonicalRoot = std::string(metadata->canonicalPath) + "/";
  if (normalizedPath.rfind(canonicalRoot, 0) != 0) {
    return false;
  }
  const std::string_view helperName = resolveStdlibSurfaceMemberName(*metadata, normalizedPath);
  return collection_helpers::isAtHelperName(helperName) ||
         collection_helpers::isAtUnsafeHelperName(helperName);
}

} // namespace

// One implementation serves executions and definitions (TODO-5960). The owner
// supplies what differs: the parameter list (empty for an execution), the
// related-span label and position, and the expressions to scan.
void TypeChecker::collectIntraBodyCallDiagnostics(const IntraBodyCallOwner &owner,
                                                  std::vector<SemanticDiagnosticRecord> &out) {
  const std::vector<ParameterInfo> &ownerParams = owner.params;
  std::unordered_map<std::string, BindingInfo> ownerLocals;
  ownerLocals.reserve(ownerParams.size());
  for (const auto &param : ownerParams) {
    ownerLocals.emplace(param.name, param.binding);
  }

  auto appendOwnerRecord = [&](const Expr &expr, std::string message) {
    SemanticDiagnosticRecord record;
    record.message = std::move(message);
    if (expr.sourceLine > 0 && expr.sourceColumn > 0) {
      record.primarySpan.line = expr.sourceLine;
      record.primarySpan.column = expr.sourceColumn;
      record.primarySpan.endLine = expr.sourceLine;
      record.primarySpan.endColumn = expr.sourceColumn;
      record.hasPrimarySpan = true;
    }
    if (owner.sourceLine > 0 && owner.sourceColumn > 0) {
      SemanticDiagnosticRelatedSpan related;
      related.span.line = owner.sourceLine;
      related.span.column = owner.sourceColumn;
      related.span.endLine = owner.sourceLine;
      related.span.endColumn = owner.sourceColumn;
      related.label = owner.label;
      record.relatedSpans.push_back(std::move(related));
    }
    out.push_back(std::move(record));
  };

  auto isBuiltinCall = [&](const Expr &expr) -> bool {
    if (expr.isMethodCall) {
      return false;
    }
    if (isRootBuiltinName(expr.name())) {
      return true;
    }
    if (isIfCall(expr) || isMatchCall(expr) || isPickCall(expr) || isLoopCall(expr) ||
        isWhileCall(expr) || isForCall(expr) || isRepeatCall(expr) || isReturnCall(expr) ||
        isBlockCall(expr) || isLoopBlockEnvelope(expr)) {
      return true;
    }
    const std::string resolved = nameResolver_.resolveCalleePath(expr);
    // TODO-4809: template monomorphization rewrites bare `count(m)` /
    // `count_ref(m)` on a map receiver to the rooted same-path user shadow
    // (the map twin of the rooted vector count/capacity shadows).
    // `isSimpleCallName` maps that rooted spelling back to bare `count`
    // through the key-value member resolver, so without this exemption the
    // call would be classified as a builtin and skipped.
    if (isRootedKeyValueCountShadowPath(resolved) && nameResolver_.hasDefinitionPath(resolved)) {
      return false;
    }
    std::string builtinName;
    std::string namespacedCollection;
    std::string namespacedHelper;
    const bool isNamespacedCollectionHelper =
        getNamespacedCollectionHelperName(expr, namespacedCollection, namespacedHelper);
    const bool isVisibleCanonicalKeyValueAccessBuiltin =
        isCanonicalKeyValueAccessHelperPath(resolved) &&
        (nameResolver_.hasDefinitionPath(resolved) ||
         nameResolver_.hasDeclaredDefinitionPath(resolved) ||
         nameResolver_.hasImportedDefinitionPath(resolved));
    const bool isCollectionHelperBuiltin =
        isSimpleCallName(expr, "count") || isSimpleCallName(expr, "capacity") ||
        isSimpleCallName(expr, collection_helpers::kCountRef) ||
        (!expr.isMethodCall && isSimpleCallName(expr, "contains")) ||
        (!expr.isMethodCall && isSimpleCallName(expr, collection_helpers::kContainsRef)) ||
        isSimpleCallName(expr, "tryAt") || isSimpleCallName(expr, collection_helpers::kTryAtRef) ||
        isSimpleCallName(expr, "at") || isSimpleCallName(expr, collection_helpers::kAtRef) ||
        isSimpleCallName(expr, "at_unsafe") ||
        isSimpleCallName(expr, collection_helpers::kAtUnsafeRef) || isSimpleCallName(expr, "get") ||
        isSimpleCallName(expr, collection_helpers::kGetRef) || isSimpleCallName(expr, "ref") ||
        isSimpleCallName(expr, collection_helpers::kRefRef) || isSimpleCallName(expr, "insert") ||
        isSimpleCallName(expr, collection_helpers::kInsertRef) || isSimpleCallName(expr, "push") ||
        isSimpleCallName(expr, "pop") || isSimpleCallName(expr, "reserve") ||
        isSimpleCallName(expr, "clear") || isSimpleCallName(expr, "remove_at") ||
        isSimpleCallName(expr, "remove_swap") || isSimpleCallName(expr, "to_soa") ||
        isSimpleCallName(expr, collection_helpers::kToAos) ||
        isSimpleCallName(expr, collection_helpers::kToAosRef) ||
        (isNamespacedCollectionHelper && namespacedCollection != "map" &&
         isBuiltinCollectionHelperName(namespacedHelper)) ||
        isVisibleCanonicalKeyValueAccessBuiltin;
    const bool isCollectionBuiltin =
        state_.defMap.count(resolved) == 0 && getBuiltinCollectionName(expr, builtinName);
    const bool isDirectFileErrorBuiltin = resolved == "/file_error/why";
    // The validator treats these as builtins before any definition lookup (the uninitialized-storage
    // branch of the call-form rules), so a stdlib definition that uses them is not an unknown call.
    const bool isUninitializedStorageBuiltin =
        isSimpleCallName(expr, "uninitialized") || isSimpleCallName(expr, "init") ||
        isSimpleCallName(expr, "drop") || isSimpleCallName(expr, "borrow");
    // `/soa/get(values, i)` and the other legacy SoA read/ref spellings are resolved by the validator's own SoA
    // receiver rules. Definition bodies are rewritten to the canonical helper before collection, an execution
    // argument is not, so the collector leaves the call to the validator that runs next instead of calling the
    // un-rewritten spelling an unknown target.
    std::string soaHelperName;
    const bool isSoaSurfaceReadHelper =
        !expr.isMethodCall && !nameResolver_.hasDefinitionPath(resolved) &&
        splitSoaSurfaceHelperPath(expr.name(), &soaHelperName, nullptr) &&
        isSoaReadRefHelperName(soaHelperName);
    return getBuiltinOperatorName(expr, builtinName) ||
           getBuiltinComparisonName(expr, builtinName) ||
           getBuiltinMutationName(expr, builtinName) ||
           getBuiltinClampName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
           getBuiltinMinMaxName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
           getBuiltinAbsSignName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
           getBuiltinSaturateName(
               expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
           getBuiltinMathName(expr, builtinName, nameResolver_.allowMathBareName(expr.name())) ||
           getBuiltinGpuName(expr, builtinName) || getBuiltinConvertName(expr, builtinName) ||
           getBuiltinArrayAccessName(expr, builtinName) ||
           getBuiltinPointerName(expr, builtinName) ||
           (!expr.isMethodCall && isSimpleCallName(expr, "contains")) ||
           getBuiltinMemoryName(expr, builtinName) || isCollectionBuiltin ||
           isCollectionHelperBuiltin || isDirectFileErrorBuiltin || isUninitializedStorageBuiltin ||
           isSoaSurfaceReadHelper;
  };

  auto describeReflectionCallDiagnostic = [&](const Expr &expr, std::string &messageOut) -> bool {
    messageOut.clear();
    auto isUnboundMetaReceiver = [&](const Expr &receiver) {
      if (receiver.kind() != Expr::Kind::Name || receiver.name() != "meta") {
        return false;
      }
      if (findParamBinding(ownerParams, receiver.name()) != nullptr) {
        return false;
      }
      return ownerLocals.find(receiver.name()) == ownerLocals.end();
    };
    if (expr.isMethodCall && !expr.args().empty()) {
      const Expr &receiver = expr.args().front();
      if (isUnboundMetaReceiver(receiver)) {
        if (isReflectionMetadataQueryName(expr.name())) {
          messageOut =
              "reflection metadata queries are compile-time only and not yet implemented: meta." +
              expr.name();
          return true;
        }
        if (expr.name() == "object" || expr.name() == "table") {
          messageOut = "runtime reflection objects/tables are unsupported: meta." + expr.name();
          return true;
        }
        messageOut = "unsupported reflection metadata query: meta." + expr.name();
        return true;
      }
    }
    const std::string resolved = nameResolver_.resolveCalleePath(expr);
    if (state_.defMap.count(resolved) > 0) {
      return false;
    }
    if (isReflectionMetadataQueryPath(resolved)) {
      messageOut =
          "reflection metadata queries are compile-time only and not yet implemented: " + resolved;
      return true;
    }
    if (isRuntimeReflectionPath(resolved)) {
      messageOut = "runtime reflection objects/tables are unsupported: " + resolved;
      return true;
    }
    if (resolved.rfind("/meta/", 0) == 0) {
      const std::string queryName = resolved.substr(6);
      if (!queryName.empty() && queryName.find('/') == std::string::npos) {
        messageOut = "unsupported reflection metadata query: " + resolved;
        return true;
      }
    }
    return false;
  };

  auto collectResolvedCallArgumentDiagnostic = [&](const Expr &expr,
                                                   const std::string &resolved) -> bool {
    const std::string diagnosticResolved = nameResolver_.diagnosticCallTargetPath(resolved);
    const BuiltinCollectionDispatchResolverAdapters dispatchResolverAdapters;
    const BuiltinCollectionDispatchResolvers dispatchResolvers =
        nameResolver_.makeBuiltinCollectionDispatchResolvers(
            ownerParams, ownerLocals, dispatchResolverAdapters);
    auto appendArgumentTypeMismatch = [&](const std::string &paramName,
                                          const std::string &expectedType,
                                          const std::string &actualType) {
      appendOwnerRecord(expr,
                        "argument type mismatch for " + diagnosticResolved + " parameter " +
                            paramName + ": expected " + expectedType + " got " + actualType);
    };
    auto isCompatibleExperimentalVectorReceiver = [&](const Expr &arg,
                                                      const ParameterInfo &param,
                                                      const std::string &expectedStructPath) {
      std::string expectedElemType;
      std::string actualElemType;
      if (!(nameResolver_.extractCollectionVectorElementType(param.binding, expectedElemType) ||
            nameResolver_.extractCollectionVectorElementTypeFromStructPath(expectedStructPath,
                                                                           expectedElemType))) {
        return false;
      }
      if (dispatchResolvers.resolveVectorTarget != nullptr &&
          dispatchResolvers.resolveVectorTarget(arg, actualElemType) &&
          normalizeBindingTypeName(expectedElemType) == normalizeBindingTypeName(actualElemType)) {
        return true;
      }
      std::vector<std::string> resolvedVectorArgs;
      if (nameResolver_.resolveCallCollectionTemplateArgs(
              arg, "vector", ownerParams, ownerLocals, resolvedVectorArgs) &&
          resolvedVectorArgs.size() == 1 &&
          normalizeBindingTypeName(expectedElemType) ==
              normalizeBindingTypeName(resolvedVectorArgs.front())) {
        return true;
      }
      std::string inferredTypeText;
      if (!inference_.inferQueryExprTypeText(arg, ownerParams, ownerLocals, inferredTypeText) ||
          inferredTypeText.empty()) {
        return false;
      }
      std::string inferredBase;
      std::string inferredArgText;
      if (!splitTemplateTypeName(inferredTypeText, inferredBase, inferredArgText)) {
        return false;
      }
      std::vector<std::string> inferredArgs;
      if (!splitTopLevelTemplateArgs(inferredArgText, inferredArgs) || inferredArgs.size() != 1) {
        return false;
      }
      const std::string normalizedInferredBase = normalizeBindingTypeName(inferredBase);
      const bool isCollectionVectorBase =
          isLegacyExperimentalVectorCompatibilityPath(normalizedInferredBase) ||
          isLegacyExperimentalVectorCompatibilityPath("/" + normalizedInferredBase);
      return (normalizedInferredBase == "vector" || normalizedInferredBase == "Vector" ||
              isCollectionVectorBase) &&
             normalizeBindingTypeName(expectedElemType) ==
                 normalizeBindingTypeName(inferredArgs.front());
    };
    // A call that names a sum type is a sum construction (`Maybe{}`, `Maybe{[some] 3i32}`): its arguments are
    // variant tags, not parameters, so the validator's own sum-constructor rule decides it.
    bool handledSumConstructor = false;
    if (!exprs_.validateExplicitSumConstructorExpr(
            ownerParams, ownerLocals, expr, handledSumConstructor)) {
      std::string sumError = std::move(diagnostics_.error());
      diagnostics_.error().clear();
      diagnostics_.clearStructuredDiagnosticContext();
      appendOwnerRecord(expr, std::move(sumError));
      return true;
    }
    if (handledSumConstructor) {
      return false;
    }
    std::string message;
    if (!validateNamedArguments(expr.args(), expr.argNames(), diagnosticResolved, message)) {
      appendOwnerRecord(expr, std::move(message));
      return true;
    }
    if (state_.structNames.count(resolved) > 0) {
      return false;
    }
    auto paramsIt = state_.paramsByDef.find(resolved);
    if (paramsIt == state_.paramsByDef.end()) {
      return false;
    }
    const auto &calleeParams = paramsIt->second;
    if (!validateNamedArgumentsAgainstParams(calleeParams, expr.argNames(), message)) {
      appendOwnerRecord(expr, std::move(message));
      return true;
    }
    std::vector<const Expr *> orderedArgs;
    std::vector<const Expr *> packedArgs;
    size_t packedParamIndex = calleeParams.size();
    std::string orderError;
    if (!buildOrderedArguments(calleeParams,
                               expr.args(),
                               expr.argNames(),
                               orderedArgs,
                               packedArgs,
                               packedParamIndex,
                               orderError)) {
      if (orderError.find("argument count mismatch") != std::string::npos) {
        message = "argument count mismatch for " + diagnosticResolved;
      } else {
        message = std::move(orderError);
      }
      appendOwnerRecord(expr, std::move(message));
      return true;
    }
    std::unordered_set<const Expr *> explicitArgs;
    explicitArgs.reserve(expr.args().size());
    for (const auto &arg : expr.args()) {
      explicitArgs.insert(&arg);
    }

    auto validateArgumentTypeMismatch =
        [&](const Expr &arg, const ParameterInfo &param, const std::string &expectedTypeName) {
          if (expectedTypeName.empty() || expectedTypeName == "auto") {
            return;
          }
          ReturnKind expectedKind = returnKindForTypeName(expectedTypeName);
          if (expectedKind != ReturnKind::Unknown) {
            ReturnKind actualKind = inference_.inferExprReturnKind(arg, ownerParams, ownerLocals);
            if (actualKind == ReturnKind::Unknown || actualKind == ReturnKind::Array ||
                actualKind == expectedKind) {
              return;
            }
            const std::string expectedName = typeNameForReturnKind(expectedKind);
            const std::string actualName = typeNameForReturnKind(actualKind);
            if (expectedName.empty() || actualName.empty()) {
              return;
            }
            appendArgumentTypeMismatch(param.name, expectedName, actualName);
            return;
          }
          const std::string expectedStructPath =
              resolveStructTypePath(expectedTypeName, expr.namespacePrefix(), state_.structNames);
          if (expectedStructPath.empty()) {
            return;
          }
          const std::string actualStructPath =
              inference_.inferStructReturnPath(arg, ownerParams, ownerLocals);
          if (!actualStructPath.empty()) {
            if (actualStructPath != expectedStructPath) {
              if (collection_helpers::isCollectionFamilyRoot(
                      actualStructPath, collection_helpers::CollectionFamily::Vector) &&
                  isLegacyExperimentalVectorCompatibilityTypePath(expectedStructPath)) {
                return;
              }
              if (isCompatibleExperimentalVectorReceiver(arg, param, expectedStructPath)) {
                return;
              }
              appendArgumentTypeMismatch(param.name, expectedStructPath, actualStructPath);
            }
            return;
          }
          ReturnKind actualKind = inference_.inferExprReturnKind(arg, ownerParams, ownerLocals);
          if (actualKind == ReturnKind::Unknown || actualKind == ReturnKind::Array) {
            return;
          }
          const std::string actualName = typeNameForReturnKind(actualKind);
          if (actualName.empty()) {
            return;
          }
          appendArgumentTypeMismatch(param.name, expectedStructPath, actualName);
        };

    auto validateSpreadArgumentTypeMismatch = [&](const Expr &arg,
                                                  const ParameterInfo &param,
                                                  const std::string &expectedTypeName) {
      std::string actualElementType;
      if (!resolveArgsPackElementTypeForExpr(arg, ownerParams, ownerLocals, actualElementType)) {
        appendOwnerRecord(arg, "spread argument requires args<T> value");
        return;
      }
      ReturnKind expectedKind = returnKindForTypeName(expectedTypeName);
      if (expectedKind != ReturnKind::Unknown) {
        ReturnKind actualKind = returnKindForTypeName(actualElementType);
        const bool softwareNumericCompatible =
            (expectedKind == ReturnKind::Integer &&
             (isSignedIntegerReturnKind(actualKind) || isUnsignedIntegerReturnKind(actualKind) ||
              actualKind == ReturnKind::Bool || actualKind == ReturnKind::Integer)) ||
            (expectedKind == ReturnKind::Decimal &&
             (isSignedIntegerReturnKind(actualKind) || isUnsignedIntegerReturnKind(actualKind) ||
              actualKind == ReturnKind::Bool || actualKind == ReturnKind::Float32 ||
              actualKind == ReturnKind::Float64 || actualKind == ReturnKind::Integer ||
              actualKind == ReturnKind::Decimal)) ||
            (expectedKind == ReturnKind::Complex &&
             (isSignedIntegerReturnKind(actualKind) || isUnsignedIntegerReturnKind(actualKind) ||
              actualKind == ReturnKind::Bool || actualKind == ReturnKind::Float32 ||
              actualKind == ReturnKind::Float64 || actualKind == ReturnKind::Integer ||
              actualKind == ReturnKind::Decimal || actualKind == ReturnKind::Complex));
        if (actualKind == ReturnKind::Unknown || actualKind == ReturnKind::Array ||
            actualKind == expectedKind || softwareNumericCompatible) {
          return;
        }
        const std::string expectedName = typeNameForReturnKind(expectedKind);
        const std::string actualName = typeNameForReturnKind(actualKind);
        if (expectedName.empty() || actualName.empty()) {
          return;
        }
        appendArgumentTypeMismatch(param.name, expectedName, actualName);
        return;
      }
      const std::string expectedStructPath =
          resolveStructTypePath(expectedTypeName, expr.namespacePrefix(), state_.structNames);
      if (expectedStructPath.empty()) {
        if (normalizeBindingTypeName(actualElementType) !=
            normalizeBindingTypeName(expectedTypeName)) {
          appendArgumentTypeMismatch(
              param.name, expectedTypeName, normalizeBindingTypeName(actualElementType));
        }
        return;
      }
      const std::string actualStructPath =
          resolveStructTypePath(actualElementType, expr.namespacePrefix(), state_.structNames);
      if (!actualStructPath.empty()) {
        if (actualStructPath != expectedStructPath) {
          appendArgumentTypeMismatch(param.name, expectedStructPath, actualStructPath);
        }
        return;
      }
      appendArgumentTypeMismatch(
          param.name, expectedStructPath, normalizeBindingTypeName(actualElementType));
    };

    for (size_t paramIndex = 0; paramIndex < calleeParams.size(); ++paramIndex) {
      const ParameterInfo &param = calleeParams[paramIndex];
      if (paramIndex == packedParamIndex) {
        std::string packElementType;
        if (!getArgsPackElementType(param.binding, packElementType)) {
          continue;
        }
        std::string packElementBase = packElementType;
        std::string packElementArgs;
        if (splitTemplateTypeName(packElementType, packElementBase, packElementArgs)) {
          packElementType = packElementBase;
        }
        for (const Expr *arg : packedArgs) {
          if (arg == nullptr || explicitArgs.count(arg) == 0) {
            continue;
          }
          if (arg->isSpread) {
            validateSpreadArgumentTypeMismatch(*arg, param, packElementType);
            continue;
          }
          validateArgumentTypeMismatch(*arg, param, packElementType);
        }
        continue;
      }
      const Expr *arg = paramIndex < orderedArgs.size() ? orderedArgs[paramIndex] : nullptr;
      if (arg == nullptr || explicitArgs.count(arg) == 0) {
        continue;
      }
      validateArgumentTypeMismatch(*arg, param, param.binding.typeName);
    }
    return false;
  };

  std::function<void(const Expr &)> scanExpr;
  scanExpr = [&](const Expr &expr) {
    if (expr.kind() == Expr::Kind::Call) {
      std::optional<EffectScope> effectScope;
      if (!expr.isBinding && !expr.transforms().empty()) {
        std::unordered_set<std::string> executionEffects;
        if (!effectChecker_.resolveExecutionEffects(
                expr, state_.currentValidationState.context.activeEffects, executionEffects)) {
          const std::string effectError = diagnostics_.error();
          diagnostics_.error().clear();
          if (isFlowEffectDiagnosticMessage(effectError)) {
            appendOwnerRecord(expr, effectError);
          }
          return;
        }
        effectScope.emplace(state_.currentValidationState.context.activeEffects,
                            std::move(executionEffects));
      }
      if (!expr.isBinding && !expr.isLambda && !expr.name().empty() && !expr.isMethodCall &&
          !expr.isFieldAccess && !isBuiltinCall(expr)) {
        std::string reflectionDiagnostic;
        if (describeReflectionCallDiagnostic(expr, reflectionDiagnostic)) {
          appendOwnerRecord(expr, std::move(reflectionDiagnostic));
          return;
        }
        const std::string resolved = nameResolver_.resolveCalleePath(expr);
        if (!nameResolver_.hasDefinitionPath(resolved)) {
          if (isStdNamespacedVectorCompatibilityHelperPath(resolved, "count") &&
              expr.args().size() != 1) {
            appendOwnerRecord(expr,
                              hasNamedArguments(expr.argNames())
                                  ? "named arguments not supported for builtin calls"
                                  : "argument count mismatch for builtin count");
            return;
          }
          if (isStdNamespacedVectorCompatibilityHelperPath(resolved, "capacity") &&
              expr.args().size() != 1) {
            appendOwnerRecord(expr,
                              hasNamedArguments(expr.argNames())
                                  ? "named arguments not supported for builtin calls"
                                  : "argument count mismatch for builtin capacity");
            return;
          }
          appendOwnerRecord(expr,
                            "unknown call target: " + nameResolver_.formatUnknownCallTarget(expr));
        } else {
          collectResolvedCallArgumentDiagnostic(expr, resolved);
        }
      }
    }
    for (const auto &arg : expr.args()) {
      scanExpr(arg);
    }
    if (isPickCall(expr)) {
      // A pick arm is a variant name (with an optional payload binder), not a
      // call: scan only the arm bodies.
      for (const auto &arm : expr.bodyArguments()) {
        for (const auto &armBody : arm.bodyArguments()) {
          scanExpr(armBody);
        }
      }
      return;
    }
    for (const auto &arg : expr.bodyArguments()) {
      scanExpr(arg);
    }
  };

  for (const Expr *root : owner.roots) {
    scanExpr(*root);
  }
}

void TypeChecker::collectDefinitionIntraBodyCallDiagnostics(
    const Definition &def, std::vector<SemanticDiagnosticRecord> &out) {
  IntraBodyCallOwner owner{"definition: " + def.fullPath,
                           def.sourceLine,
                           def.sourceColumn,
                           state_.paramsByDef[def.fullPath],
                           {}};
  owner.roots.reserve(def.statements.size() + 1);
  for (const auto &stmt : def.statements) {
    owner.roots.push_back(&stmt);
  }
  if (def.returnExpr.has_value()) {
    owner.roots.push_back(&*def.returnExpr);
  }
  collectIntraBodyCallDiagnostics(owner, out);
}

void TypeChecker::collectExecutionIntraBodyCallDiagnostics(
    const Execution &exec, std::vector<SemanticDiagnosticRecord> &out) {
  static const std::vector<ParameterInfo> NoParameters;
  IntraBodyCallOwner owner{
      "execution: " + exec.fullPath, exec.sourceLine, exec.sourceColumn, NoParameters, {}};
  owner.roots.reserve(exec.arguments.size() + exec.bodyArguments.size());
  for (const auto &arg : exec.arguments) {
    owner.roots.push_back(&arg);
  }
  for (const auto &arg : exec.bodyArguments) {
    owner.roots.push_back(&arg);
  }
  collectIntraBodyCallDiagnostics(owner, out);
}

} // namespace primec::semantics
