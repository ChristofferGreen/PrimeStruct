#include "TypeCheckerExprs.h"
#include "NameResolver.h"
#include "TypeCheckerInference.h"
#include "SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include <optional>
#include <string>
#include <utility>
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {

bool TypeCheckerExprs::resolveExprCollectionCountCapacityTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const ExprCollectionCountCapacityDispatchContext &context,
    bool &handledOut,
    std::optional<Expr> &rewrittenExprOut,
    std::string &resolved,
    bool &resolvedMethod,
    bool &usedMethodTarget,
    bool &hasMethodReceiverIndex,
    size_t &methodReceiverIndex) {
  handledOut = false;
  rewrittenExprOut.reset();
  const auto lacksVisibleMethodTargetPath = [&](const std::string &methodTargetPath) {
    return !nameResolver_.hasDeclaredDefinitionPath(methodTargetPath) &&
           !nameResolver_.hasImportedDefinitionPath(methodTargetPath);
  };
  const auto lacksVisibleResolvedMethodTarget =
      [&](const std::string &methodTargetPath, bool isBuiltinMethod) {
        return !isBuiltinMethod &&
               lacksVisibleMethodTargetPath(methodTargetPath);
      };
  const auto failUnknownMethodTarget = [&](const std::string &methodTargetPath) {
    return diagnostics_.failExprDiagnostic(expr, "unknown method: " + methodTargetPath);
  };
  const auto failInvisibleResolvedMethodTarget =
      [&](const std::string &methodTargetPath, bool isBuiltinMethod) {
        if (lacksVisibleResolvedMethodTarget(methodTargetPath,
                                             isBuiltinMethod)) {
          return failUnknownMethodTarget(methodTargetPath);
        }
        return true;
      };
  const auto failUnknownCallTarget = [&](const std::string &callTargetPath) {
    return diagnostics_.failExprDiagnostic(expr, "unknown call target: " + callTargetPath);
  };
  const auto failRemovedRootedVectorDirectCall = [&]() {
    if (const std::string removedRootedVectorDirectCallDiagnostic =
            nameResolver_.getRemovedRootedVectorDirectCallDiagnostic(expr);
        !removedRootedVectorDirectCallDiagnostic.empty()) {
      return diagnostics_.failExprDiagnostic(expr, removedRootedVectorDirectCallDiagnostic);
    }
    return true;
  };
  const auto promoteUnknownCapacityMethodToBuiltinValidation =
      [&](const Expr &receiverExpr,
          std::string &methodTargetPath,
          bool isBuiltinMethod) {
        const bool lacksVisibleCapacityMethodTargetBeforePromotion =
            lacksVisibleResolvedMethodTarget(methodTargetPath, isBuiltinMethod);
        const bool allowsCapacityBuiltinValidationPromotion =
            (context.isNonCollectionStructCapacityTarget == nullptr ||
             !context.isNonCollectionStructCapacityTarget(methodTargetPath)) &&
            context.promoteCapacityToBuiltinValidation != nullptr;
        if (lacksVisibleCapacityMethodTargetBeforePromotion &&
            allowsCapacityBuiltinValidationPromotion) {
          context.promoteCapacityToBuiltinValidation(
              receiverExpr, methodTargetPath, isBuiltinMethod, false);
        }
      };
  const auto reusesResolvedMethodMonomorphizedTarget = [&](const std::string &methodTargetPath,
                                                           bool isBuiltinMethod) {
    return !isBuiltinMethod && state_.defMap.find(methodTargetPath) == state_.defMap.end() &&
           resolved.rfind(methodTargetPath + "__t", 0) == 0;
  };
  const auto markMethodTargetUsage =
      [&]() {
        usedMethodTarget = true;
        hasMethodReceiverIndex = true;
        methodReceiverIndex = 0;
      };
  const auto resolveCurrentDefinitionArgsPackBinding =
      [&](const std::string &name, std::string &elemTypeOut) -> bool {
    elemTypeOut.clear();
    auto resolveBinding = [&](const BindingInfo &binding) {
      return getArgsPackElementType(binding, elemTypeOut);
    };
    if (const BindingInfo *paramBinding = findParamBinding(params, name)) {
      if (resolveBinding(*paramBinding)) {
        return true;
      }
    }
    if (auto localIt = locals.find(name); localIt != locals.end() &&
        resolveBinding(localIt->second)) {
      return true;
    }
    if (state_.currentValidationState.context.definitionPath.empty()) {
      return false;
    }
    if (auto paramsIt =
            state_.paramsByDef.find(state_.currentValidationState.context.definitionPath);
        paramsIt != state_.paramsByDef.end()) {
      if (const BindingInfo *binding = findParamBinding(paramsIt->second, name)) {
        return resolveBinding(*binding);
      }
    }
    auto defIt = state_.defMap.find(state_.currentValidationState.context.definitionPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      return false;
    }
    for (const Expr &param : defIt->second->parameters) {
      if (param.name != name) {
        continue;
      }
      BindingInfo binding;
      std::optional<std::string> restrictType;
      std::string parseError;
      return parseBindingInfo(param,
                              defIt->second->namespacePrefix,
                              state_.structNames,
                              nameResolver_.importAliases(),
                              binding,
                              restrictType,
                              parseError,
                              &state_.sumNames) &&
             resolveBinding(binding);
    }
    return false;
  };
  const auto resolveArgsPackCountReceiver =
      [&](const Expr &receiverExpr, std::string &elemTypeOut) -> bool {
    return receiverExpr.kind == Expr::Kind::Name &&
           resolveCurrentDefinitionArgsPackBinding(receiverExpr.name, elemTypeOut);
  };
  const auto resolveVisiblePreferredVectorHelperMethodTarget =
      [&](const Expr &receiverExpr, const char *helperName, std::string &methodTargetPath) {
        const bool resolvedVectorHelperMethodTarget = nameResolver_.resolveVectorHelperMethodTarget(
            params, locals, receiverExpr, helperName, methodTargetPath);
        if (resolvedVectorHelperMethodTarget) {
          methodTargetPath = nameResolver_.preferVectorStdlibHelperPath(methodTargetPath);
        }
        return resolvedVectorHelperMethodTarget &&
               !lacksVisibleMethodTargetPath(methodTargetPath);
      };
  const auto isCountOrCapacityHelperName =
      [](const std::string &helperName) {
        return collection_helpers::isCountHelperName(helperName) ||
               helperName == "capacity";
      };
  const auto isCountLikeHelperName =
      [](const std::string &helperName) {
        return collection_helpers::isCountHelperName(helperName);
      };
  auto isRetiredPublicMapPairCall = [&](const Expr &candidate) {
    if (candidate.kind != Expr::Kind::Call || candidate.isMethodCall) {
      return false;
    }
    std::string candidatePath = nameResolver_.resolveCalleePath(candidate);
    if (candidatePath.empty() && !candidate.name.empty()) {
      candidatePath = candidate.name;
    }
    return candidatePath == collection_helpers::kCanonicalMapPair ||
           candidate.name == collection_helpers::kCanonicalMapPair;
  };
  for (const Expr &arg : expr.args) {
    if (isRetiredPublicMapPairCall(arg)) {
      return diagnostics_.failExprDiagnostic(arg, "unknown call target: /std/collections/mapPair");
    }
  }
  // Deleted: a `removedRootMapMethodDiagnostic(expr)` check
  // used to live here, duplicating the identical check already performed
  // unconditionally in SemanticsValidator::validateExpr
  // (SemanticsValidatorExpr.cpp) before this function is ever reached, on
  // the same immutable `expr`. That earlier check always short-circuits
  // with an early return when the diagnostic is non-empty, so this copy
  // could never see a non-empty result. Confirmed unreachable both
  // structurally (see above) and empirically (0 hits across the full
  // release test suite with temporary hit-counting instrumentation).
  const auto canonicalVectorHelperPath =
      [](std::string_view helperName) {
        std::string path = canonicalVectorCompatibilityHelperPath(helperName);
        if (path.empty()) {
          path = "/std/collections/" + std::string("vector") + "/" +
                 std::string(helperName);
        }
        return path;
      };
  const auto hasDeclaredCanonicalVectorHelperPath =
      [&](std::string_view helperName) {
        const std::string path = canonicalVectorHelperPath(helperName);
        return !path.empty() && nameResolver_.hasDeclaredDefinitionPath(path);
      };
  const auto hasImportedCanonicalVectorHelperPath =
      [&](std::string_view helperName) {
        const std::string path = canonicalVectorHelperPath(helperName);
        return !path.empty() && nameResolver_.hasImportedDefinitionPath(path);
      };
  const auto lacksVisibleCanonicalVectorHelperPath =
      [&](std::string_view helperName) {
        const std::string path = canonicalVectorHelperPath(helperName);
        return path.empty() || lacksVisibleMethodTargetPath(path);
      };
  const auto isResolvedCountOrCapacityHelperInstantiation =
      [&]() {
        if (expr.isMethodCall || state_.defMap.find(resolved) == state_.defMap.end()) {
          return false;
        }
        const size_t lastSlash = resolved.find_last_of('/');
        const size_t generatedSuffix =
            resolved.find("__",
                          lastSlash == std::string::npos ? 0 : lastSlash + 1);
        if (generatedSuffix == std::string::npos) {
          return false;
        }
        const std::string helperName =
            resolved.substr(lastSlash == std::string::npos ? 0 : lastSlash + 1,
                            generatedSuffix - lastSlash - 1);
        return isCountOrCapacityHelperName(helperName);
      };
  const auto canonicalizeDirectExperimentalSoaWrapperCountHelperCall =
      [&]() -> std::string {
        if (expr.isMethodCall || expr.args.size() != 1) {
          return {};
        }
        const size_t lastSlash = resolved.find_last_of('/');
        const size_t specializationSuffix =
            resolved.find("__t", lastSlash == std::string::npos ? 0
                                                                : lastSlash + 1);
        std::string canonicalResolved = resolved;
        if (specializationSuffix != std::string::npos) {
          canonicalResolved.erase(specializationSuffix);
        }
        if (canonicalResolved.rfind(
                collection_paths::specializedTypePrefix(collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName), 0) != 0) {
          return {};
        }
        if (canonicalResolved.ends_with("/count")) {
          return collection_helpers::kCanonicalSoaCount;
        }
        if (canonicalResolved.ends_with("/count_ref")) {
          return collection_helpers::kCanonicalSoaCountRef;
        }
        return {};
      };
  const auto canonicalizeDirectSoaCountHelperResolved =
      [&]() -> std::string {
        if (expr.isMethodCall || expr.args.size() != 1) {
          return {};
        }
        const size_t lastSlash = resolved.find_last_of('/');
        const size_t specializationSuffix =
            resolved.find("__t", lastSlash == std::string::npos ? 0
                                                                : lastSlash + 1);
        std::string canonicalResolved = resolved;
        if (specializationSuffix != std::string::npos) {
          canonicalResolved.erase(specializationSuffix);
        }
        if (isCanonicalStdlibSoaHelperPath(canonicalResolved, "count") ||
            isCanonicalStdlibSoaHelperPath(canonicalResolved, collection_helpers::kCountRef)) {
          return canonicalResolved;
        }
        return {};
      };
  if (isResolvedCountOrCapacityHelperInstantiation()) {
    handledOut = true;
    return true;
  }
  if (const std::string canonicalDirectSoaCountPath =
          canonicalizeDirectSoaCountHelperResolved();
      isCanonicalStdlibSoaHelperPath(canonicalDirectSoaCountPath, collection_helpers::kCountRef)) {
    handledOut = true;
    resolved = canonicalDirectSoaCountPath;
    resolvedMethod = false;
    return true;
  }
  if (const std::string canonicalDirectExperimentalSoaCountPath =
          canonicalizeDirectExperimentalSoaWrapperCountHelperCall();
      canonicalDirectExperimentalSoaCountPath ==
      collection_helpers::kCanonicalSoaCountRef) {
    handledOut = true;
    resolved = canonicalDirectExperimentalSoaCountPath;
    resolvedMethod = false;
    return true;
  }
  const bool routesThroughNamespacedCountOrCapacityHelperSurface =
      context.isNamespacedVectorHelperCall &&
      isCountOrCapacityHelperName(context.namespacedHelper);
  const bool matchesNamedArgumentCountOrCapacityHelperFastPath =
      hasNamedArguments(expr.argNames) && expr.args.size() == 1 &&
      state_.defMap.find(resolved) == state_.defMap.end() &&
      routesThroughNamespacedCountOrCapacityHelperSurface;
  const auto resolvesNamedArgumentCountOrCapacityHelperTarget =
      [&](std::string &resolvedMethodTarget, bool &resolvedBuiltinMethod) {
        return nameResolver_.resolveMethodTarget(params,
                                                 locals,
                                                 expr.namespacePrefix,
                                                 expr.args.front(),
                                                 context.namespacedHelper,
                                                 resolvedMethodTarget,
                                                 resolvedBuiltinMethod) &&
               !resolvedBuiltinMethod &&
               state_.defMap.find(resolvedMethodTarget) != state_.defMap.end();
      };
  // Deleted: a second, identical
  // `isResolvedCountOrCapacityHelperInstantiation()` early-return used to
  // live here, duplicating the check a few lines above (kept). Nothing
  // between the two call sites mutates `expr`, `resolved`, or `defMap_`
  // (the lambda's captures), and the first call already returns from this
  // function whenever it is true, so this second call could only ever be
  // reached with the identical (already-false) result. Confirmed
  // unreachable both structurally and empirically (0 hits across the full
  // release test suite with temporary hit-counting instrumentation).
  const auto applyNamedArgumentCountOrCapacityHelperFastPath =
      [&]() {
        if (!matchesNamedArgumentCountOrCapacityHelperFastPath) {
          return false;
        }
        handledOut = true;
        bool isBuiltinMethod = false;
        std::string methodResolved;
        if (resolvesNamedArgumentCountOrCapacityHelperTarget(methodResolved,
                                                             isBuiltinMethod)) {
          markMethodTargetUsage();
          resolved = methodResolved;
          resolvedMethod = false;
        }
        return true;
      };
  if (applyNamedArgumentCountOrCapacityHelperFastPath()) {
    return true;
  }
  const auto tryResolveBareSimpleCountForwardingMethod =
      [&]() {
        if (expr.kind != Expr::Kind::Call || expr.isMethodCall || expr.args.size() != 1 ||
            !expr.namespacePrefix.empty() || !isSimpleCallName(expr, "count") ||
            hasNamedArguments(expr.argNames) || nameResolver_.hasDeclaredDefinitionPath("/count") ||
            nameResolver_.hasImportedDefinitionPath("/count")) {
          return false;
        }
        const Expr &receiver = expr.args.front();
        std::string visibleCountHelperTarget;
        const std::string rootedVectorCountTargetPath =
            nameResolver_.rootedVectorHelperPath("count");
        const bool resolvesVisibleCollectionCountHelper =
            resolveVisiblePreferredVectorHelperMethodTarget(
                receiver, "count", visibleCountHelperTarget) &&
            (visibleCountHelperTarget == rootedVectorCountTargetPath ||
             visibleCountHelperTarget == canonicalVectorHelperPath("count") ||
             visibleCountHelperTarget == collection_helpers::kRootedSoaCount ||
             visibleCountHelperTarget == collection_helpers::kCanonicalSoaCount ||
             visibleCountHelperTarget == collection_helpers::kCanonicalSoaCount ||
             visibleCountHelperTarget == collection_helpers::kRootedSoaCountRef ||
             visibleCountHelperTarget ==
                 collection_helpers::kCanonicalSoaCountRef ||
             visibleCountHelperTarget == collection_helpers::kCanonicalSoaCountRef);
        const bool receiverLooksLikeBuiltinCountTarget =
            resolvesVisibleCollectionCountHelper ||
            (context.resolveMapTarget != nullptr && context.resolveMapTarget(receiver)) ||
            inference_.inferExprReturnKind(receiver, params, locals) == ReturnKind::Array ||
            inference_.inferExprReturnKind(receiver, params, locals) == ReturnKind::String;
        if (receiverLooksLikeBuiltinCountTarget) {
          return false;
        }
        bool isBuiltinMethod = false;
        std::string methodResolved;
        if (!nameResolver_.resolveMethodTarget(params,
                                               locals,
                                               expr.namespacePrefix,
                                               receiver,
                                               "count",
                                               methodResolved,
                                               isBuiltinMethod) ||
            isBuiltinMethod || lacksVisibleMethodTargetPath(methodResolved)) {
          return false;
        }
        handledOut = true;
        markMethodTargetUsage();
        resolved = methodResolved;
        resolvedMethod = false;
        return true;
      };
  if (tryResolveBareSimpleCountForwardingMethod()) {
    return true;
  }

  Expr rewrittenVectorHelperCall;
  const auto tryRewriteBareNamedVectorHelperCall =
      [&](const char *helperName) {
        return context.tryRewriteBareVectorHelperCall != nullptr &&
               context.tryRewriteBareVectorHelperCall(
                   helperName, rewrittenVectorHelperCall);
      };
  const auto tryRewriteBareVectorCountOrCapacityHelperCall =
      [&]() {
        return tryRewriteBareNamedVectorHelperCall("count") ||
               tryRewriteBareNamedVectorHelperCall(collection_helpers::kCountRef) ||
               tryRewriteBareNamedVectorHelperCall("capacity");
      };
  const auto applyBareVectorCountOrCapacityHelperRewrite =
      [&]() {
        if (!tryRewriteBareVectorCountOrCapacityHelperCall()) {
          return false;
        }
        handledOut = true;
        rewrittenExprOut = std::move(rewrittenVectorHelperCall);
        return true;
      };
  if (applyBareVectorCountOrCapacityHelperRewrite()) {
    return true;
  }
  const auto failStdNamespacedVectorCountDiagnosticIfPresent = [&]() {
    if (const std::string stdNamespacedVectorCountDiagnosticMessage =
            classifyStdNamespacedVectorCountDiagnosticMessage(
                false,
                context.isDirectStdNamespacedVectorCountWrapperKeyValueTarget,
                isUndeclaredStdNamespacedVectorCompatibilityDirectCall(
                    expr.isMethodCall,
                    nameResolver_.resolveCalleePath(expr),
                    "count",
                    hasDeclaredCanonicalVectorHelperPath("count")),
                expr.args.size() == 1 && context.resolveMapTarget != nullptr &&
                    context.resolveMapTarget(expr.args.front()),
                isUnresolvableStdNamespacedVectorCompatibilityDirectCall(
                    expr.isMethodCall,
                    nameResolver_.resolveCalleePath(expr),
                    "count",
                    hasDeclaredCanonicalVectorHelperPath("count") ||
                        hasImportedCanonicalVectorHelperPath("count")));
        !stdNamespacedVectorCountDiagnosticMessage.empty()) {
      handledOut = true;
      return diagnostics_.failExprDiagnostic(expr, stdNamespacedVectorCountDiagnosticMessage);
    }
    return true;
  };
  if (!failStdNamespacedVectorCountDiagnosticIfPresent()) {
    return false;
  }
  const std::string countHelperName = [&]() -> std::string {
    const std::string resolvedPath = nameResolver_.resolveCalleePath(expr);
    if (context.isNamespacedVectorHelperCall && isCountLikeHelperName(context.namespacedHelper)) {
      return context.namespacedHelper;
    }
    if (isLegacyOrCanonicalSoaHelperPath(resolvedPath, collection_helpers::kCountRef)) {
      return collection_helpers::kCountRef;
    }
    return "count";
  }();
  const bool usesExplicitStdNamespacedVectorCountHelper =
      countHelperName == "count" && isStdNamespacedVectorCompatibilityHelperPath(
                                        nameResolver_.resolveCalleePath(expr), countHelperName);
  const bool lacksVisibleStdNamespacedVectorCountDefinition =
      !hasDeclaredCanonicalVectorHelperPath("count") &&
      !hasImportedCanonicalVectorHelperPath("count");
  const bool usesNonBuiltinStdNamespacedVectorCountShape =
      expr.args.size() != 1 || !expr.templateArgs.empty() ||
      expr.hasBodyArguments || !expr.bodyArguments.empty();
  if (usesExplicitStdNamespacedVectorCountHelper &&
      lacksVisibleStdNamespacedVectorCountDefinition &&
      usesNonBuiltinStdNamespacedVectorCountShape) {
    handledOut = true;
    return failUnknownCallTarget(canonicalVectorHelperPath("count"));
  }
  const bool isSingleArgCountCall = expr.args.size() == 1;
  const bool isMultiArgCountCall = !isSingleArgCountCall;
  const bool routesThroughVectorBuiltinCountSurface =
      nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "count") ||
      countHelperName == collection_helpers::kCountRef;
  if (expr.isMethodCall && countHelperName == "count" && expr.args.size() == 1) {
    std::string argsPackElemType;
    if (resolveArgsPackCountReceiver(expr.args.front(), argsPackElemType)) {
      handledOut = true;
      markMethodTargetUsage();
      resolved = collection_helpers::kRootedArrayCount;
      resolvedMethod = true;
      return true;
    }
  }
  const bool routesThroughNamespacedVectorCountHelperSurface =
      context.isNamespacedVectorHelperCall &&
      isCountLikeHelperName(context.namespacedHelper);
  const bool isArrayNamespacedVectorCountCompatibilityActive =
      context.isArrayNamespacedVectorCountCompatibilityCall != nullptr &&
      context.isArrayNamespacedVectorCountCompatibilityCall(expr);
  const bool matchesNamespacedVectorCountFallbackRouteShape =
      routesThroughNamespacedVectorCountHelperSurface && routesThroughVectorBuiltinCountSurface &&
      isSingleArgCountCall && !nameResolver_.hasDefinitionPath(resolved) &&
      !isArrayNamespacedVectorCountCompatibilityActive;
  const bool routesThroughNamespacedVectorCountFallback =
      !isStdNamespacedVectorCompatibilityDirectCall(
          expr.isMethodCall, nameResolver_.resolveCalleePath(expr), countHelperName) &&
      matchesNamespacedVectorCountFallbackRouteShape;
  const bool hasResolvedCountDefinitionTarget = state_.defMap.find(resolved) != state_.defMap.end();
  const bool allowsUnresolvedSingleArgCountRoute =
      !hasResolvedCountDefinitionTarget;
  const bool matchesSingleArgCountRouteInputs =
      allowsUnresolvedSingleArgCountRoute ||
      routesThroughNamespacedVectorCountFallback;
  const bool matchesSingleArgCountRouteShape =
      isSingleArgCountCall &&
      matchesSingleArgCountRouteInputs;
  const bool matchesMultiArgCountRouteInputs =
      hasResolvedCountDefinitionTarget;
  const bool matchesMultiArgCountRouteShape =
      isMultiArgCountCall &&
      matchesMultiArgCountRouteInputs;
  const bool matchesCountRouteArgShape =
      matchesSingleArgCountRouteShape ||
      matchesMultiArgCountRouteShape;
  const bool routesThroughCountMethodSurface =
      routesThroughVectorBuiltinCountSurface;
  const bool countMethodSurfaceHasNamedArguments =
      hasNamedArguments(expr.argNames);
  const bool routesThroughUnimportedStdNamespacedVectorCountCompatibilityDirectCall =
      isUnimportedStdNamespacedVectorCompatibilityDirectCall(
          expr.isMethodCall,
          nameResolver_.resolveCalleePath(expr),
          countHelperName,
          nameResolver_.hasImportedDefinitionPath(
              countHelperName == collection_helpers::kCountRef
                  ? nameResolver_.preferredSoaHelperTargetForCollectionType(
                        collection_helpers::kCountRef, collection_helpers::kRootedSoa)
                  : canonicalVectorHelperPath("count")));
  const bool countMethodSurfaceHasNoArguments = expr.args.empty();
  const bool violatesCountMethodSurfacePreconditions =
      countMethodSurfaceHasNamedArguments ||
      routesThroughUnimportedStdNamespacedVectorCountCompatibilityDirectCall ||
      countMethodSurfaceHasNoArguments;
  const bool allowsCountMethodSurfacePreconditions =
      !violatesCountMethodSurfacePreconditions;
  const bool allowsCountMethodSurfaceCompatibility =
      !isArrayNamespacedVectorCountCompatibilityActive;
  const bool allowsCountMethodSurfaceRouteShape =
      routesThroughCountMethodSurface && matchesCountRouteArgShape;
  const bool matchesCountMethodSurfaceRoute =
      allowsCountMethodSurfacePreconditions &&
      allowsCountMethodSurfaceCompatibility &&
      allowsCountMethodSurfaceRouteShape;
  if (matchesCountMethodSurfaceRoute) {
    handledOut = true;
    markMethodTargetUsage();
    const Expr &receiver = expr.args.front();
    const bool isDirectNamedCountReceiverCall =
        !expr.isMethodCall && isSingleArgCountCall &&
        receiver.kind == Expr::Kind::Name;
    const bool requestsStdNamespacedVectorCountHelper =
        isStdNamespacedVectorCompatibilityHelperPath(nameResolver_.resolveCalleePath(expr),
                                                     countHelperName);
    const std::string rootedVectorCountTargetPath =
        nameResolver_.rootedVectorHelperPath(countHelperName);
    const std::string stdlibVectorCountTargetPath =
        canonicalVectorHelperPath(countHelperName);
    const std::string explicitVectorCountTargetPath =
        requestsStdNamespacedVectorCountHelper
            ? stdlibVectorCountTargetPath
            : rootedVectorCountTargetPath;
    const bool countResolveMissLacksBodyArguments =
        !(expr.hasBodyArguments || !expr.bodyArguments.empty()) ||
        expr.args.empty();
    bool isBuiltinMethod = false;
    std::string methodResolved;
    const bool hasVisibleCountHelperMethodTarget =
        resolveVisiblePreferredVectorHelperMethodTarget(
            receiver, countHelperName.c_str(), methodResolved);
    const bool needsDirectCountMethodTargetResolution =
        !hasVisibleCountHelperMethodTarget;
    const bool resolvedCountMethodTargetDirectly =
        needsDirectCountMethodTargetResolution &&
        nameResolver_.resolveMethodTarget(params,
                                          locals,
                                          expr.namespacePrefix,
                                          receiver,
                                          countHelperName.c_str(),
                                          methodResolved,
                                          isBuiltinMethod);
    const bool redirectsCanonicalStdNamespacedVectorCountMethodToExplicitTarget =
        resolvedCountMethodTargetDirectly && expr.isMethodCall &&
        requestsStdNamespacedVectorCountHelper;
    if (redirectsCanonicalStdNamespacedVectorCountMethodToExplicitTarget) {
      methodResolved = explicitVectorCountTargetPath;
      diagnostics_.error().clear();
      isBuiltinMethod = false;
    }
    const bool failsCountMethodTargetResolution =
        needsDirectCountMethodTargetResolution &&
        !resolvedCountMethodTargetDirectly;
    if (failsCountMethodTargetResolution) {
      if (countResolveMissLacksBodyArguments) {
        (void)validateExpr(params, locals, receiver);
        return false;
      }
      std::string countResolveMissTargetPath;
      if (routesThroughNamespacedVectorCountHelperSurface) {
        countResolveMissTargetPath = explicitVectorCountTargetPath;
      } else {
        std::string typeName;
        const BindingInfo *countResolveMissReceiverBinding = nullptr;
        if (receiver.kind == Expr::Kind::Name) {
          if (const BindingInfo *paramBinding =
                  findParamBinding(params, receiver.name)) {
            countResolveMissReceiverBinding = paramBinding;
          } else if (auto it = locals.find(receiver.name); it != locals.end()) {
            countResolveMissReceiverBinding = &it->second;
          }
        }
        if (countResolveMissReceiverBinding != nullptr) {
          typeName = countResolveMissReceiverBinding->typeName;
        }
        if (typeName.empty()) {
          typeName = nameResolver_.inferPointerLikeCallReturnType(receiver, params, locals);
        }
        if (typeName.empty()) {
          const bool resolvesCountReceiverTypeFromPointerExpr =
              isPointerExpr(receiver, params, locals);
          const bool resolvesCountReceiverTypeFromPointerLikeExpr =
              !resolvesCountReceiverTypeFromPointerExpr &&
              isPointerLikeExpr(receiver, params, locals);
          const char *countResolveMissPointerTypeName =
              resolvesCountReceiverTypeFromPointerExpr
                  ? "Pointer"
                  : (resolvesCountReceiverTypeFromPointerLikeExpr
                         ? "Reference"
                         : nullptr);
          if (countResolveMissPointerTypeName != nullptr) {
            typeName = countResolveMissPointerTypeName;
          }
        }
        const bool resolvesPointerLikeCountReceiverType =
            typeName == "Pointer" || typeName == "Reference";
        if (!resolvesPointerLikeCountReceiverType) {
          (void)validateExpr(params, locals, receiver);
          return false;
        }
        countResolveMissTargetPath = "/" + typeName + "/" + countHelperName;
      }
      methodResolved = countResolveMissTargetPath;
      diagnostics_.error().clear();
      isBuiltinMethod = false;
    }
    if (reusesResolvedMethodMonomorphizedTarget(methodResolved,
                                                isBuiltinMethod)) {
      methodResolved = resolved;
    }
    const bool resolvesCanonicalDirectSoaCountHelper =
        !expr.isMethodCall && expr.args.size() == 1 &&
        (methodResolved == collection_helpers::kCanonicalSoaCount ||
         methodResolved == collection_helpers::kCanonicalSoaCountRef);
    if (resolvesCanonicalDirectSoaCountHelper) {
      resolved = methodResolved;
      resolvedMethod = false;
      return true;
    }
    if (!failRemovedRootedVectorDirectCall()) {
      return false;
    }
    const bool failsCountUnknownTargetValidation =
        isDirectNamedCountReceiverCall && countHelperName == "count" &&
        methodResolved == rootedVectorCountTargetPath &&
        lacksVisibleMethodTargetPath(rootedVectorCountTargetPath) &&
        lacksVisibleCanonicalVectorHelperPath(countHelperName);
    if (failsCountUnknownTargetValidation) {
      return failUnknownCallTarget(methodResolved);
    }
    if (receiver.kind == Expr::Kind::Call &&
        lacksVisibleResolvedMethodTarget(methodResolved, isBuiltinMethod) &&
        !validateExpr(params, locals, receiver)) {
      return false;
    }
    if (!failInvisibleResolvedMethodTarget(methodResolved, isBuiltinMethod)) {
      return false;
    }
    resolved = methodResolved;
    resolvedMethod = isBuiltinMethod;
    return true;
  }

  const bool capacityMethodSurfaceHasNamedArguments =
      hasNamedArguments(expr.argNames);
  const bool routesThroughUnimportedStdNamespacedVectorCapacityCompatibilityDirectCall =
      isUnimportedStdNamespacedVectorCompatibilityDirectCall(
          expr.isMethodCall,
          nameResolver_.resolveCalleePath(expr),
          "capacity",
          hasImportedCanonicalVectorHelperPath("capacity"));
  const bool capacityMethodSurfaceUsesNonVectorBuiltinName =
      !nameResolver_.isUnqualifiedCollectionBuiltinName(expr, "capacity");
  const bool violatesCapacityMethodSurfacePreconditions =
      capacityMethodSurfaceHasNamedArguments ||
      routesThroughUnimportedStdNamespacedVectorCapacityCompatibilityDirectCall ||
      capacityMethodSurfaceUsesNonVectorBuiltinName;
  const bool allowsCapacityMethodSurfacePreconditions =
      !violatesCapacityMethodSurfacePreconditions;
  const bool routesThroughNamespacedVectorCapacityHelperSurface =
      context.isNamespacedVectorHelperCall;
  const bool routesThroughNamespacedVectorCapacityCallSurface =
      context.isNamespacedVectorCapacityCall;
  const bool capacityMethodSurfaceHasNoArguments =
      expr.args.empty();
  const bool capacityMethodSurfaceUsesSingleArgument =
      expr.args.size() == 1;
  const bool capacityMethodSurfaceLacksResolvedDefinitionTarget =
      state_.defMap.find(resolved) == state_.defMap.end();
  const bool matchesHelperCapacityMethodSurfaceArgumentShape =
      !(capacityMethodSurfaceHasNoArguments ||
        capacityMethodSurfaceUsesSingleArgument);
  const bool matchesHelperCapacityMethodSurfaceRouteInputs =
      matchesHelperCapacityMethodSurfaceArgumentShape &&
      !capacityMethodSurfaceLacksResolvedDefinitionTarget;
  const bool matchesHelperCapacityMethodSurfaceRouteShape =
      matchesHelperCapacityMethodSurfaceRouteInputs &&
      routesThroughNamespacedVectorCapacityHelperSurface;
  const bool matchesSingleArgCapacityMethodSurfaceRouteInputs =
      capacityMethodSurfaceLacksResolvedDefinitionTarget ||
      routesThroughNamespacedVectorCapacityCallSurface;
  const bool matchesSingleArgCapacityMethodSurfaceRouteShape =
      capacityMethodSurfaceUsesSingleArgument &&
      matchesSingleArgCapacityMethodSurfaceRouteInputs;
  const bool routesThroughCapacityMethodSurface =
      matchesHelperCapacityMethodSurfaceRouteShape ||
      matchesSingleArgCapacityMethodSurfaceRouteShape;
  const bool matchesCapacityMethodSurfaceRoute =
      allowsCapacityMethodSurfacePreconditions &&
      routesThroughCapacityMethodSurface;
  if (matchesCapacityMethodSurfaceRoute) {
    handledOut = true;
    markMethodTargetUsage();
    const Expr &receiver = expr.args.front();
    bool isBuiltinMethod = false;
    std::string methodResolved;
    {
                const std::string stdlibVectorCapacityTargetPath =
                    canonicalVectorHelperPath("capacity");
                const std::string rootedVectorCapacityTargetPath =
                    nameResolver_.rootedVectorHelperPath("capacity");
                const auto assignStdlibVectorCapacityCompatibilityTarget =
                    [&]() {
                      methodResolved = stdlibVectorCapacityTargetPath;
                      isBuiltinMethod = true;
                    };
                const bool usesStdNamespacedCapacityCompatibilityHelper =
                    isStdNamespacedVectorCompatibilityHelperPath(
                        nameResolver_.resolveCalleePath(expr), "capacity");
                const bool hasVisibleCapacityHelperMethodTarget =
                    resolveVisiblePreferredVectorHelperMethodTarget(
                        receiver, "capacity", methodResolved);
                const bool hasDeclaredStdlibVectorCapacityHelperTarget =
                    nameResolver_.hasDeclaredDefinitionPath(stdlibVectorCapacityTargetPath) ||
                    state_.defMap.find(stdlibVectorCapacityTargetPath) != state_.defMap.end();
                const bool needsDirectCapacityMethodTargetResolution =
                    !usesStdNamespacedCapacityCompatibilityHelper &&
                    !hasVisibleCapacityHelperMethodTarget;
                const bool resolvedCapacityMethodTargetDirectly =
                    needsDirectCapacityMethodTargetResolution &&
                    nameResolver_.resolveMethodTarget(params,
                                                      locals,
                                                      expr.namespacePrefix,
                                                      receiver,
                                                      "capacity",
                                                      methodResolved,
                                                      isBuiltinMethod);
                const bool failsCapacityMethodTargetResolution =
                    needsDirectCapacityMethodTargetResolution &&
                    !resolvedCapacityMethodTargetDirectly;
                if (usesStdNamespacedCapacityCompatibilityHelper &&
                    hasDeclaredStdlibVectorCapacityHelperTarget) {
                  methodResolved = stdlibVectorCapacityTargetPath;
                  isBuiltinMethod = false;
                } else if (usesStdNamespacedCapacityCompatibilityHelper) {
                  assignStdlibVectorCapacityCompatibilityTarget();
                } else if (failsCapacityMethodTargetResolution) {
                  (void)validateExpr(params, locals, receiver);
                  return false;
                }
                if (reusesResolvedMethodMonomorphizedTarget(methodResolved,
                                                            isBuiltinMethod)) {
                  methodResolved = resolved;
                }
                if (!failRemovedRootedVectorDirectCall()) {
                  return false;
                }
                if (!expr.isMethodCall && expr.args.size() == 1 &&
                    receiver.kind == Expr::Kind::Name &&
                    methodResolved == rootedVectorCapacityTargetPath &&
                    lacksVisibleMethodTargetPath(rootedVectorCapacityTargetPath) &&
                    lacksVisibleMethodTargetPath(stdlibVectorCapacityTargetPath)) {
                  return failUnknownCallTarget(methodResolved);
                }
                promoteUnknownCapacityMethodToBuiltinValidation(
                    receiver, methodResolved, isBuiltinMethod);
                if (!failInvisibleResolvedMethodTarget(methodResolved,
                                                      isBuiltinMethod)) {
                  return false;
                }
    }
    resolved = methodResolved;
    resolvedMethod = isBuiltinMethod;
    return true;
  }

  return true;
}

} // namespace primec::semantics
