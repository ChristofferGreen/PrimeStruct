#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {
namespace {

bool isValueSurfaceAccessHelperName(const std::string &helperName) {
  return helperName == "at" || helperName == "at_unsafe";
}

bool isSoaAccessHelperName(const std::string &helperName) {
  return collection_helpers::isGetHelperName(helperName) ||
         collection_helpers::isRefHelperName(helperName);
}

bool isSoaReceiverStructPath(const std::string &structPath) {
  return collection_helpers::isCollectionFamilyRoot(structPath, collection_helpers::CollectionFamily::Soa) ||
         structPath == collection_helpers::kCanonicalSoa ||
         structPath.rfind(collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) == 0;
}

std::string canonicalKeyValueHelperNamespaceLocal() {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return "";
  }
  std::string namespacePath(metadata->canonicalPath);
  if (!namespacePath.empty() && namespacePath.front() == '/') {
    namespacePath.erase(namespacePath.begin());
  }
  return namespacePath;
}

bool resolveKeyValueHelperNameFromBareOrCanonicalSpelling(std::string path,
                                                          std::string &helperNameOut) {
  helperNameOut.clear();
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr || path.empty()) {
    return false;
  }
  if (path.find('/') != std::string::npos) {
    if (path.front() != '/') {
      path.insert(path.begin(), '/');
    }
    const std::string canonicalPrefix =
        std::string(metadata->canonicalPath) + "/";
    if (path.rfind(canonicalPrefix, 0) != 0) {
      return false;
    }
  }
  const std::string_view memberName =
      resolveStdlibSurfaceMemberName(*metadata, path);
  if (memberName.empty()) {
    return false;
  }
  helperNameOut.assign(memberName);
  return true;
}

std::string canonicalStdlibKeyValueAccessPathForHelper(
    const std::string &helperName) {
  if (collection_helpers::isAtHelperName(helperName) ||
      collection_helpers::isAtUnsafeHelperName(helperName)) {
    return canonicalKeyValueHelperPathLocal(helperName);
  }
  return "";
}

bool isCanonicalKeyValueContainsResolvedPath(const std::string &path) {
  std::string helperName;
  return resolveKeyValueHelperNameFromBareOrCanonicalSpelling(path, helperName) &&
         (collection_helpers::isContainsHelperName(helperName));
}

bool isCanonicalKeyValueAccessResolvedPath(const std::string &path) {
  std::string helperName;
  return resolveKeyValueHelperNameFromBareOrCanonicalSpelling(path, helperName) &&
         isCanonicalKeyValueAccessHelperName(helperName);
}

std::string canonicalStdlibKeyValueContainsPathForResolvedMethod(
    const std::string &methodResolved) {
  std::string helperName;
  if (resolveKeyValueHelperNameFromBareOrCanonicalSpelling(methodResolved, helperName) &&
      (collection_helpers::isContainsHelperName(helperName))) {
    return canonicalKeyValueHelperPathLocal(helperName);
  }
  return canonicalKeyValueHelperPathLocal("contains");
}

} // namespace

bool TypeCheckerExprs::resolveExprCollectionAccessTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const ExprCollectionAccessDispatchContext &context,
    bool &handledOut,
    std::string &resolved,
    bool &resolvedMethod,
    bool &usedMethodTarget,
    bool &hasMethodReceiverIndex,
    size_t &methodReceiverIndex) {
  handledOut = false;

  auto failCollectionAccessTargetDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  auto explicitCallPath = [](const Expr &candidate) -> std::string {
    if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
        candidate.name().empty()) {
      return {};
    }
    if (candidate.name().front() == '/') {
      return candidate.name();
    }
    std::string prefix = candidate.namespacePrefix();
    if (!prefix.empty() && prefix.front() != '/') {
      prefix.insert(prefix.begin(), '/');
    }
    if (prefix.empty()) {
      return "/" + candidate.name();
    }
    return prefix + "/" + candidate.name();
  };
  auto isLocalRootKeyValueAliasReceiverCall = [&](const Expr &candidate) {
    if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall) {
      return false;
    }
    const std::string resolvedCandidate = nameResolver_.resolveCalleePath(candidate);
    if (collection_helpers::isCollectionFamilyRoot(resolvedCandidate, collection_helpers::CollectionFamily::Map) ||
        resolvedCandidate.rfind(collection_helpers::kRootedMapSpecialized, 0) == 0) {
      return true;
    }
    const std::string explicitCandidate = explicitCallPath(candidate);
    return collection_helpers::isCollectionFamilyRoot(explicitCandidate, collection_helpers::CollectionFamily::Map) ||
           explicitCandidate.rfind(collection_helpers::kRootedMapSpecialized, 0) == 0;
  };

  std::string accessHelperName;
  auto getCanonicalKeyValueAccessHelperNameForDispatch =
      [&](const Expr &candidate, std::string &helperNameOut) -> bool {
        helperNameOut.clear();
        if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
            candidate.args().size() != 2 || candidate.name().empty()) {
          return false;
        }
        if (getBuiltinArrayAccessName(candidate, helperNameOut)) {
          return true;
        }
        const std::string resolvedPath = nameResolver_.resolveCalleePath(candidate);
        std::string resolvedKeyValueHelperName;
        if (resolveKeyValueHelperNameFromBareOrCanonicalSpelling(resolvedPath,
                                                                 resolvedKeyValueHelperName) &&
            (resolvedKeyValueHelperName == collection_helpers::kAtRef ||
             resolvedKeyValueHelperName == collection_helpers::kAtUnsafeRef)) {
          helperNameOut = resolvedKeyValueHelperName;
          return true;
        }
        std::string normalizedName = candidate.name();
        if (!normalizedName.empty() && normalizedName.front() == '/') {
          normalizedName.erase(normalizedName.begin());
        }
        if (resolveKeyValueHelperNameFromBareOrCanonicalSpelling(normalizedName,
                                                                 resolvedKeyValueHelperName) &&
            isCanonicalKeyValueAccessHelperName(resolvedKeyValueHelperName)) {
          helperNameOut = resolvedKeyValueHelperName;
          return true;
        }
        std::string namespacePrefix = candidate.namespacePrefix();
        if (!namespacePrefix.empty() && namespacePrefix.front() == '/') {
          namespacePrefix.erase(namespacePrefix.begin());
        }
        if (!namespacePrefix.empty()) {
          if (namespacePrefix == canonicalKeyValueHelperNamespaceLocal() &&
              isCanonicalKeyValueAccessHelperName(candidate.name())) {
            helperNameOut = candidate.name();
            return true;
          }
          return false;
        }
        if (candidate.name().find('/') == std::string::npos &&
            isCanonicalKeyValueAccessHelperName(candidate.name())) {
          helperNameOut = candidate.name();
          return true;
        }
        return false;
      };
  const bool hasBuiltinAccessSpelling =
      !expr.isMethodCall &&
      getCanonicalKeyValueAccessHelperNameForDispatch(expr, accessHelperName);
  // A call that already names a concrete specialization (the stdlib's own
  // `vectorAt__t...` calls) must not be canonicalized onto the `at` family:
  // the family fallback would pick an unrelated specialization.
  if (hasBuiltinAccessSpelling && !expr.isMethodCall &&
      expr.name().find("__t") != std::string::npos &&
      state_.defMap.find(expr.name()) != state_.defMap.end()) {
    return true;
  }
  const bool isStdNamespacedVectorAccessCall =
      hasBuiltinAccessSpelling && !expr.isMethodCall &&
      isValueSurfaceAccessHelperName(accessHelperName) &&
      isStdNamespacedVectorCompatibilityHelperPath(nameResolver_.resolveCalleePath(expr),
                                                   accessHelperName);
  const bool isBuiltinAccessName =
      hasBuiltinAccessSpelling &&
      !isStdNamespacedVectorAccessCall;
  const bool isNamespacedVectorAccessCall =
      !isStdNamespacedVectorAccessCall && isBuiltinAccessName &&
      context.isNamespacedVectorHelperCall &&
      isValueSurfaceAccessHelperName(context.namespacedHelper) &&
      state_.defMap.find(resolved) == state_.defMap.end();
  const bool isNamespacedKeyValueAccessCall =
      isBuiltinAccessName && context.isNamespacedMapHelperCall &&
      isCanonicalKeyValueAccessHelperName(context.namespacedHelper) &&
      state_.defMap.find(resolved) == state_.defMap.end();
  auto isCollectionAccessReceiverExpr = [&](const Expr &candidate) -> bool {
    std::string elemType;
    return context.resolveVectorTarget(candidate, elemType) ||
           context.resolveArrayTarget(candidate, elemType) ||
           context.resolveStringTarget(candidate) ||
           context.resolveMapTarget(candidate);
  };
  const bool hasBareCollectionAccessReceiver = isBuiltinAccessName && !expr.args().empty() &&
                                               isCollectionAccessReceiverExpr(expr.args().front());
  const std::string explicitRemovedMethodPath =
      nameResolver_.explicitRemovedCollectionMethodPath(expr.name(), expr.namespacePrefix());
  const bool preservesExplicitRemovedArrayAccessMethod =
      collection_helpers::isRootedArrayPath(explicitRemovedMethodPath) &&
      nameResolver_.hasDefinitionPath(explicitRemovedMethodPath);
  auto resolveDirectSoaReceiver = [&](const Expr &target, std::string &elemTypeOut) -> bool {
    return nameResolver_.resolveDirectSoaVectorOrExperimentalBorrowedReceiver(
        target, params, locals, context.resolveSoaVectorTarget, elemTypeOut);
  };
  std::string explicitCanonicalKeyValueAccessHelperName;
  const bool explicitCanonicalKeyValueAccessCall =
      resolveKeyValueHelperNameFromBareOrCanonicalSpelling(
          explicitCallPath(expr), explicitCanonicalKeyValueAccessHelperName) &&
      isCanonicalKeyValueAccessHelperName(explicitCanonicalKeyValueAccessHelperName);

  if ((hasBuiltinAccessSpelling ||
       isCanonicalKeyValueAccessHelperName(explicitCanonicalKeyValueAccessHelperName)) &&
      !expr.isMethodCall && explicitCanonicalKeyValueAccessCall && expr.args().size() == 2 &&
      isCanonicalKeyValueAccessHelperName(hasBuiltinAccessSpelling
                                              ? accessHelperName
                                              : explicitCanonicalKeyValueAccessHelperName)) {
    const std::string helperPath = canonicalStdlibKeyValueAccessPathForHelper(
        hasBuiltinAccessSpelling ? accessHelperName
                                 : explicitCanonicalKeyValueAccessHelperName);
    auto helperIt = state_.defMap.find(helperPath);
    if ((helperIt != state_.defMap.end() && helperIt->second != nullptr) ||
        nameResolver_.hasDefinitionFamilyPath(helperPath) ||
        nameResolver_.hasDeclaredDefinitionPath(helperPath) ||
        nameResolver_.hasImportedDefinitionPath(helperPath)) {
      return true;
    }
    handledOut = true;
    usedMethodTarget = true;
    hasMethodReceiverIndex = true;
    methodReceiverIndex = 0;
    resolved = helperPath;
    resolvedMethod = helperIt == state_.defMap.end() || helperIt->second == nullptr;
    return true;
  }

  if (isBuiltinAccessName &&
      !(isStdNamespacedVectorAccessCall && hasNamedArguments(expr.argNames())) &&
      (state_.defMap.find(resolved) == state_.defMap.end() || hasBareCollectionAccessReceiver ||
       isNamespacedVectorAccessCall || isNamespacedKeyValueAccessCall)) {
    handledOut = true;
    const bool hasNamedArgs = hasNamedArguments(expr.argNames());
    const bool usesBuiltinVectorSurfaceMethodSemantics =
        accessHelperName == "count" || accessHelperName == "capacity" ||
        accessHelperName == "at" || accessHelperName == "at_unsafe";
    auto hasVisiblePreferredVectorAccessHelper = [&]() {
      if (!isValueSurfaceAccessHelperName(accessHelperName)) {
        return false;
      }
      const std::string preferredVectorAccessTarget =
          nameResolver_.preferredBareVectorHelperTarget(accessHelperName);
      return nameResolver_.isRootedVectorHelperPath(preferredVectorAccessTarget) &&
             (nameResolver_.hasDeclaredDefinitionPath(preferredVectorAccessTarget) ||
              nameResolver_.hasImportedDefinitionPath(preferredVectorAccessTarget));
    };
    auto canonicalVectorAccessHelperTarget = [&]() {
      return canonicalVectorCompatibilityHelperPathOrFallback(
          accessHelperName);
    };
    auto canonicalKeyValueAccessHelperTarget = [&]() {
      return canonicalStdlibKeyValueAccessPathForHelper(accessHelperName);
    };
    auto hasVisibleCanonicalVectorAccessHelper = [&]() {
      const std::string canonicalTarget = canonicalVectorAccessHelperTarget();
      const bool isStdlibVectorAccessWrapperDefinition =
          state_.currentValidationState.context.definitionPath.rfind("/std/collections/", 0) == 0 ||
          state_.currentValidationState.context.definitionPath.rfind("/std/image/", 0) == 0 ||
          state_.currentValidationState.context.definitionPath.rfind("/std/ui/", 0) == 0;
      return nameResolver_.hasDeclaredDefinitionPath(canonicalTarget) ||
             nameResolver_.hasImportedDefinitionPath(canonicalTarget) ||
             isStdlibVectorAccessWrapperDefinition;
    };
    const bool probePositionalReorderedReceiver =
        !hasNamedArgs && expr.args().size() > 1 &&
        (expr.args().front().kind() == Expr::Kind::Literal ||
         expr.args().front().kind() == Expr::Kind::BoolLiteral ||
         expr.args().front().kind() == Expr::Kind::FloatLiteral ||
         expr.args().front().kind() == Expr::Kind::StringLiteral ||
         (expr.args().front().kind() == Expr::Kind::Name &&
          !isCollectionAccessReceiverExpr(expr.args().front())));
    const bool hasAlternativeCollectionReceiver =
        probePositionalReorderedReceiver &&
        std::any_of(expr.args().begin() + 1, expr.args().end(), [&](const Expr &candidate) {
          std::string elemType;
          return context.resolveVectorTarget(candidate, elemType) ||
                 context.resolveArrayTarget(candidate, elemType) ||
                 context.resolveStringTarget(candidate) ||
                 context.resolveMapTarget(candidate);
        });
    bool failedReceiverProbe = false;
    auto tryResolveReceiverIndex = [&](size_t receiverIndex, bool skipResolvedResult) -> bool {
      if (receiverIndex >= expr.args().size()) {
        return false;
      }
      const Expr &receiverCandidate = expr.args()[receiverIndex];
      std::string elemType;
      if (!(context.resolveVectorTarget(receiverCandidate, elemType) ||
            context.resolveArrayTarget(receiverCandidate, elemType) ||
            context.resolveStringTarget(receiverCandidate) ||
            context.resolveMapTarget(receiverCandidate))) {
        return false;
      }
      usedMethodTarget = true;
      bool isBuiltinMethod = false;
      std::string methodResolved;
      bool resolvedVectorAccessMethod = false;
      bool resolvedCanonicalKeyValueAccessMethod = false;
      std::string ignoredVectorElemType;
      const bool receiverSupportsBuiltinVectorSurfaceSemantics =
          usesBuiltinVectorSurfaceMethodSemantics &&
          (context.resolveVectorTarget(receiverCandidate, ignoredVectorElemType) ||
           context.resolveSoaVectorTarget(receiverCandidate, ignoredVectorElemType));
      const bool receiverIsBuiltinVectorAccessTarget =
          isValueSurfaceAccessHelperName(accessHelperName) &&
          context.resolveVectorTarget(receiverCandidate, ignoredVectorElemType);
      const bool receiverHasVisibleCanonicalVectorAccessHelper =
          receiverIsBuiltinVectorAccessTarget &&
          hasVisibleCanonicalVectorAccessHelper();
      if (receiverIsBuiltinVectorAccessTarget) {
        methodResolved = canonicalVectorAccessHelperTarget();
        if (receiverHasVisibleCanonicalVectorAccessHelper) {
          resolvedVectorAccessMethod = true;
        } else if (!hasVisiblePreferredVectorAccessHelper()) {
          (void)failCollectionAccessTargetDiagnostic(
              "unknown call target: " + methodResolved);
          failedReceiverProbe = true;
          return true;
        }
      }
      if (explicitCanonicalKeyValueAccessCall &&
          isCanonicalKeyValueAccessHelperName(accessHelperName) &&
          context.resolveMapTarget(receiverCandidate)) {
        methodResolved = canonicalKeyValueAccessHelperTarget();
        isBuiltinMethod = true;
        resolvedCanonicalKeyValueAccessMethod = true;
        if (!nameResolver_.hasDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          (void)failCollectionAccessTargetDiagnostic(
              "unknown call target: " + methodResolved);
          failedReceiverProbe = true;
          return true;
        }
      }
      if (!preservesExplicitRemovedArrayAccessMethod &&
          isValueSurfaceAccessHelperName(accessHelperName) &&
          (!receiverIsBuiltinVectorAccessTarget ||
           !receiverHasVisibleCanonicalVectorAccessHelper) &&
          (!receiverSupportsBuiltinVectorSurfaceSemantics ||
           hasVisiblePreferredVectorAccessHelper() ||
           (receiverIsBuiltinVectorAccessTarget &&
            !receiverHasVisibleCanonicalVectorAccessHelper)) &&
          nameResolver_.resolveVectorHelperMethodTarget(
              params, locals, receiverCandidate, accessHelperName, methodResolved)) {
        if (isLegacyExperimentalVectorCompatibilityPath(methodResolved) &&
            !nameResolver_.hasDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          const std::string canonicalVectorMethodTarget =
              canonicalVectorAccessHelperTarget();
          if (nameResolver_.hasDefinitionFamilyPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasDefinitionPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasDeclaredDefinitionPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasImportedDefinitionPath(canonicalVectorMethodTarget)) {
            methodResolved = canonicalVectorMethodTarget;
          }
        }
        methodResolved = nameResolver_.preferVectorStdlibHelperPath(methodResolved);
        if (nameResolver_.hasDefinitionPath(methodResolved) ||
            nameResolver_.hasDeclaredDefinitionPath(methodResolved) ||
            nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          isBuiltinMethod = false;
          resolvedVectorAccessMethod = true;
        }
      }
      if (!resolvedVectorAccessMethod && !resolvedCanonicalKeyValueAccessMethod &&
          !nameResolver_.resolveMethodTarget(params,
                                             locals,
                                             expr.namespacePrefix(),
                                             receiverCandidate,
                                             accessHelperName,
                                             methodResolved,
                                             isBuiltinMethod)) {
        (void)validateExpr(params, locals, receiverCandidate);
        failedReceiverProbe = true;
        return true;
      }
      if (!isBuiltinMethod && isLegacyExperimentalVectorCompatibilityTypePath(methodResolved) &&
          !nameResolver_.hasDefinitionPath(methodResolved) &&
          !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
          !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
        const std::string canonicalVectorMethodTarget =
            canonicalVectorAccessHelperTarget();
        if (nameResolver_.hasDefinitionFamilyPath(canonicalVectorMethodTarget) ||
            nameResolver_.hasDefinitionPath(canonicalVectorMethodTarget) ||
            nameResolver_.hasDeclaredDefinitionPath(canonicalVectorMethodTarget) ||
            nameResolver_.hasImportedDefinitionPath(canonicalVectorMethodTarget)) {
          methodResolved = canonicalVectorMethodTarget;
        }
      }
      if (!isBuiltinMethod && !resolvedVectorAccessMethod &&
          !nameResolver_.hasDefinitionPath(methodResolved) &&
          !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
          !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
        (void)failCollectionAccessTargetDiagnostic("unknown method: " + methodResolved);
        failedReceiverProbe = true;
        return true;
      }
      if (skipResolvedResult) {
        return false;
      }
      resolved = methodResolved;
      resolvedMethod = isBuiltinMethod;
      hasMethodReceiverIndex = true;
      methodReceiverIndex = receiverIndex;
      return true;
    };
    bool resolvedReceiver = false;
    if (hasNamedArgs) {
      bool hasValuesNamedReceiver = false;
      for (size_t i = 0; i < expr.args().size(); ++i) {
        if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
            *expr.argNames()[i] == "values") {
          hasValuesNamedReceiver = true;
          if (tryResolveReceiverIndex(i, false)) {
            resolvedReceiver = true;
            break;
          }
        }
      }
      if (!resolvedReceiver && !hasValuesNamedReceiver) {
        resolvedReceiver = tryResolveReceiverIndex(0, false);
      }
      if (!resolvedReceiver && !hasValuesNamedReceiver) {
        for (size_t i = 1; i < expr.args().size(); ++i) {
          if (tryResolveReceiverIndex(i, false)) {
            resolvedReceiver = true;
            break;
          }
        }
      }
    } else {
      resolvedReceiver = tryResolveReceiverIndex(0, hasAlternativeCollectionReceiver);
    }
    if (!resolvedReceiver && probePositionalReorderedReceiver) {
      for (size_t i = 1; i < expr.args().size(); ++i) {
        if (tryResolveReceiverIndex(i, false)) {
          break;
        }
      }
    }
    if (failedReceiverProbe) {
      return false;
    }
    if (!hasMethodReceiverIndex && !expr.args().empty() &&
        (expr.args().front().kind() == Expr::Kind::Name ||
         expr.args().front().kind() == Expr::Kind::Call)) {
      bool isBuiltinMethod = false;
      std::string methodResolved;
      bool resolvedVectorAccessMethod = false;
      bool resolvedCanonicalKeyValueAccessMethod = false;
      std::string ignoredVectorElemType;
      const bool receiverSupportsBuiltinVectorSurfaceSemantics =
          usesBuiltinVectorSurfaceMethodSemantics &&
          (context.resolveVectorTarget(expr.args().front(), ignoredVectorElemType) ||
           context.resolveSoaVectorTarget(expr.args().front(), ignoredVectorElemType));
      const bool receiverIsBuiltinVectorAccessTarget =
          isValueSurfaceAccessHelperName(accessHelperName) &&
          context.resolveVectorTarget(expr.args().front(), ignoredVectorElemType);
      const bool receiverHasVisibleCanonicalVectorAccessHelper =
          receiverIsBuiltinVectorAccessTarget &&
          hasVisibleCanonicalVectorAccessHelper();
      if (receiverIsBuiltinVectorAccessTarget) {
        methodResolved = canonicalVectorAccessHelperTarget();
        if (receiverHasVisibleCanonicalVectorAccessHelper) {
          resolvedVectorAccessMethod = true;
        } else if (!hasVisiblePreferredVectorAccessHelper()) {
          return failCollectionAccessTargetDiagnostic(
              "unknown call target: " + methodResolved);
        }
      }
      if (explicitCanonicalKeyValueAccessCall &&
          isCanonicalKeyValueAccessHelperName(accessHelperName) &&
          context.resolveMapTarget(expr.args().front())) {
        methodResolved = canonicalKeyValueAccessHelperTarget();
        isBuiltinMethod = true;
        resolvedCanonicalKeyValueAccessMethod = true;
        if (!nameResolver_.hasDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          return failCollectionAccessTargetDiagnostic(
              "unknown call target: " + methodResolved);
        }
      }
      if (!preservesExplicitRemovedArrayAccessMethod &&
          isValueSurfaceAccessHelperName(accessHelperName) &&
          (!receiverIsBuiltinVectorAccessTarget ||
           !receiverHasVisibleCanonicalVectorAccessHelper) &&
          (!receiverSupportsBuiltinVectorSurfaceSemantics ||
           hasVisiblePreferredVectorAccessHelper() ||
           (receiverIsBuiltinVectorAccessTarget &&
            !receiverHasVisibleCanonicalVectorAccessHelper)) &&
          nameResolver_.resolveVectorHelperMethodTarget(
              params, locals, expr.args().front(), accessHelperName, methodResolved)) {
        if (isLegacyExperimentalVectorCompatibilityPath(methodResolved) &&
            !nameResolver_.hasDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          const std::string canonicalVectorMethodTarget =
              canonicalVectorAccessHelperTarget();
          if (nameResolver_.hasDefinitionFamilyPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasDefinitionPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasDeclaredDefinitionPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasImportedDefinitionPath(canonicalVectorMethodTarget)) {
            methodResolved = canonicalVectorMethodTarget;
          }
        }
        methodResolved = nameResolver_.preferVectorStdlibHelperPath(methodResolved);
        if (nameResolver_.hasDefinitionPath(methodResolved) ||
            nameResolver_.hasDeclaredDefinitionPath(methodResolved) ||
            nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          isBuiltinMethod = false;
          resolvedVectorAccessMethod = true;
        }
      }
      if (resolvedVectorAccessMethod || resolvedCanonicalKeyValueAccessMethod ||
          nameResolver_.resolveMethodTarget(params,
                                            locals,
                                            expr.namespacePrefix(),
                                            expr.args().front(),
                                            accessHelperName,
                                            methodResolved,
                                            isBuiltinMethod)) {
        if (!isBuiltinMethod && isLegacyExperimentalVectorCompatibilityTypePath(methodResolved) &&
            !nameResolver_.hasDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
          const std::string canonicalVectorMethodTarget =
              canonicalVectorAccessHelperTarget();
          if (nameResolver_.hasDefinitionFamilyPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasDefinitionPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasDeclaredDefinitionPath(canonicalVectorMethodTarget) ||
              nameResolver_.hasImportedDefinitionPath(canonicalVectorMethodTarget)) {
            methodResolved = canonicalVectorMethodTarget;
          }
        }
        if (isBuiltinMethod) {
          usedMethodTarget = true;
          hasMethodReceiverIndex = true;
          methodReceiverIndex = 0;
          resolved = methodResolved;
          resolvedMethod = true;
        } else {
          const size_t methodSlash = methodResolved.find_last_of('/');
          const bool hasStructReceiver =
              methodSlash != std::string::npos && methodSlash > 0 &&
              state_.structNames.count(methodResolved.substr(0, methodSlash)) > 0;
          if (hasStructReceiver) {
            usedMethodTarget = true;
            hasMethodReceiverIndex = true;
            methodReceiverIndex = 0;
            if (!resolvedVectorAccessMethod && !nameResolver_.hasDefinitionPath(methodResolved) &&
                !nameResolver_.hasDeclaredDefinitionPath(methodResolved) &&
                !nameResolver_.hasImportedDefinitionPath(methodResolved)) {
              return failCollectionAccessTargetDiagnostic("unknown method: " + methodResolved);
            }
            resolved = methodResolved;
            resolvedMethod = false;
          }
        }
      } else {
        std::string receiverStructPath;
        if (expr.args().front().kind() == Expr::Kind::Name) {
          if (const BindingInfo *paramBinding =
                  findParamBinding(params, expr.args().front().name())) {
            receiverStructPath =
                resolveTypePath(paramBinding->typeName, expr.args().front().namespacePrefix());
          } else if (auto it = locals.find(expr.args().front().name()); it != locals.end()) {
            receiverStructPath =
                resolveTypePath(it->second.typeName, expr.args().front().namespacePrefix());
          }
        } else if (expr.args().front().kind() == Expr::Kind::Call) {
          receiverStructPath =
              inference_.inferStructReturnPath(expr.args().front(), params, locals);
          if (receiverStructPath.empty()) {
            auto defIt = state_.defMap.find(nameResolver_.resolveCalleePath(expr.args().front()));
            if (defIt != state_.defMap.end() && defIt->second != nullptr) {
              BindingInfo inferredReturn;
              if (inference_.inferDefinitionReturnBinding(*defIt->second, inferredReturn)) {
                receiverStructPath =
                    resolveTypePath(inferredReturn.typeName, expr.args().front().namespacePrefix());
              }
            }
          }
          if (receiverStructPath.empty()) {
            const std::string resolvedReceiver =
                nameResolver_.resolveCalleePath(expr.args().front());
            if (state_.structNames.count(resolvedReceiver) > 0) {
              receiverStructPath = resolvedReceiver;
            }
          }
        }
        if (!receiverStructPath.empty() && receiverStructPath.front() != '/') {
          receiverStructPath.insert(receiverStructPath.begin(), '/');
        }
        if (!receiverStructPath.empty() && state_.structNames.count(receiverStructPath) > 0) {
          if (isSoaAccessHelperName(accessHelperName) &&
              isSoaReceiverStructPath(receiverStructPath)) {
            usedMethodTarget = true;
            hasMethodReceiverIndex = true;
            methodReceiverIndex = 0;
            resolved = nameResolver_.preferredSoaHelperTargetForCollectionType(
                accessHelperName, collection_helpers::kRootedSoa);
            resolvedMethod = true;
            return true;
          }
          if (isLegacyExperimentalVectorCompatibilityTypePath(
                  receiverStructPath)) {
            const std::string canonicalVectorMethodTarget =
                canonicalVectorAccessHelperTarget();
            if (nameResolver_.hasDefinitionFamilyPath(canonicalVectorMethodTarget) ||
                nameResolver_.hasDefinitionPath(canonicalVectorMethodTarget) ||
                nameResolver_.hasDeclaredDefinitionPath(canonicalVectorMethodTarget) ||
                nameResolver_.hasImportedDefinitionPath(canonicalVectorMethodTarget)) {
              usedMethodTarget = true;
              hasMethodReceiverIndex = true;
              methodReceiverIndex = 0;
              resolved = canonicalVectorMethodTarget;
              resolvedMethod = false;
              return true;
            }
          }
          return failCollectionAccessTargetDiagnostic("unknown method: " + receiverStructPath + "/" +
                                                      accessHelperName);
        }
      }
    }
    return true;
  }

  if ((isSimpleCallName(expr, "get") || isSimpleCallName(expr, collection_helpers::kGetRef) ||
       isSimpleCallName(expr, "ref") || isSimpleCallName(expr, collection_helpers::kRefRef)) &&
      expr.args().size() == 2 && state_.defMap.find(resolved) == state_.defMap.end()) {
    handledOut = true;
    bool failedReceiverProbe = false;
    auto tryResolveReceiverIndex = [&](size_t receiverIndex) {
      if (receiverIndex >= expr.args().size()) {
        return false;
      }
      const Expr &receiverCandidate = expr.args()[receiverIndex];
      std::string methodTarget;
      if (nameResolver_.resolveVectorHelperMethodTarget(
              params, locals, receiverCandidate, expr.name(), methodTarget)) {
        methodTarget = nameResolver_.preferVectorStdlibHelperPath(methodTarget);
        if (nameResolver_.hasDeclaredDefinitionPath(methodTarget) ||
            nameResolver_.hasImportedDefinitionPath(methodTarget)) {
          usedMethodTarget = true;
          resolved = methodTarget;
          resolvedMethod = false;
          hasMethodReceiverIndex = true;
          methodReceiverIndex = receiverIndex;
          return true;
        }
      }
      std::string elemType;
      if (!resolveDirectSoaReceiver(receiverCandidate, elemType)) {
        const std::string canonicalGetPath = canonicalizeLegacySoaGetHelperPath(expr.name());
        if (receiverCandidate.kind() == Expr::Kind::Call &&
            (isLegacyOrCanonicalSoaHelperPath(canonicalGetPath, "get") ||
             isLegacyOrCanonicalSoaHelperPath(canonicalGetPath, collection_helpers::kGetRef))) {
          usedMethodTarget = true;
          resolved = canonicalGetPath;
          resolvedMethod = false;
          hasMethodReceiverIndex = true;
          methodReceiverIndex = receiverIndex;
          return true;
        }
        return false;
      }
      usedMethodTarget = true;
      bool isBuiltinMethod = false;
      std::string methodResolved;
      if (!nameResolver_.resolveMethodTarget(params,
                                             locals,
                                             expr.namespacePrefix(),
                                             receiverCandidate,
                                             expr.name(),
                                             methodResolved,
                                             isBuiltinMethod)) {
        (void)validateExpr(params, locals, receiverCandidate);
        failedReceiverProbe = true;
        return true;
      }
      if (!isBuiltinMethod && state_.defMap.find(methodResolved) == state_.defMap.end()) {
        const std::string canonicalGetPath =
            canonicalizeLegacySoaGetHelperPath(methodResolved);
        const std::string canonicalRefPath =
            canonicalizeLegacySoaRefHelperPath(methodResolved);
        const bool isCanonicalSoaAccessHelper =
            isLegacyOrCanonicalSoaHelperPath(canonicalGetPath, "get") ||
            isLegacyOrCanonicalSoaHelperPath(canonicalGetPath, collection_helpers::kGetRef) ||
            isCanonicalSoaRefLikeHelperPath(canonicalRefPath);
        if (isCanonicalSoaAccessHelper) {
          resolved = methodResolved;
          resolvedMethod = false;
          hasMethodReceiverIndex = true;
          methodReceiverIndex = receiverIndex;
          return true;
        }
        (void)failCollectionAccessTargetDiagnostic("unknown method: " + methodResolved);
        failedReceiverProbe = true;
        return true;
      }
      resolved = methodResolved;
      resolvedMethod = isBuiltinMethod;
      hasMethodReceiverIndex = true;
      methodReceiverIndex = receiverIndex;
      return true;
    };

    const bool hasNamedArgs = hasNamedArguments(expr.argNames());
    bool resolvedReceiver = false;
    if (hasNamedArgs) {
      bool hasValuesNamedReceiver = false;
      for (size_t i = 0; i < expr.args().size(); ++i) {
        if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
            *expr.argNames()[i] == "values") {
          hasValuesNamedReceiver = true;
          if (tryResolveReceiverIndex(i)) {
            resolvedReceiver = true;
            break;
          }
        }
      }
      if (!resolvedReceiver && !hasValuesNamedReceiver) {
        resolvedReceiver = tryResolveReceiverIndex(0);
      }
      if (!resolvedReceiver && !hasValuesNamedReceiver) {
        for (size_t i = 1; i < expr.args().size(); ++i) {
          if (tryResolveReceiverIndex(i)) {
            break;
          }
        }
      }
    } else {
      (void)tryResolveReceiverIndex(0);
    }

    if (failedReceiverProbe) {
      return false;
    }
    return true;
  }

  // A free call whose first argument is a soa vector is a soa helper (`count(values)`); an
  // assignment to a soa local or struct field is not.
  const bool assignsPlace =
      isAssignCall(expr) && expr.args().size() == 2 &&
      (expr.args().front().kind() == Expr::Kind::Name ||
       (expr.args().front().kind() == Expr::Kind::Call && expr.args().front().isFieldAccess));
  if (!expr.isMethodCall && !expr.args().empty() && !assignsPlace &&
      state_.defMap.find(resolved) == state_.defMap.end() && !isSimpleCallName(expr, "to_soa") &&
      !isSimpleCallName(expr, "to_aos") && !isSimpleCallName(expr, collection_helpers::kToAosRef) &&
      !isSimpleCallName(expr, "contains") && !getBuiltinArrayAccessName(expr, accessHelperName)) {
    handledOut = true;
    const Expr &receiverCandidate = expr.args().front();
    std::string elemType;
    if (nameResolver_.resolveSoaVectorOrExperimentalBorrowedReceiver(
            receiverCandidate, params, locals, resolveDirectSoaReceiver, elemType)) {
      usedMethodTarget = true;
      bool isBuiltinMethod = false;
      std::string methodResolved;
      if (!nameResolver_.resolveMethodTarget(params,
                                             locals,
                                             expr.namespacePrefix(),
                                             receiverCandidate,
                                             expr.name(),
                                             methodResolved,
                                             isBuiltinMethod)) {
        (void)validateExpr(params, locals, receiverCandidate);
        return false;
      }
      if (!isBuiltinMethod && state_.defMap.find(methodResolved) == state_.defMap.end()) {
        std::string canonicalSoaMutatorPath = methodResolved;
        if (const size_t spec = canonicalSoaMutatorPath.find("__");
            spec != std::string::npos) {
          canonicalSoaMutatorPath.erase(spec);
        }
        if (!isLegacyOrCanonicalSoaHelperPath(canonicalSoaMutatorPath, "push") &&
            !isLegacyOrCanonicalSoaHelperPath(canonicalSoaMutatorPath, "reserve")) {
          return failCollectionAccessTargetDiagnostic("unknown method: " + methodResolved);
        }
      }
      resolved = methodResolved;
      resolvedMethod = isBuiltinMethod;
      hasMethodReceiverIndex = true;
      methodReceiverIndex = 0;
    }
    return true;
  }

  if (!expr.isMethodCall && expr.args().size() == 2 &&
      state_.defMap.find(resolved) == state_.defMap.end() &&
      (isSimpleCallName(expr, "contains") ||
       getCanonicalKeyValueAccessHelperNameForDispatch(expr, accessHelperName))) {
    handledOut = true;
    const Expr &receiverCandidate = expr.args().front();
    if (context.resolveMapTarget(receiverCandidate) &&
        !isLocalRootKeyValueAliasReceiverCall(receiverCandidate)) {
      usedMethodTarget = true;
      bool isBuiltinMethod = false;
      std::string methodResolved;
      if (!nameResolver_.resolveMethodTarget(params,
                                             locals,
                                             expr.namespacePrefix(),
                                             receiverCandidate,
                                             expr.name(),
                                             methodResolved,
                                             isBuiltinMethod)) {
        (void)validateExpr(params, locals, receiverCandidate);
        return false;
      }
      std::string canonicalKeyValueMethodHelperName;
      const bool resolvedCanonicalKeyValueHelper =
          resolveKeyValueHelperNameFromBareOrCanonicalSpelling(methodResolved,
                                                               canonicalKeyValueMethodHelperName);
      if (expr.name() == "contains" && resolvedCanonicalKeyValueHelper &&
          (collection_helpers::isContainsHelperName(canonicalKeyValueMethodHelperName)) &&
          !nameResolver_.hasImportedDefinitionPath("/contains") &&
          !nameResolver_.hasDeclaredDefinitionPath("/contains") &&
          !nameResolver_.hasImportedDefinitionPath(
              canonicalStdlibKeyValueContainsPathForResolvedMethod(methodResolved)) &&
          !nameResolver_.hasDeclaredDefinitionPath(
              canonicalStdlibKeyValueContainsPathForResolvedMethod(methodResolved))) {
        return failCollectionAccessTargetDiagnostic(
            "unknown call target: " +
            canonicalStdlibKeyValueContainsPathForResolvedMethod(methodResolved));
      }
      if (isBuiltinMethod) {
        const bool resolvedDeclaredCanonicalKeyValueHelper =
            resolvedCanonicalKeyValueHelper &&
            nameResolver_.hasDeclaredDefinitionPath(
                canonicalKeyValueHelperPathLocal(canonicalKeyValueMethodHelperName));
        const bool resolvedCanonicalContainsHelper =
            resolvedCanonicalKeyValueHelper &&
            (collection_helpers::isContainsHelperName(canonicalKeyValueMethodHelperName));
        const bool resolvedCanonicalAccessHelper =
            resolvedCanonicalKeyValueHelper &&
            isCanonicalKeyValueAccessHelperName(canonicalKeyValueMethodHelperName);
        if (resolvedDeclaredCanonicalKeyValueHelper &&
            !(resolvedCanonicalContainsHelper &&
              context.shouldBuiltinValidateBareKeyValueContainsCall) &&
            !(resolvedCanonicalAccessHelper &&
              context.shouldBuiltinValidateBareKeyValueAccessCall) &&
            !context.isIndexedArgsPackKeyValueReceiverTarget(receiverCandidate)) {
          isBuiltinMethod = false;
        }
      }
      if (isBuiltinMethod) {
        if (isCanonicalKeyValueContainsResolvedPath(methodResolved) &&
            !context.shouldBuiltinValidateBareKeyValueContainsCall &&
            !context.isIndexedArgsPackKeyValueReceiverTarget(receiverCandidate) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved)) {
          return failCollectionAccessTargetDiagnostic(
              "unknown call target: " + methodResolved);
        }
        if (isCanonicalKeyValueAccessResolvedPath(methodResolved) &&
            !context.shouldBuiltinValidateBareKeyValueAccessCall &&
            !context.isIndexedArgsPackKeyValueReceiverTarget(receiverCandidate) &&
            !nameResolver_.hasImportedDefinitionPath(methodResolved) &&
            !nameResolver_.hasDeclaredDefinitionPath(methodResolved)) {
          return failCollectionAccessTargetDiagnostic(
              "unknown call target: " + methodResolved);
        }
      } else if (state_.defMap.find(methodResolved) == state_.defMap.end() &&
                 !context.hasResolvableKeyValueHelperPath(methodResolved)) {
        return failCollectionAccessTargetDiagnostic("unknown method: " + methodResolved);
      }
      resolved = methodResolved;
      resolvedMethod = isBuiltinMethod;
      hasMethodReceiverIndex = true;
      methodReceiverIndex = 0;
    }
    return true;
  }

  return true;
}

} // namespace primec::semantics
