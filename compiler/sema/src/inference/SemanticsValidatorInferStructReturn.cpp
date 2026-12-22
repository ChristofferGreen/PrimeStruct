#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

namespace {
} // namespace

std::string TypeCheckerInference::inferStructReturnPath(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) {
  if (!state_.structReturnMemoizationEnabled) {
    return inferStructReturnPathImpl(expr, params, locals);
  }
  const uint64_t localsRevision = state_.currentLocalBindingMemoRevision(&locals);
  const ExprStructReturnMemoKey memoKey{
      &expr,
      diagnostics_.currentDefinition(),
      diagnostics_.currentExecution(),
      params.empty() ? nullptr : params.data(),
      params.size(),
      &locals,
      locals.size(),
  };
  const uint64_t fingerprint = exprMemoFingerprint(expr);
  if (const auto memoIt = inferStructReturnMemo_.find(memoKey);
      memoIt != inferStructReturnMemo_.end() &&
      memoIt->second.localsRevision == localsRevision && memoIt->second.fingerprint == fingerprint) {
    return memoIt->second.structPath;
  }
  std::string inferred = inferStructReturnPathImpl(expr, params, locals);
  inferStructReturnMemo_[memoKey] = ExprStructReturnMemoValue{inferred, localsRevision, fingerprint};
  return inferred;
}

std::string TypeCheckerInference::inferStructReturnPathImpl(
    const Expr &expr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) {
  auto isMatrixQuaternionTypePath = [](const std::string &typePath) {
    return typePath == "/std/math/Mat2" || typePath == "/std/math/Mat3" || typePath == "/std/math/Mat4" ||
           typePath == "/std/math/Quat";
  };
  auto matrixDimensionForTypePath = [](const std::string &typePath) -> size_t {
    if (typePath == "/std/math/Mat2") {
      return 2;
    }
    if (typePath == "/std/math/Mat3") {
      return 3;
    }
    if (typePath == "/std/math/Mat4") {
      return 4;
    }
    return 0;
  };
  auto isVectorTypePath = [](const std::string &typePath) {
    return typePath == "/std/math/Vec2" || typePath == "/std/math/Vec3" || typePath == "/std/math/Vec4";
  };
  auto vectorDimensionForTypePath = [](const std::string &typePath) -> size_t {
    if (typePath == "/std/math/Vec2") {
      return 2;
    }
    if (typePath == "/std/math/Vec3") {
      return 3;
    }
    if (typePath == "/std/math/Vec4") {
      return 4;
    }
    return 0;
  };
  auto resolveStructReturnCallTarget = [&](const Expr &callExpr) -> std::string {
    std::string resolvedPath = nameResolver_.resolveCalleePath(callExpr);
    if (callExpr.kind() != Expr::Kind::Call) {
      return resolvedPath;
    }
    if (callExpr.isMethodCall) {
      if (callExpr.args().empty()) {
        return resolvedPath;
      }
      bool isBuiltin = false;
      if (!nameResolver_.resolveMethodTarget(params,
                                             locals,
                                             callExpr.namespacePrefix(),
                                             callExpr.args().front(),
                                             callExpr.name(),
                                             resolvedPath,
                                             isBuiltin)) {
        return resolvedPath;
      }
    }
    return nameResolver_.resolveExprConcreteCallPath(params, locals, callExpr, resolvedPath);
  };
  // `this.field`, `this.method()` and `ref.field`: a Reference/Pointer binding reaches the members of its target struct.
  auto inferReferenceReceiverStruct = [&](const Expr &receiver) -> std::string {
    if (receiver.kind() != Expr::Kind::Name) {
      return "";
    }
    const BindingInfo *binding = findParamBinding(params, receiver.name());
    if (binding == nullptr) {
      const auto localIt = locals.find(receiver.name());
      if (localIt != locals.end()) {
        binding = &localIt->second;
      }
    }
    if (binding == nullptr || (binding->typeName != "Reference" && binding->typeName != "Pointer") ||
        binding->typeTemplateArg.empty()) {
      return "";
    }
    return resolveInferStructTypePath(binding->typeTemplateArg, receiver.namespacePrefix());
  };
  // An indexed element (`items[i].name`, `items[i].view()`): the vector helpers do not forward a struct return path,
  // but the query type of the element is its struct.
  // A method call takes the fallback for the index sugar `items[i]` only: a helper call spelled out by its path
  // keeps the diagnostics of its own path.
  auto inferIndexedElementStruct = [&](const Expr &receiverCall,
                                       bool indexSugarOnly) -> std::string {
    if (receiverCall.kind() != Expr::Kind::Call || receiverCall.isBinding) {
      return "";
    }
    if (indexSugarOnly && (receiverCall.isMethodCall || receiverCall.isFieldAccess ||
                           (receiverCall.name() != "at" && receiverCall.name() != "at_unsafe") ||
                           receiverCall.args().size() != 2)) {
      return "";
    }
    std::string elementType;
    if (!inferQueryExprTypeText(receiverCall, params, locals, elementType) || elementType.empty()) {
      return "";
    }
    const std::string scope =
        !receiverCall.namespacePrefix().empty() || diagnostics_.currentDefinition() == nullptr
            ? receiverCall.namespacePrefix()
            : diagnostics_.currentDefinition()->fullPath;
    return resolveInferStructTypePath(elementType, scope);
  };
  if (expr.kind() == Expr::Kind::Call) {
    if (!expr.isMethodCall &&
        (isSimpleCallName(expr, "take") || isSimpleCallName(expr, "borrow")) &&
        expr.args().size() == 1) {
      BindingInfo storageBinding;
      bool resolvedStorage = false;
      if (resolveUninitializedStorageBinding(
              params, locals, expr.args().front(), storageBinding, resolvedStorage) &&
          resolvedStorage && storageBinding.typeName == "uninitialized" &&
          !storageBinding.typeTemplateArg.empty()) {
        if (std::string collectionPath =
                inferStructReturnCollectionPath(storageBinding.typeTemplateArg, std::string{});
            !collectionPath.empty()) {
          return collectionPath;
        }
        const std::string structPath = resolveInferStructTypePath(
            unwrapReferencePointerTypeText(storageBinding.typeTemplateArg), expr.namespacePrefix());
        if (!structPath.empty()) {
          return structPath;
        }
      }
    }
    std::string pointerBuiltin;
    if (getBuiltinPointerName(expr, pointerBuiltin) && pointerBuiltin == "dereference" &&
        expr.args().size() == 1) {
      const std::string pointeeType =
          inferStructReturnPointerTargetTypeText(expr.args().front(), params, locals);
      if (!pointeeType.empty()) {
        const std::string collectionPath = nameResolver_.normalizeCollectionTypePath(pointeeType);
        std::string unwrappedType = unwrapReferencePointerTypeText(pointeeType);
        std::string structPath = resolveInferStructTypePath(unwrappedType, expr.namespacePrefix());
        // A pointer to the stdlib vector struct yields that struct, as a binding of that struct does; only the
        // builtin `vector<T>` spelling is the collection path.
        if (collection_helpers::isCollectionFamilyRoot(
                collectionPath, collection_helpers::CollectionFamily::Vector) &&
            inferStructReturnCollectionPath(unwrappedType, std::string{}).empty() &&
            !structPath.empty()) {
          return structPath;
        }
        if (!collectionPath.empty()) {
          return collectionPath;
        }
        if (!structPath.empty()) {
          return structPath;
        }
      }
    }
  }
  const BuiltinCollectionDispatchResolverAdapters builtinCollectionDispatchResolverAdapters;
  const BuiltinCollectionDispatchResolvers builtinCollectionDispatchResolvers =
      nameResolver_.makeBuiltinCollectionDispatchResolvers(
          params, locals, builtinCollectionDispatchResolverAdapters);

  if (expr.isLambda) {
    return "";
  }

  // `block() { [String] e{...} e }`: the struct the block yields, read with the block's own bindings in scope.
  if (expr.kind() == Expr::Kind::Call && isBlockCall(expr) && expr.hasBodyArguments &&
      !expr.isMethodCall && expr.args().empty() && expr.templateArgs().empty() &&
      !hasNamedArguments(expr.argNames()) && !expr.bodyArguments().empty() &&
      state_.defMap.find(nameResolver_.resolveCalleePath(expr)) == state_.defMap.end()) {
    std::unordered_map<std::string, BindingInfo> blockLocals = locals;
    const Expr *valueExpr = nullptr;
    for (const Expr &bodyExpr : expr.bodyArguments()) {
      if (bodyExpr.isBinding) {
        BindingInfo info;
        std::optional<std::string> restrictType;
        if (!parseBindingInfo(bodyExpr,
                              bodyExpr.namespacePrefix(),
                              state_.structNames,
                              nameResolver_.importAliases(),
                              info,
                              restrictType,
                              diagnostics_.error(),
                              &state_.sumNames)) {
          return "";
        }
        if (!hasExplicitBindingTypeTransform(bodyExpr) && bodyExpr.args().size() == 1) {
          (void)inferBindingTypeFromInitializer(
              bodyExpr.args().front(), params, blockLocals, info, &bodyExpr);
        }
        insertLocalBinding(blockLocals, bodyExpr.name(), std::move(info));
        continue;
      }
      if (isReturnCall(bodyExpr)) {
        valueExpr = bodyExpr.args().size() == 1 ? &bodyExpr.args().front() : nullptr;
        break;
      }
      valueExpr = &bodyExpr;
    }
    return valueExpr == nullptr ? std::string{}
                                : inferStructReturnPathImpl(*valueExpr, params, blockLocals);
  }

  if (expr.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, expr.name())) {
      if (std::string collectionPath =
              inferStructReturnCollectionPath(paramBinding->typeName, paramBinding->typeTemplateArg);
          !collectionPath.empty()) {
        return collectionPath;
      }
      if (paramBinding->typeName != "Reference" && paramBinding->typeName != "Pointer") {
        return resolveInferStructTypePath(paramBinding->typeName, expr.namespacePrefix());
      }
      return "";
    }
    auto it = locals.find(expr.name());
    if (it != locals.end()) {
      if (std::string collectionPath =
              inferStructReturnCollectionPath(it->second.typeName, it->second.typeTemplateArg);
          !collectionPath.empty()) {
        return collectionPath;
      }
      if (it->second.typeName != "Reference" && it->second.typeName != "Pointer") {
        return resolveInferStructTypePath(it->second.typeName, expr.namespacePrefix());
      }
    }
    return "";
  }

  if (expr.kind() == Expr::Kind::Call) {
    if (!expr.isMethodCall && !expr.isFieldAccess && expr.isBraceConstructor) {
      std::string typeText = expr.name();
      if (!expr.templateArgs().empty()) {
        typeText += "<" + joinTemplateArgs(expr.templateArgs()) + ">";
      }
      const std::string structPath = resolveInferStructTypePath(typeText, expr.namespacePrefix());
      if (!structPath.empty()) {
        return structPath;
      }
    }
    if (isSimpleCallName(expr, "move") && expr.args().size() == 1) {
      return inferStructReturnPath(expr.args().front(), params, locals);
    }
    if (isAssignCall(expr) && expr.args().size() == 2) {
      return inferStructReturnPath(expr.args()[1], params, locals);
    }
    if (isPickCall(expr)) {
      return host_.inferPickExprStructReturnPath(expr, params, locals);
    }
    std::string builtinName;
    if (getBuiltinOperatorName(expr, builtinName) &&
        (builtinName == "plus" || builtinName == "minus") && expr.args().size() == 2) {
      const std::string leftType = inferStructReturnPath(expr.args()[0], params, locals);
      const std::string rightType = inferStructReturnPath(expr.args()[1], params, locals);
      if ((isMatrixQuaternionTypePath(leftType) || isVectorTypePath(leftType)) &&
          leftType == rightType) {
        return leftType;
      }
    }
    if (getBuiltinOperatorName(expr, builtinName) &&
        (builtinName == "multiply" || builtinName == "divide") && expr.args().size() == 2) {
      const std::string leftType = inferStructReturnPath(expr.args()[0], params, locals);
      const std::string rightType = inferStructReturnPath(expr.args()[1], params, locals);
      if (isVectorTypePath(leftType) && rightType.empty() &&
          isInferStructReturnNumericScalarExpr(expr.args()[1], params, locals)) {
        return leftType;
      }
      if (builtinName == "multiply" && isVectorTypePath(rightType) && leftType.empty() &&
          isInferStructReturnNumericScalarExpr(expr.args()[0], params, locals)) {
        return rightType;
      }
    }
    if (getBuiltinOperatorName(expr, builtinName) && builtinName == "multiply" &&
        expr.args().size() == 2) {
      const std::string leftType = inferStructReturnPath(expr.args()[0], params, locals);
      const std::string rightType = inferStructReturnPath(expr.args()[1], params, locals);
      if (isMatrixQuaternionTypePath(leftType)) {
        if (leftType == "/std/math/Quat") {
          if (rightType == "/std/math/Quat") {
            return leftType;
          }
          if (rightType == "/std/math/Vec3") {
            return rightType;
          }
          if (isInferStructReturnNumericScalarExpr(expr.args()[1], params, locals)) {
            return leftType;
          }
          return "";
        }
        if (isMatrixQuaternionTypePath(rightType) && leftType == rightType) {
          return leftType;
        }
        if (isVectorTypePath(rightType) &&
            matrixDimensionForTypePath(leftType) == vectorDimensionForTypePath(rightType)) {
          return rightType;
        }
        if (isInferStructReturnNumericScalarExpr(expr.args()[1], params, locals)) {
          return leftType;
        }
        return "";
      }
      if (isMatrixQuaternionTypePath(rightType)) {
        if (isInferStructReturnNumericScalarExpr(expr.args()[0], params, locals)) {
          return rightType;
        }
        return "";
      }
    }
    if (getBuiltinOperatorName(expr, builtinName) && builtinName == "divide" &&
        expr.args().size() == 2) {
      const std::string leftType = inferStructReturnPath(expr.args()[0], params, locals);
      const std::string rightType = inferStructReturnPath(expr.args()[1], params, locals);
      if (isMatrixQuaternionTypePath(leftType) && rightType.empty() &&
          isInferStructReturnNumericScalarExpr(expr.args()[1], params, locals)) {
        return leftType;
      }
      if (isMatrixQuaternionTypePath(leftType) || isMatrixQuaternionTypePath(rightType)) {
        return "";
      }
    }
    if (expr.isFieldAccess && expr.args().size() == 1) {
      auto isStaticField = [](const Expr &stmt) -> bool {
        for (const auto &transform : stmt.transforms()) {
          if (transform.name == "static" || transform.name == "ctor_only") {
            return true;
          }
        }
        return false;
      };
      std::string receiverStruct;
      if (expr.args().front().kind() == Expr::Kind::Name &&
          findParamBinding(params, expr.args().front().name()) == nullptr &&
          locals.find(expr.args().front().name()) == locals.end()) {
        receiverStruct = resolveInferStructTypePath(expr.args().front().name(),
                                                    expr.args().front().namespacePrefix());
      }
      if (receiverStruct.empty()) {
        receiverStruct = inferStructReturnPath(expr.args().front(), params, locals);
      }
      if (receiverStruct.empty()) {
        receiverStruct = inferReferenceReceiverStruct(expr.args().front());
      }
      if (receiverStruct.empty()) {
        receiverStruct = inferIndexedElementStruct(expr.args().front(), false);
      }
      if (receiverStruct.empty()) {
        return "";
      }
      auto defIt = state_.defMap.find(receiverStruct);
      if (defIt == state_.defMap.end() || !defIt->second) {
        return "";
      }
      const bool isTypeReceiver = expr.args().front().kind() == Expr::Kind::Name &&
                                  findParamBinding(params, expr.args().front().name()) == nullptr &&
                                  locals.find(expr.args().front().name()) == locals.end();
      for (const auto &stmt : defIt->second->statements) {
        if (!stmt.isBinding || isCompileTimeTypeBinding(stmt) || stmt.name() != expr.name()) {
          continue;
        }
        if (isTypeReceiver ? !isStaticField(stmt) : isStaticField(stmt)) {
          continue;
        }
        BindingInfo fieldBinding;
        if (!resolveStructFieldBinding(*defIt->second, stmt, fieldBinding)) {
          return "";
        }
        std::string fieldType = fieldBinding.typeName;
        if ((fieldType == "Reference" || fieldType == "Pointer") && !fieldBinding.typeTemplateArg.empty()) {
          fieldType = fieldBinding.typeTemplateArg;
        }
        return resolveInferStructTypePath(fieldType, expr.namespacePrefix());
      }
      return "";
    }
    if (expr.isMethodCall) {
      if (expr.args().empty()) {
        return "";
      }
      std::string receiverStruct = inferStructReturnPath(expr.args().front(), params, locals);
      if (receiverStruct.empty()) {
        receiverStruct = inferReferenceReceiverStruct(expr.args().front());
      }
      if (receiverStruct.empty()) {
        receiverStruct = inferIndexedElementStruct(expr.args().front(), true);
      }
      if (receiverStruct.empty()) {
        return "";
      }
      std::string methodName = expr.name();
      std::string rawMethodName = expr.name();
      if (!rawMethodName.empty() && rawMethodName.front() == '/') {
        rawMethodName.erase(rawMethodName.begin());
      }
      if (!methodName.empty() && methodName.front() == '/') {
        methodName.erase(methodName.begin());
      }
      std::string namespacedCollection;
      std::string namespacedHelper;
      if (getNamespacedCollectionHelperName(expr, namespacedCollection, namespacedHelper) &&
          !namespacedHelper.empty()) {
        methodName = namespacedHelper;
      }
      const std::string explicitRemovedMethodPath =
          nameResolver_.explicitRemovedCollectionMethodPath(rawMethodName, expr.namespacePrefix());
      const bool preservesExplicitRemovedMethodPath =
          !explicitRemovedMethodPath.empty() &&
          nameResolver_.hasDefinitionPath(explicitRemovedMethodPath) &&
          (collection_helpers::isCollectionFamilyRoot(
               receiverStruct, collection_helpers::CollectionFamily::Vector) ||
           collection_helpers::isCollectionFamilyRoot(receiverStruct,
                                                      collection_helpers::CollectionFamily::Array));
      const bool blocksBuiltinVectorAccessStructReturnForwarding =
          methodName == "at" || methodName == "at_unsafe";
      if (blocksBuiltinVectorAccessStructReturnForwarding &&
          (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Vector) || collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Array))) {
        return "";
      }
      std::string explicitKeyValueHelperName;
      const bool isExplicitKeyValueAccessStructReturnMethod =
          resolveExplicitPublishedKeyValueHelperExprMemberName(
              rawMethodName, expr.namespacePrefix(), explicitKeyValueHelperName) &&
          (explicitKeyValueHelperName == "at" || explicitKeyValueHelperName == "at_unsafe");
      std::vector<std::string> methodCandidates;
      auto appendMethodCandidate = [&](const std::string &candidate) {
        if (candidate.empty()) {
          return;
        }
        for (const auto &existing : methodCandidates) {
          if (existing == candidate) {
            return;
          }
        }
        methodCandidates.push_back(candidate);
      };
      if (preservesExplicitRemovedMethodPath) {
        appendMethodCandidate(explicitRemovedMethodPath);
      }
      if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Vector)) {
        appendMethodCandidate(
            canonicalVectorCompatibilityHelperPathOrFallback(methodName));
        if (methodName != "count" && !blocksBuiltinVectorAccessStructReturnForwarding) {
          appendMethodCandidate(collection_helpers::kRootedArrayPrefix + methodName);
        }
      } else if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Array)) {
        appendMethodCandidate(collection_helpers::kRootedArrayPrefix + methodName);
        if (methodName != "count") {
          if (!blocksBuiltinVectorAccessStructReturnForwarding) {
            appendMethodCandidate(
                canonicalVectorCompatibilityHelperPathOrFallback(methodName));
          }
        }
      } else if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Map)) {
        if (!isExplicitKeyValueAccessStructReturnMethod) {
          appendMethodCandidate(metadataBackedCanonicalKeyValueHelperPath(methodName));
        }
      } else {
        methodCandidates = {receiverStruct + "/" + methodName};
      }
      for (const auto &candidate : methodCandidates) {
        auto structIt = state_.returnStructs.find(candidate);
        if (structIt != state_.returnStructs.end()) {
          return structIt->second;
        }
      }
      auto declaredDefinitionStructReturn = [&](const std::string &candidate) -> std::string {
        for (const Definition *matched :
             nameResolver_.definitionsMatchingPathOrSpecialization(candidate)) {
          const Definition &definition = *matched;
          for (const Transform &transform : definition.transforms) {
            if (transform.name != "return" ||
                transform.templateArgs.size() != 1) {
              continue;
            }
            const std::string structPath =
                resolveInferStructTypePath(transform.templateArgs.front(),
                                           definition.namespacePrefix);
            if (!structPath.empty()) {
              return structPath;
            }
            const std::string rootStructPath =
                resolveInferStructTypePath(transform.templateArgs.front(),
                                           std::string{});
            if (!rootStructPath.empty()) {
              return rootStructPath;
            }
          }
        }
        return {};
      };
      if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Map)) {
        for (const auto &candidate : methodCandidates) {
          std::string candidateKeyValueHelperName;
          if (!resolveCanonicalCompatibilityKeyValueHelperNameFromResolvedPath(
                  candidate, candidateKeyValueHelperName)) {
            continue;
          }
          if (std::string structPath = declaredDefinitionStructReturn(candidate);
              !structPath.empty()) {
            return structPath;
          }
        }
      }
      for (const auto &candidate : methodCandidates) {
        auto defIt = state_.defMap.find(candidate);
        if (defIt == state_.defMap.end()) {
          if (std::string structPath = declaredDefinitionStructReturn(candidate);
              !structPath.empty()) {
            return structPath;
          }
          continue;
        }
        if (!ensureDefinitionReturnKindReady(*defIt->second)) {
          return "";
        }
        auto structIt = state_.returnStructs.find(candidate);
        if (structIt != state_.returnStructs.end()) {
          return structIt->second;
        }
      }
      return "";
    }

    if (isMatchCall(expr)) {
      Expr expanded;
      std::string error;
      if (!lowerMatchToIf(expr, expanded, error)) {
        return "";
      }
      return inferStructReturnPath(expanded, params, locals);
    }
    if (isIfCall(expr) && expr.args().size() == 3) {
      const Expr &thenArg = expr.args()[1];
      const Expr &elseArg = expr.args()[2];
      const Expr *thenValue = nameResolver_.getEnvelopeValueExpr(thenArg, true);
      const Expr *elseValue = nameResolver_.getEnvelopeValueExpr(elseArg, true);
      const Expr &thenExpr = thenValue ? *thenValue : thenArg;
      const Expr &elseExpr = elseValue ? *elseValue : elseArg;
      std::string thenPath = inferStructReturnPath(thenExpr, params, locals);
      if (thenPath.empty()) {
        return "";
      }
      std::string elsePath = inferStructReturnPath(elseExpr, params, locals);
      return (thenPath == elsePath) ? thenPath : "";
    }

    if (const Expr *valueExpr = nameResolver_.getEnvelopeValueExpr(expr, false)) {
      return inferStructReturnPath(*valueExpr, params, locals);
    }

    auto sourceMethodKeyValueHelperPath = [&](const Expr &candidate) -> std::string {
      if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
          !candidate.sourceIsMethodCall || !candidate.namespacePrefix().empty() ||
          candidate.name().empty() || candidate.args().empty()) {
        return {};
      }
      std::string helperName = candidate.name();
      if (!helperName.empty() && helperName.front() == '/') {
        helperName.erase(helperName.begin());
      }
      if (!collection_helpers::isCountHelperName(helperName) &&
          helperName != "size" &&
          !collection_helpers::isContainsHelperName(helperName) &&
          !collection_helpers::isTryAtHelperName(helperName) &&
          !collection_helpers::isAtHelperName(helperName) &&
          !collection_helpers::isAtUnsafeHelperName(helperName) &&
          !collection_helpers::isInsertHelperName(helperName)) {
        return {};
      }
      const size_t receiverIndex =
          nameResolver_.keyValueHelperReceiverIndex(candidate, builtinCollectionDispatchResolvers);
      if (receiverIndex >= candidate.args().size()) {
        return {};
      }
      std::string keyType;
      std::string valueType;
      const bool isKeyValueReceiver =
          builtinCollectionDispatchResolvers.resolveMapTarget != nullptr &&
          builtinCollectionDispatchResolvers.resolveMapTarget(
              candidate.args()[receiverIndex], keyType, valueType);
      keyType.clear();
      valueType.clear();
      const bool isExperimentalKeyValueReceiver =
          builtinCollectionDispatchResolvers.resolveKeyValueTarget != nullptr &&
          builtinCollectionDispatchResolvers.resolveKeyValueTarget(
              candidate.args()[receiverIndex], keyType, valueType);
      if (!isKeyValueReceiver && !isExperimentalKeyValueReceiver) {
        return {};
      }
      return nameResolver_.preferredBareKeyValueHelperTarget(helperName);
    };
    auto definitionStructReturnPath = [&](const std::string &path) -> std::string {
      auto returnStructFromDefinition = [&](const Definition &definition) -> std::string {
        for (const auto &transform : definition.transforms) {
          if (transform.name != "return" || transform.templateArgs.size() != 1) {
            continue;
          }
          const std::string normalizedReturnType =
              normalizeBindingTypeName(transform.templateArgs.front());
          if (std::string structPath =
                  resolveInferStructTypePath(normalizedReturnType,
                                             definition.namespacePrefix);
              !structPath.empty()) {
            return structPath;
          }
          if (std::string collectionPath =
                  nameResolver_.normalizeCollectionTypePath(normalizedReturnType);
              !collectionPath.empty()) {
            return collectionPath;
          }
          const std::string unwrappedReturnType =
              unwrapReferencePointerTypeText(normalizedReturnType);
          if (unwrappedReturnType != normalizedReturnType) {
            if (std::string structPath =
                    resolveInferStructTypePath(unwrappedReturnType,
                                               definition.namespacePrefix);
                !structPath.empty()) {
              return structPath;
            }
            if (std::string collectionPath =
                    nameResolver_.normalizeCollectionTypePath(unwrappedReturnType);
                !collectionPath.empty()) {
              return collectionPath;
            }
          }
          break;
        }
        return {};
      };
      auto templateArgsMatchDefinition = [&](const Definition &definition) -> bool {
        if (expr.templateArgs().empty() || definition.instanceTemplateArgs.empty()) {
          return true;
        }
        if (definition.instanceTemplateArgs.size() != expr.templateArgs().size()) {
          return false;
        }
        auto trimArg = [](const std::string &text) {
          size_t start = 0;
          while (start < text.size() &&
                 std::isspace(static_cast<unsigned char>(text[start])) != 0) {
            ++start;
          }
          size_t end = text.size();
          while (end > start && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
            --end;
          }
          return text.substr(start, end - start);
        };
        for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
          const std::string expectedArg = normalizeBindingTypeName(trimArg(expr.templateArgs()[i]));
          const std::string actualArg =
              normalizeBindingTypeName(trimArg(definition.instanceTemplateArgs[i]));
          if (expectedArg == actualArg) {
            continue;
          }
          const std::string resolvedExpected = resolveTypePath(expectedArg, expr.namespacePrefix());
          const std::string resolvedActual = resolveTypePath(actualArg, definition.namespacePrefix);
          if (resolvedExpected.empty() || resolvedExpected != resolvedActual) {
            return false;
          }
        }
        return true;
      };
      if (auto defIt = state_.defMap.find(path);
          defIt != state_.defMap.end() && defIt->second != nullptr) {
        if (templateArgsMatchDefinition(*defIt->second)) {
          if (std::string structPath = returnStructFromDefinition(*defIt->second);
              !structPath.empty()) {
            return structPath;
          }
        }
        if (defIt->second->templateArgs.empty()) {
          return {};
        }
      }
      for (const Definition *matched :
           nameResolver_.definitionsMatchingPathOrSpecialization(path)) {
        const Definition &definition = *matched;
        if (definition.isGeneratedLambdaClosure || definition.isGeneratedFunctionForwarder ||
            !templateArgsMatchDefinition(definition)) {
          continue;
        }
        // A specialization other than the path itself is chosen by explicit template arguments or because the call
        // names it (`name__t<hash>`). A call that does neither, such as the bare `at` of `v[0]` resolved by
        // spelling to the key/value helper, has no basis to take one instance's return type, and the first
        // instance made for another receiver would answer for it.
        if (definition.fullPath != path && expr.templateArgs().empty() &&
            definition.fullPath != expr.name() && definition.fullPath != "/" + expr.name()) {
          continue;
        }
        if (std::string structPath = returnStructFromDefinition(definition);
            !structPath.empty()) {
          return structPath;
        }
      }
      return {};
    };
    if (const std::string sourceKeyValueHelperPath =
            sourceMethodKeyValueHelperPath(expr);
        !sourceKeyValueHelperPath.empty()) {
      if (std::string structPath =
              definitionStructReturnPath(sourceKeyValueHelperPath);
          !structPath.empty()) {
        return structPath;
      }
    }

    const std::string resolvedDirectPath = resolveStructReturnCallTarget(expr);
    if (std::string structPath = definitionStructReturnPath(resolvedDirectPath);
        !structPath.empty()) {
      return structPath;
    }

    if (expr.kind() == Expr::Kind::Call) {
      std::string accessHelperName;
      if (getBuiltinArrayAccessName(expr, accessHelperName) && !expr.args().empty()) {
        const std::string explicitRemovedMethodPath =
            nameResolver_.explicitRemovedCollectionMethodPath(expr.name(), expr.namespacePrefix());
        const bool preservesExplicitRemovedArrayAccessMethod =
            collection_helpers::isRootedArrayPath(explicitRemovedMethodPath) &&
            nameResolver_.hasDefinitionPath(explicitRemovedMethodPath);
        const bool preservesExplicitCanonicalVectorAccessMethod =
            isCanonicalVectorCompatibilityPath(explicitRemovedMethodPath) &&
            nameResolver_.hasDefinitionPath(explicitRemovedMethodPath);
        size_t receiverIndex = expr.isMethodCall ? 0 : 0;
        if (!expr.isMethodCall && hasNamedArguments(expr.argNames())) {
          bool foundValues = false;
          for (size_t i = 0; i < expr.args().size(); ++i) {
            if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
                *expr.argNames()[i] == "values") {
              receiverIndex = i;
              foundValues = true;
              break;
            }
          }
          if (!foundValues) {
            receiverIndex = 0;
          }
        }
        if (receiverIndex < expr.args().size()) {
          std::string elemType;
          if (builtinCollectionDispatchResolvers.resolveArgsPackAccessTarget(
                  expr.args()[receiverIndex], elemType) ||
              builtinCollectionDispatchResolvers.resolveVectorTarget(expr.args()[receiverIndex],
                                                                     elemType) ||
              builtinCollectionDispatchResolvers.resolveArrayTarget(expr.args()[receiverIndex],
                                                                    elemType) ||
              builtinCollectionDispatchResolvers.resolveStringTarget(expr.args()[receiverIndex])) {
            if (!preservesExplicitRemovedArrayAccessMethod &&
                !preservesExplicitCanonicalVectorAccessMethod) {
              return "";
            }
          }
          if (builtinCollectionDispatchResolvers.resolveSoaVectorTarget(expr.args()[receiverIndex],
                                                                        elemType)) {
            if (std::string structPath = resolveInferStructTypePath(
                    normalizeBindingTypeName(elemType), expr.namespacePrefix());
                !structPath.empty()) {
              return structPath;
            }
          }
        }
      }
      std::string collectionTypePath;
      if (nameResolver_.resolveCallCollectionTypePath(expr, params, locals, collectionTypePath) &&
          collection_helpers::isCollectionFamilyRoot(collectionTypePath,
                                                     collection_helpers::CollectionFamily::Map)) {
        const std::string resolvedCollectionPath = resolveStructReturnCallTarget(expr);
        std::string normalizedCollectionPath = normalizeBindingTypeName(resolvedCollectionPath);
        if (!normalizedCollectionPath.empty() && normalizedCollectionPath.front() != '/') {
          normalizedCollectionPath.insert(normalizedCollectionPath.begin(), '/');
        }
        if (isSpecializedExperimentalKeyValueBackingPath(normalizedCollectionPath) &&
            state_.structNames.count(resolvedCollectionPath) > 0) {
          return resolvedCollectionPath;
        }
        std::vector<std::string> collectionTemplateArgs;
        if (nameResolver_.resolveCallCollectionTemplateArgs(
                expr, "map", params, locals, collectionTemplateArgs) &&
            collectionTemplateArgs.size() == 2) {
          return specializedExperimentalKeyValueStructReturnPath(collectionTemplateArgs);
        }
        auto defIt = state_.defMap.find(resolvedCollectionPath);
        if (defIt != state_.defMap.end() && defIt->second != nullptr) {
          for (const auto &transform : defIt->second->transforms) {
            if (transform.name != "return" || transform.templateArgs.size() != 1) {
              continue;
            }
            std::string keyType;
            std::string valueType;
            if (extractKeyValueCollectionTypesFromTypeText(transform.templateArgs.front(), keyType, valueType)) {
              return specializedExperimentalKeyValueStructReturnPath({keyType, valueType});
            }
          }
        }
        return collection_helpers::kRootedMap;
      }
    }

    const std::string resolvedCallee = resolveStructReturnCallTarget(expr);
    auto resolvedCandidates = inferStructReturnCollectionHelperPathCandidates(resolvedCallee);
    pruneInferStructReturnBuiltinVectorAccessCandidates(
        expr,
        resolvedCallee,
        builtinCollectionDispatchResolvers,
        resolvedCandidates);
    for (const auto &candidate : resolvedCandidates) {
      auto structIt = state_.returnStructs.find(candidate);
      if (structIt != state_.returnStructs.end()) {
        return structIt->second;
      }
    }
    std::string resolved = resolvedCandidates.empty() ? std::string() : resolvedCandidates.front();
    bool hasDefinitionCandidate = false;
    for (const auto &candidate : resolvedCandidates) {
      auto defIt = state_.defMap.find(candidate);
      if (defIt == state_.defMap.end()) {
        continue;
      }
      if (!expr.templateArgs().empty() && defIt->second != nullptr &&
          !defIt->second->instanceTemplateArgs.empty() &&
          defIt->second->instanceTemplateArgs != expr.templateArgs()) {
        // Also check normalized equality so int/i32 and scoped names match.
        bool allMatch = defIt->second->instanceTemplateArgs.size() == expr.templateArgs().size();
        for (size_t i = 0; allMatch && i < expr.templateArgs().size(); ++i) {
          const std::string expectedArg = normalizeBindingTypeName(expr.templateArgs()[i]);
          const std::string actualArg =
              normalizeBindingTypeName(defIt->second->instanceTemplateArgs[i]);
          if (expectedArg != actualArg) {
            const std::string resolvedExpected =
                resolveTypePath(expectedArg, expr.namespacePrefix());
            const std::string resolvedActual =
                resolveTypePath(actualArg, defIt->second->namespacePrefix);
            allMatch = !resolvedExpected.empty() && resolvedExpected == resolvedActual;
          }
        }
        if (!allMatch) {
          continue;
        }
      }
      hasDefinitionCandidate = true;
      if (!ensureDefinitionReturnKindReady(*defIt->second)) {
        return "";
      }
      auto structIt = state_.returnStructs.find(candidate);
      if (structIt != state_.returnStructs.end()) {
        return structIt->second;
      }
      if (resolved.empty()) {
        resolved = candidate;
      }
    }
    std::string collection;
    if (!hasDefinitionCandidate && getBuiltinCollectionName(expr, collection)) {
      if ((collection == "array" || collection == "vector") && expr.templateArgs().size() == 1) {
        return "/" + collection;
      }
      if (collection == "map" && expr.templateArgs().size() == 2) {
        return collection_helpers::kRootedMap;
      }
    }
    if (!resolved.empty() && state_.structNames.count(resolved) > 0) {
      return resolved;
    }
  }

  return "";
}

} // namespace primec::semantics
