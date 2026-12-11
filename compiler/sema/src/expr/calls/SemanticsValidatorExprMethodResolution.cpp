#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <string>
#include <string_view>

namespace primec::semantics {
namespace {

std::string_view fileMethodLeaf(std::string_view path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

std::string_view normalizeFileMethodLeaf(std::string_view methodName) {
  if (methodName == "readByte") {
    return "read_byte";
  }
  if (methodName == "writeLine") {
    return "write_line";
  }
  if (methodName == "writeByte") {
    return "write_byte";
  }
  if (methodName == "writeBytes") {
    return "write_bytes";
  }
  return methodName;
}

bool isFileBuiltinMethodLeaf(std::string_view methodName) {
  methodName = normalizeFileMethodLeaf(methodName);
  return methodName == "write" || methodName == "write_line" ||
         methodName == "write_byte" || methodName == "read_byte" ||
         methodName == "write_bytes" || methodName == "flush" ||
         methodName == "close";
}

} // namespace

bool TypeCheckerExprs::validateExprMethodCallTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const ExprMethodResolutionContext &context,
    const BuiltinCollectionDispatchResolvers &dispatchResolvers,
    const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
    std::string &resolved,
    bool &resolvedMethod,
    bool &usedMethodTarget,
    bool &hasMethodReceiverIndex,
    size_t &methodReceiverIndex) {
  if (!expr.isMethodCall) {
    return true;
  }

  auto failMethodResolutionDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  const auto isValueSurfaceAccessMethodName = [](std::string_view helperName) {
    return helperName == "at" || helperName == "at_unsafe";
  };
  const auto isCanonicalKeyValueAccessMethodName =
      [&](std::string_view helperName) {
    return isValueSurfaceAccessMethodName(helperName) ||
           helperName == "size" ||
           helperName == collection_helpers::kAtRef || helperName == collection_helpers::kAtUnsafeRef;
  };

  const auto &resolveVectorTarget = dispatchResolvers.resolveVectorTarget;
  const auto &resolveKeyValueTargetWithTypes = dispatchResolvers.resolveMapTarget;
  const auto &resolveExperimentalKeyValueTarget =
      dispatchResolvers.resolveKeyValueTarget;
  const std::string normalizedMethodName = nameResolver_.normalizeCollectionMethodName(expr.name());
  auto resolveKeyValueTarget = [&](const Expr &target) -> bool {
    std::string keyType;
    std::string valueType;
    if (resolveKeyValueTargetWithTypes(target, keyType, valueType) ||
        resolveExperimentalKeyValueTarget(target, keyType, valueType)) {
      return true;
    }
    if (nameResolver_.isIndexedArgsPackKeyValueReceiverTarget(target, dispatchResolvers)) {
      return true;
    }
    std::string inferredTypeText;
    return inference_.inferQueryExprTypeText(target, params, locals, inferredTypeText) &&
           returnsKeyValueCollectionType(inferredTypeText);
  };
  const bool isVectorCompatibilityMethod =
      isVectorCompatibilityHelperName(normalizedMethodName);
  auto hasVisibleRootVectorAlias = [&](std::string_view helperName) {
    const std::string samePath = nameResolver_.rootedVectorHelperPath(helperName);
    return nameResolver_.hasDefinitionFamilyPath(samePath) ||
           nameResolver_.hasDefinitionPath(samePath) ||
           nameResolver_.hasDeclaredDefinitionPath(samePath) ||
           nameResolver_.hasImportedDefinitionPath(samePath);
  };
  auto shouldPreferRootVectorAliasForMethodExtraArgs = [&]() {
    if (!expr.isMethodCall || expr.args().size() <= 1 ||
        !(normalizedMethodName == "count" || normalizedMethodName == "capacity") ||
        !hasVisibleRootVectorAlias(normalizedMethodName)) {
      return false;
    }
    for (size_t i = 1; i < expr.args().size(); ++i) {
      if (expr.args()[i].kind() == Expr::Kind::Call ||
          expr.args()[i].kind() == Expr::Kind::BoolLiteral) {
        return false;
      }
    }
    return true;
  };
  if (expr.namespacePrefix().empty() && !expr.args().empty() && isVectorCompatibilityMethod) {
    std::string elemType;
    const bool isVectorReceiver = resolveVectorTarget(expr.args().front(), elemType);
    const std::string canonicalVectorHelperPath =
        canonicalVectorCompatibilityHelperPathOrFallback(normalizedMethodName);
    if (isVectorReceiver && (nameResolver_.hasDefinitionFamilyPath(canonicalVectorHelperPath) ||
                             nameResolver_.hasDefinitionPath(canonicalVectorHelperPath) ||
                             nameResolver_.hasDeclaredDefinitionPath(canonicalVectorHelperPath) ||
                             nameResolver_.hasImportedDefinitionPath(canonicalVectorHelperPath))) {
      // A same-path user definition with a different signature (e.g. an
      // extra marker/index parameter) must shadow the single-arg builtin
      // arity check below, but only when the call spells out the explicit
      // canonical path (e.g. values./std/collections/vector/count(...)) -
      // short-form method-call sugar (values.count(...)) must NOT get
      // automatic precedence-forwarding to a same-path override and stays
      // strict-builtin, per
      // "rejects stdlib canonical vector helper method-precedence
      // forwarding in method-call sugar".
      const auto canonicalHelperParamsIt = state_.paramsByDef.find(canonicalVectorHelperPath);
      const bool hasMatchingRealDefinitionArity =
          expr.name() == canonicalVectorHelperPath &&
          canonicalHelperParamsIt != state_.paramsByDef.end() &&
          canonicalHelperParamsIt->second.size() == expr.args().size();
      if (normalizedMethodName == "count" && expr.args().size() != 1 &&
          !hasMatchingRealDefinitionArity && !shouldPreferRootVectorAliasForMethodExtraArgs()) {
        return failMethodResolutionDiagnostic("argument count mismatch for builtin count");
      }
      if (normalizedMethodName == "capacity" && expr.args().size() != 1 &&
          !hasMatchingRealDefinitionArity && !shouldPreferRootVectorAliasForMethodExtraArgs()) {
        return failMethodResolutionDiagnostic("argument count mismatch for builtin capacity");
      }
      if ((normalizedMethodName == "at" || normalizedMethodName == "at_unsafe") &&
          expr.args().size() == 2 && !hasMatchingRealDefinitionArity) {
        const ReturnKind indexKind = inference_.inferExprReturnKind(expr.args()[1], params, locals);
        if (indexKind != ReturnKind::Int &&
            indexKind != ReturnKind::Int64 &&
            (indexKind != ReturnKind::UInt64 && indexKind != ReturnKind::UInt8)) {
          return failMethodResolutionDiagnostic(normalizedMethodName + " requires integer index");
        }
      }
    }
  }
  auto rejectBuiltinStringCountShadowOnKeyValueAccessReceiver =
      [&](const std::string &resolvedPath) -> bool {
    if (resolvedPath != collection_helpers::kRootedStringCount || expr.args().empty()) {
      return false;
    }
    const Expr &receiverExpr = expr.args().front();
    if (receiverExpr.kind() != Expr::Kind::Call || !receiverExpr.isMethodCall) {
      return false;
    }
    if (inference_.inferExprReturnKind(receiverExpr, params, locals) == ReturnKind::String) {
      return false;
    }
    std::string accessHelperName;
    if (!getBuiltinArrayAccessName(receiverExpr, accessHelperName) ||
        !isCanonicalKeyValueAccessMethodName(accessHelperName)) {
      return false;
    }
    auto canonicalKeyValueAccessReturnsString = [&](std::string helperName) {
      if (helperName != "at" && helperName != "at_unsafe" &&
          helperName != collection_helpers::kAtRef && helperName != collection_helpers::kAtUnsafeRef) {
        return false;
      }
      const std::string helperPath =
          metadataBackedCanonicalKeyValueHelperPath(helperName);
      auto defIt = state_.defMap.find(helperPath);
      if (defIt == state_.defMap.end() || defIt->second == nullptr) {
        return false;
      }
      BindingInfo inferredReturn;
      return inference_.inferDefinitionReturnBinding(*defIt->second, inferredReturn) &&
             normalizeBindingTypeName(inferredReturn.typeName) == "string" &&
             inferredReturn.typeTemplateArg.empty();
    };
    if (canonicalKeyValueAccessReturnsString(accessHelperName)) {
      return false;
    }
    const Expr *accessReceiver = nameResolver_.resolveBuiltinAccessReceiverExpr(receiverExpr);
    if (accessReceiver == nullptr) {
      return false;
    }
    std::string keyValueValueType;
    if (!nameResolver_.resolveKeyValueValueType(
            *accessReceiver, dispatchResolvers, keyValueValueType)) {
      if (accessReceiver->kind() == Expr::Kind::Call) {
        const std::string receiverPath = nameResolver_.resolveCalleePath(*accessReceiver);
        auto receiverDefIt = state_.defMap.find(receiverPath);
        if (receiverDefIt != state_.defMap.end() && receiverDefIt->second != nullptr) {
          BindingInfo receiverReturn;
          if (inference_.inferDefinitionReturnBinding(*receiverDefIt->second, receiverReturn)) {
            const std::string receiverReturnType =
                receiverReturn.typeTemplateArg.empty()
                    ? receiverReturn.typeName
                    : receiverReturn.typeName + "<" + receiverReturn.typeTemplateArg + ">";
            std::string keyType;
            (void)extractKeyValueCollectionTypesFromTypeText(
                receiverReturnType, keyType, keyValueValueType);
          }
        }
      }
      if (keyValueValueType.empty()) {
        return false;
      }
    }
    if (normalizeBindingTypeName(keyValueValueType) == "string") {
      return false;
    }
    return failMethodResolutionDiagnostic("argument type mismatch for /string/count parameter values: expected string");
  };
  const std::string removedKeyValueMethodPath =
      nameResolver_.keyValueNamespacedMethodCompatibilityPath(
          expr, params, locals, dispatchResolverAdapters);
  if (!removedKeyValueMethodPath.empty()) {
    return failMethodResolutionDiagnostic("unknown method: " + removedKeyValueMethodPath);
  }
  if (expr.args().empty()) {
    return failMethodResolutionDiagnostic("method call missing receiver");
  }
  usedMethodTarget = true;
  hasMethodReceiverIndex = true;
  methodReceiverIndex = 0;
  bool isBuiltinMethod = false;
  auto resolveCurrentArgsPackCountReceiver = [&](const Expr &receiverExpr,
                                                std::string &elemTypeOut) {
    elemTypeOut.clear();
    if (receiverExpr.kind() != Expr::Kind::Name) {
      return false;
    }
    auto resolveBinding = [&](const BindingInfo &binding) {
      return getArgsPackElementType(binding, elemTypeOut);
    };
    if (const BindingInfo *paramBinding = findParamBinding(params, receiverExpr.name())) {
      if (resolveBinding(*paramBinding)) {
        return true;
      }
    }
    if (auto localIt = locals.find(receiverExpr.name());
        localIt != locals.end() && resolveBinding(localIt->second)) {
      return true;
    }
    if (state_.currentValidationState.context.definitionPath.empty()) {
      return false;
    }
    if (auto paramsIt =
            state_.paramsByDef.find(state_.currentValidationState.context.definitionPath);
        paramsIt != state_.paramsByDef.end()) {
      if (const BindingInfo *binding = findParamBinding(paramsIt->second, receiverExpr.name())) {
        return resolveBinding(*binding);
      }
    }
    return false;
  };
  auto resolveIndexedArgsPackKeyValueMethod = [&]() -> bool {
    if (!(collection_helpers::isCountHelperName(normalizedMethodName) ||
          normalizedMethodName == "size" ||
          collection_helpers::isContainsHelperName(normalizedMethodName) ||
          collection_helpers::isTryAtHelperName(normalizedMethodName) ||
          collection_helpers::isAtHelperName(normalizedMethodName) ||
          collection_helpers::isAtUnsafeHelperName(normalizedMethodName) ||
          collection_helpers::isInsertHelperName(normalizedMethodName))) {
      return false;
    }
    const Expr &receiverExpr = expr.args().front();
    std::string elemType;
    bool borrowedReceiver = false;
    if (dispatchResolvers.resolveIndexedArgsPackElementType != nullptr &&
        dispatchResolvers.resolveIndexedArgsPackElementType(receiverExpr, elemType)) {
      const std::string unwrapped = unwrapReferencePointerTypeText(elemType);
      borrowedReceiver = !unwrapped.empty() &&
                         normalizeBindingTypeName(unwrapped) !=
                             normalizeBindingTypeName(elemType);
    } else if (dispatchResolvers.resolveWrappedIndexedArgsPackElementType != nullptr &&
               dispatchResolvers.resolveWrappedIndexedArgsPackElementType(receiverExpr, elemType)) {
      borrowedReceiver = false;
    } else if (dispatchResolvers.resolveDereferencedIndexedArgsPackElementType != nullptr &&
               dispatchResolvers.resolveDereferencedIndexedArgsPackElementType(receiverExpr, elemType)) {
      borrowedReceiver = false;
    } else {
      return false;
    }
    std::string keyType;
    std::string valueType;
    const std::string unwrappedElemType =
        normalizeBindingTypeName(unwrapReferencePointerTypeText(elemType));
    const std::string keyValueElemType =
        unwrappedElemType.empty() ? elemType : unwrappedElemType;
    if (!extractKeyValueCollectionTypesFromTypeText(keyValueElemType, keyType, valueType)) {
      return false;
    }
    std::string helperName = normalizedMethodName;
    if (borrowedReceiver) {
      if (helperName == "count") {
        helperName = collection_helpers::kCountRef;
      } else if (helperName == "contains") {
        helperName = collection_helpers::kContainsRef;
      } else if (helperName == "tryAt") {
        helperName = collection_helpers::kTryAtRef;
      } else if (helperName == "at") {
        helperName = collection_helpers::kAtRef;
      } else if (helperName == "at_unsafe") {
        helperName = collection_helpers::kAtUnsafeRef;
      } else if (helperName == "insert") {
        helperName = collection_helpers::kInsertRef;
      }
    }
    resolved = nameResolver_.preferredKeyValueMethodTargetForCall(
        params, locals, receiverExpr, helperName);
    std::string resolvedKeyValueHelperName;
    isBuiltinMethod =
        resolveCanonicalCompatibilityKeyValueHelperNameFromResolvedPath(
            resolved, resolvedKeyValueHelperName) &&
        (nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper(resolvedKeyValueHelperName) ||
         nameResolver_.hasImportedDefinitionPath(resolved));
    return true;
  };
  const bool hasIndexedArgsPackKeyValueMethodTarget =
      resolveIndexedArgsPackKeyValueMethod();
  if (context.hasVectorHelperCallResolution &&
      !hasIndexedArgsPackKeyValueMethodTarget) {
    resolvedMethod = false;
    return true;
  }
  const bool hasBlockArgs = expr.hasBodyArguments || !expr.bodyArguments().empty();
  auto shouldRewriteExperimentalVectorCompatibilityMethodTargetToCanonical =
      [&](std::string_view methodTarget) {
        const std::string canonicalVectorCompatibilityMethodTarget =
            canonicalVectorCompatibilityHelperPathOrFallback(expr.name());
        return isLegacyExperimentalVectorCompatibilityPath(methodTarget) &&
               (nameResolver_.hasImportedDefinitionPath(canonicalVectorCompatibilityMethodTarget) ||
                state_.defMap.count(canonicalVectorCompatibilityMethodTarget) > 0);
      };
  std::string vectorMethodTarget;
  bool resolvedCanonicalVectorCompatibilityMethod = false;
  if (hasIndexedArgsPackKeyValueMethodTarget) {
  } else if (isVectorCompatibilityMethod && expr.namespacePrefix() != "vector" &&
             !collection_helpers::isCollectionFamilyRoot(
                 expr.namespacePrefix(), collection_helpers::CollectionFamily::Vector) &&
             !isCanonicalVectorCompatibilityNamespace(expr.namespacePrefix()) &&
             nameResolver_.resolveVectorHelperMethodTarget(
                 params, locals, expr.args().front(), normalizedMethodName, vectorMethodTarget)) {
    if (normalizedMethodName == "count" || normalizedMethodName == "capacity" ||
        normalizedMethodName == "at" || normalizedMethodName == "at_unsafe") {
      std::string elemType;
      if (resolveVectorTarget(expr.args().front(), elemType)) {
        const std::string preferredVectorMethodTarget =
            nameResolver_.preferredBareVectorHelperTarget(normalizedMethodName);
        if ((shouldPreferRootVectorAliasForMethodExtraArgs() || normalizedMethodName == "at" ||
             normalizedMethodName == "at_unsafe") &&
            nameResolver_.isRootedVectorHelperPath(preferredVectorMethodTarget) &&
            (nameResolver_.hasDeclaredDefinitionPath(preferredVectorMethodTarget) ||
             nameResolver_.hasImportedDefinitionPath(preferredVectorMethodTarget))) {
          resolved = preferredVectorMethodTarget;
          isBuiltinMethod = false;
        } else {
          resolved = canonicalVectorCompatibilityHelperPathOrFallback(
              normalizedMethodName);
          isBuiltinMethod = normalizedMethodName == "count" ||
                            normalizedMethodName == "capacity";
          resolvedCanonicalVectorCompatibilityMethod = true;
        }
      }
    }
    if (!isBuiltinMethod && !resolvedCanonicalVectorCompatibilityMethod) {
      if (!nameResolver_.hasImportedDefinitionPath(vectorMethodTarget) &&
          state_.defMap.count(vectorMethodTarget) == 0 &&
          shouldRewriteExperimentalVectorCompatibilityMethodTargetToCanonical(vectorMethodTarget)) {
        vectorMethodTarget = canonicalVectorCompatibilityHelperPathOrFallback(expr.name());
      }
      if (nameResolver_.hasImportedDefinitionPath(vectorMethodTarget) ||
          nameResolver_.hasDefinitionFamilyPath(vectorMethodTarget)) {
        resolved = vectorMethodTarget;
        isBuiltinMethod = false;
      } else if (!nameResolver_.resolveMethodTarget(params,
                                                    locals,
                                                    expr.namespacePrefix(),
                                                    expr.args().front(),
                                                    expr.name(),
                                                    resolved,
                                                    isBuiltinMethod)) {
        if (hasBlockArgs && nameResolver_.resolvePointerLikeMethodTarget(
                                params, locals, expr.args().front(), expr.name(), resolved)) {
          isBuiltinMethod = false;
        } else {
          return false;
        }
      }
    }
  } else if (!nameResolver_.resolveMethodTarget(params,
                                                locals,
                                                expr.namespacePrefix(),
                                                expr.args().front(),
                                                expr.name(),
                                                resolved,
                                                isBuiltinMethod)) {
    std::string collectionMethodTarget;
    const bool resolvedVisibleCollectionMethod =
        (collection_helpers::isGetHelperName(expr.name()) ||
         collection_helpers::isRefHelperName(expr.name()) ||
         collection_helpers::isToAosHelperName(expr.name())) &&
        nameResolver_.resolveVectorHelperMethodTarget(
            params, locals, expr.args().front(), expr.name(), collectionMethodTarget) &&
        nameResolver_.hasImportedDefinitionPath(collectionMethodTarget);
    bool promotedCapacityToBuiltinValidation = false;
    if (resolvedVisibleCollectionMethod) {
      resolved = collectionMethodTarget;
      isBuiltinMethod = false;
    } else if (nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "capacity") &&
               isStdNamespacedVectorCompatibilityHelperPath(nameResolver_.resolveCalleePath(expr),
                                                            "capacity")) {
      context.promoteCapacityToBuiltinValidation(
          expr.args().front(), resolved, isBuiltinMethod, true);
      promotedCapacityToBuiltinValidation = isBuiltinMethod;
    }
    auto bindingTypeText = [](const BindingInfo &binding) {
      if (binding.typeTemplateArg.empty()) {
        return binding.typeName;
      }
      return binding.typeName + "<" + binding.typeTemplateArg + ">";
    };
    auto inferPointerLikeTargetTypeText = [&](const Expr &receiverExpr) -> std::string {
      if (receiverExpr.kind() == Expr::Kind::Name) {
        if (const BindingInfo *binding = findParamBinding(params, receiverExpr.name())) {
          if ((binding->typeName == "Pointer" ||
               binding->typeName == "Reference") &&
              !binding->typeTemplateArg.empty()) {
            return binding->typeTemplateArg;
          }
        }
        auto localIt = locals.find(receiverExpr.name());
        if (localIt != locals.end() &&
            (localIt->second.typeName == "Pointer" ||
             localIt->second.typeName == "Reference") &&
            !localIt->second.typeTemplateArg.empty()) {
          return localIt->second.typeTemplateArg;
        }
        return "";
      }

      if (receiverExpr.kind() != Expr::Kind::Call) {
        return "";
      }

      std::string builtinName;
      if (getBuiltinPointerName(receiverExpr, builtinName) && builtinName == "location" &&
          receiverExpr.args().size() == 1) {
        const Expr &target = receiverExpr.args().front();
        if (target.kind() == Expr::Kind::Name) {
          if (const BindingInfo *binding = findParamBinding(params, target.name())) {
            return bindingTypeText(*binding);
          }
          auto localIt = locals.find(target.name());
          if (localIt != locals.end()) {
            return bindingTypeText(localIt->second);
          }
        }
        const ReturnKind targetKind = inference_.inferExprReturnKind(target, params, locals);
        return typeNameForReturnKind(targetKind);
      }

      const std::string receiverPath = nameResolver_.resolveCalleePath(receiverExpr);
      auto defIt = state_.defMap.find(receiverPath);
      if (defIt == state_.defMap.end() || defIt->second == nullptr) {
        return "";
      }
      for (const auto &transform : defIt->second->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        std::string base;
        std::string arg;
        if (!splitTemplateTypeName(transform.templateArgs.front(), base, arg)) {
          continue;
        }
        base = normalizeBindingTypeName(base);
        if ((base == "Pointer" || base == "Reference") && !arg.empty()) {
          return arg;
        }
      }
      return "";
    };
    auto resolveNamespacedVectorBodyArgumentTarget = [&]() -> bool {
      if (!hasBlockArgs) {
        return false;
      }
      std::string namespacedCollection;
      std::string namespacedHelper;
      if (!getNamespacedCollectionHelperName(
              expr, namespacedCollection, namespacedHelper) ||
          namespacedCollection != "vector" ||
          (namespacedHelper != "count" && namespacedHelper != "capacity")) {
        return false;
      }
      const std::string targetTypeText = inferPointerLikeTargetTypeText(expr.args().front());
      if (targetTypeText.empty()) {
        return false;
      }
      resolved = "/" + normalizeBindingTypeName(targetTypeText) + "/" +
                 namespacedHelper;
      isBuiltinMethod = false;
      return true;
    };
    auto resolveInferredKeyValueMethodFallback = [&]() -> bool {
      const std::string helperName = expr.name();
      const bool requestsExplicitVectorHelperNamespace =
          expr.namespacePrefix() == "vector" ||
          collection_helpers::isCollectionFamilyRoot(
              expr.namespacePrefix(), collection_helpers::CollectionFamily::Vector) ||
          isCanonicalVectorCompatibilityNamespace(expr.namespacePrefix()) ||
          nameResolver_.isRootedVectorHelperPath(helperName) ||
          isCanonicalVectorCompatibilityPath(helperName);
      if (requestsExplicitVectorHelperNamespace) {
        return false;
      }
      if (!(collection_helpers::isCountHelperName(helperName) || helperName == "size" ||
            collection_helpers::isContainsHelperName(helperName) ||
            collection_helpers::isTryAtHelperName(helperName) ||
            collection_helpers::isAtHelperName(helperName) ||
            collection_helpers::isAtUnsafeHelperName(helperName) ||
            collection_helpers::isInsertHelperName(helperName)) ||
          !resolveKeyValueTarget(expr.args().front())) {
        return false;
      }
      resolved = nameResolver_.preferredKeyValueMethodTargetForCall(
          params, locals, expr.args().front(), helperName);
      std::string canonicalKeyValueHelperName;
      if (resolveCanonicalCompatibilityKeyValueHelperNameFromResolvedPath(
              resolved, canonicalKeyValueHelperName) &&
          (nameResolver_.shouldBuiltinValidateCurrentMapWrapperHelper(
               canonicalKeyValueHelperName) ||
           nameResolver_.hasImportedDefinitionPath(resolved))) {
        isBuiltinMethod = true;
      } else {
        isBuiltinMethod = state_.defMap.count(resolved) == 0 &&
                          !nameResolver_.hasImportedDefinitionPath(resolved);
      }
      return true;
    };
    if (resolvedVisibleCollectionMethod) {
    } else if (promotedCapacityToBuiltinValidation) {
    } else if (resolveInferredKeyValueMethodFallback()) {
    } else if (resolveNamespacedVectorBodyArgumentTarget()) {
    } else if (hasBlockArgs && nameResolver_.resolvePointerLikeMethodTarget(
                                   params, locals, expr.args().front(), expr.name(), resolved)) {
      isBuiltinMethod = false;
    } else {
      return false;
    }
  } else if (rejectBuiltinStringCountShadowOnKeyValueAccessReceiver(resolved)) {
    return failMethodResolutionDiagnostic(diagnostics_.error());
  } else if (hasBlockArgs) {
    std::string namespacedCollection;
    std::string namespacedHelper;
    if (getNamespacedCollectionHelperName(
            expr, namespacedCollection, namespacedHelper) &&
        namespacedCollection == "vector" &&
        (namespacedHelper == "count" || namespacedHelper == "capacity")) {
      std::string targetTypeText;
      if (expr.args().front().kind() == Expr::Kind::Name) {
        if (const BindingInfo *binding = findParamBinding(params, expr.args().front().name())) {
          if ((binding->typeName == "Pointer" ||
               binding->typeName == "Reference") &&
              !binding->typeTemplateArg.empty()) {
            targetTypeText = binding->typeTemplateArg;
          }
        }
        auto localIt = locals.find(expr.args().front().name());
        if (targetTypeText.empty() && localIt != locals.end() &&
            (localIt->second.typeName == "Pointer" ||
             localIt->second.typeName == "Reference") &&
            !localIt->second.typeTemplateArg.empty()) {
          targetTypeText = localIt->second.typeTemplateArg;
        }
      } else if (expr.args().front().kind() == Expr::Kind::Call) {
        const Expr &receiverExpr = expr.args().front();
        std::string builtinName;
        if (getBuiltinPointerName(receiverExpr, builtinName) && builtinName == "location" &&
            receiverExpr.args().size() == 1) {
          const Expr &target = receiverExpr.args().front();
          if (target.kind() == Expr::Kind::Name) {
            if (const BindingInfo *binding = findParamBinding(params, target.name())) {
              targetTypeText = binding->typeTemplateArg.empty()
                                   ? binding->typeName
                                   : binding->typeName + "<" +
                                         binding->typeTemplateArg + ">";
            }
            auto localIt = locals.find(target.name());
            if (targetTypeText.empty() && localIt != locals.end()) {
              targetTypeText = localIt->second.typeTemplateArg.empty()
                                   ? localIt->second.typeName
                                   : localIt->second.typeName + "<" +
                                         localIt->second.typeTemplateArg + ">";
            }
          }
          if (targetTypeText.empty()) {
            const ReturnKind targetKind = inference_.inferExprReturnKind(target, params, locals);
            targetTypeText = typeNameForReturnKind(targetKind);
          }
        } else {
          const std::string receiverPath = nameResolver_.resolveCalleePath(receiverExpr);
          auto defIt = state_.defMap.find(receiverPath);
          if (defIt != state_.defMap.end() && defIt->second != nullptr) {
            for (const auto &transform : defIt->second->transforms) {
              if (transform.name != "return" ||
                  transform.templateArgs.size() != 1) {
                continue;
              }
              std::string base;
              std::string arg;
              if (!splitTemplateTypeName(
                      transform.templateArgs.front(), base, arg)) {
                continue;
              }
              base = normalizeBindingTypeName(base);
              if ((base == "Pointer" || base == "Reference") && !arg.empty()) {
                targetTypeText = arg;
                break;
              }
            }
          }
        }
      }
      if (!targetTypeText.empty()) {
        resolved = "/" + normalizeBindingTypeName(targetTypeText) + "/" +
                   namespacedHelper;
        isBuiltinMethod = false;
      }
    } else {
      const std::string pointerLikeType =
          nameResolver_.inferPointerLikeCallReturnType(expr.args().front(), params, locals);
      if (!pointerLikeType.empty()) {
        resolved =
            "/" + pointerLikeType + "/" + nameResolver_.normalizeCollectionMethodName(expr.name());
        isBuiltinMethod = false;
      }
    }
  }
  if (!isBuiltinMethod && isVectorCompatibilityMethod && !resolved.empty() &&
      shouldRewriteExperimentalVectorCompatibilityMethodTargetToCanonical(resolved)) {
    resolved = canonicalVectorCompatibilityHelperPathOrFallback(expr.name());
  }
  // A rooted alias definition (e.g. /vector/count) shadows the implicit
  // builtin fallback for the explicit canonical-path spelling
  // (/std/collections/vector/count) - once the user has their own
  // count/capacity override anywhere, an explicit namespaced call with no
  // matching definition at that literal path must be rejected rather than
  // silently treated as the builtin, per "...rejects rooted helper
  // fallback".
  auto explicitCanonicalPathHasRootedAliasRival = [&](const std::string &helperName) {
    // Only the plain, no-extra-argument call shape (values.<canonical
    // path>()) is covered here - extra positional/block arguments go
    // through their own dedicated arity/body-argument handling elsewhere
    // and must not be reinterpreted by this same-path-rival check.
    if (expr.name() != resolved || expr.args().size() != 1 || expr.hasBodyArguments ||
        !expr.bodyArguments().empty()) {
      return false;
    }
    const std::string rootedAliasPath = nameResolver_.rootedVectorHelperPath(helperName);
    return nameResolver_.hasDeclaredDefinitionPath(rootedAliasPath) ||
           nameResolver_.hasImportedDefinitionPath(rootedAliasPath);
  };
  if (isStdNamespacedVectorCompatibilityHelperPath(resolved, "capacity")) {
    isBuiltinMethod = !explicitCanonicalPathHasRootedAliasRival("capacity");
  } else if (isStdNamespacedVectorCompatibilityHelperPath(resolved, "count") &&
             !expr.args().empty()) {
    std::string elemType;
    if (resolveCurrentArgsPackCountReceiver(expr.args().front(), elemType)) {
      resolved = collection_helpers::kRootedArrayCount;
      isBuiltinMethod = true;
    } else if (resolveVectorTarget(expr.args().front(), elemType)) {
      isBuiltinMethod = !explicitCanonicalPathHasRootedAliasRival("count");
    }
  }
  bool keepBuiltinIndexedArgsPackKeyValueMethod = false;
  keepBuiltinIndexedArgsPackKeyValueMethod = resolveKeyValueTarget(expr.args().front());
  if (expr.args().front().kind() == Expr::Kind::Call) {
    std::string accessName;
    if (getBuiltinArrayAccessName(expr.args().front(), accessName) &&
        expr.args().front().args().size() == 2) {
      if (const Expr *accessReceiver =
              nameResolver_.resolveBuiltinAccessReceiverExpr(expr.args().front())) {
        std::string elemType;
        std::string keyType;
        std::string valueType;
        keepBuiltinIndexedArgsPackKeyValueMethod =
            keepBuiltinIndexedArgsPackKeyValueMethod ||
            (resolveArgsPackElementTypeForExpr(*accessReceiver, params, locals, elemType) &&
             extractKeyValueCollectionTypesFromTypeText(elemType, keyType, valueType));
      }
    }
  }
  auto hasVisibleStdlibKeyValueMethodDefinition = [&](const std::string &path) {
    return nameResolver_.hasImportedDefinitionPath(path) ||
           nameResolver_.hasDeclaredDefinitionPath(path);
  };
  auto isMissingStdlibKeyValueMethodDefinition = [&](const std::string &path) {
    std::string helperName;
    return resolveCanonicalCompatibilityKeyValueHelperNameFromResolvedPath(
               path, helperName) &&
           !hasVisibleStdlibKeyValueMethodDefinition(path);
  };
  if (isMissingStdlibKeyValueMethodDefinition(resolved) &&
      !keepBuiltinIndexedArgsPackKeyValueMethod) {
    isBuiltinMethod = false;
  }
  if (expr.isMethodCall && expr.namespacePrefix().empty() && !expr.args().empty() &&
      (expr.name() == "at" || expr.name() == "at_unsafe")) {
    std::string elemType;
    if (resolveVectorTarget(expr.args().front(), elemType)) {
      const std::string methodPath = nameResolver_.preferredBareVectorHelperTarget(expr.name());
      if (!nameResolver_.hasDeclaredDefinitionPath(methodPath) &&
          !nameResolver_.hasImportedDefinitionPath(methodPath)) {
        return failMethodResolutionDiagnostic("unknown method: " + methodPath);
      }
    }
  }
  auto isStdlibFileWriteFacadeResolvedPath = [&](const std::string &path) {
    return path == "/File/write" || path == "/File/write_line" ||
           path == "/std/file/File/write" || path == "/std/file/File/write_line";
  };
  if (!isBuiltinMethod && isStdlibFileWriteFacadeResolvedPath(resolved) &&
      expr.args().size() > 10 && (expr.name() == "write" || expr.name() == "write_line") &&
      !nameResolver_.hasDeclaredDefinitionPath(resolved)) {
    resolved = "/file/" + expr.name();
    isBuiltinMethod = true;
  }
  if (!isBuiltinMethod &&
      (resolved.rfind("/std/file/File/", 0) == 0 || resolved.rfind("/File/", 0) == 0) &&
      !nameResolver_.hasDeclaredDefinitionPath(resolved) &&
      !nameResolver_.hasImportedDefinitionPath(resolved)) {
    const std::string_view helperName = fileMethodLeaf(resolved);
    if (isFileBuiltinMethodLeaf(helperName)) {
      resolved = "/file/" + std::string(normalizeFileMethodLeaf(helperName));
      isBuiltinMethod = true;
    }
  }
  if (!isBuiltinMethod && state_.defMap.find(resolved) == state_.defMap.end() &&
      nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "capacity")) {
    context.promoteCapacityToBuiltinValidation(
        expr.args().front(), resolved, isBuiltinMethod, true);
  }
  if (!isBuiltinMethod && isStdNamespacedVectorCompatibilityHelperPath(resolved, "count") &&
      expr.args().size() != 1) {
    if (hasNamedArguments(expr.argNames())) {
      return failMethodResolutionDiagnostic(
          "named arguments not supported for builtin calls");
    }
    return failMethodResolutionDiagnostic(
        "argument count mismatch for builtin count");
  }
  if (!isBuiltinMethod && isStdNamespacedVectorCompatibilityHelperPath(resolved, "capacity") &&
      expr.args().size() != 1) {
    if (hasNamedArguments(expr.argNames())) {
      return failMethodResolutionDiagnostic(
          "named arguments not supported for builtin calls");
    }
    return failMethodResolutionDiagnostic(
        "argument count mismatch for builtin capacity");
  }
  if (!isBuiltinMethod && state_.defMap.find(resolved) == state_.defMap.end()) {
    const std::string canonicalSoaGetPath =
        canonicalizeLegacySoaGetHelperPath(resolved);
    if (isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, "get") ||
        isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, collection_helpers::kGetRef)) {
      isBuiltinMethod = true;
    }
    std::string canonicalSoaMutatorPath = resolved;
    if (const size_t specializationSuffix = canonicalSoaMutatorPath.find("__");
        specializationSuffix != std::string::npos) {
      canonicalSoaMutatorPath.erase(specializationSuffix);
    }
    if (isLegacyOrCanonicalSoaHelperPath(canonicalSoaMutatorPath, "push") ||
        isLegacyOrCanonicalSoaHelperPath(canonicalSoaMutatorPath, "reserve")) {
      isBuiltinMethod = true;
    }
  }
  if (!isBuiltinMethod && state_.defMap.find(resolved) == state_.defMap.end() &&
      !nameResolver_.hasImportedDefinitionPath(resolved) && !hasBlockArgs) {
    if (const std::string diagnostic = context.unavailableMethodDiagnostic(resolved);
        !diagnostic.empty()) {
      return failMethodResolutionDiagnostic(diagnostic);
    } else {
      return failMethodResolutionDiagnostic("unknown method: " + resolved);
    }
  }
  resolvedMethod = isBuiltinMethod;
  return true;
}

} // namespace primec::semantics
