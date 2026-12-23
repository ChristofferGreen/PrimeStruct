#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CollectionHelperNames.h"

#include <functional>
#include <string>
#include <string_view>

namespace primec::semantics {

namespace {

bool isCanonicalKeyValueMethodHelper(std::string_view helperName) {
  return collection_helpers::isCountHelperName(helperName) ||
         helperName == "size" ||
         collection_helpers::isContainsHelperName(helperName) ||
         collection_helpers::isTryAtHelperName(helperName) ||
         collection_helpers::isAtHelperName(helperName) ||
         collection_helpers::isAtUnsafeHelperName(helperName) ||
         collection_helpers::isInsertHelperName(helperName);
}

std::string canonicalKeyValueMethodHelperTarget(std::string_view helperName) {
  const StdlibSurfaceMetadata *metadata =
      keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  return stdlibSurfaceCanonicalHelperPath(metadata->id, helperName);
}

bool isCanonicalVectorAccessMethodHelper(std::string_view helperName) {
  return helperName == "at" || helperName == "at_unsafe";
}

bool isExplicitVectorCompatibilityMethodNamespace(std::string_view namespacePrefix) {
  return namespacePrefix == "vector" ||
         isCanonicalVectorCompatibilityNamespace(namespacePrefix);
}

bool isVectorFamilyHelperPath(const std::string &path) {
  return collection_helpers::isRootedSoaPath(path) ||
         path.rfind(collection_helpers::kCanonicalSoaPrefix, 0) == 0 ||
         isCanonicalVectorCompatibilityPath(path) ||
         path.rfind(legacyExperimentalVectorCompatibilityPrefix(), 0) == 0;
}

std::string_view normalizeFileLateFallbackMethodName(std::string_view methodName) {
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

} // namespace

bool TypeCheckerExprs::validateExprLateUnknownTargetFallbacks(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const ExprLateUnknownTargetFallbackContext &context,
    bool &handledOut) {
  auto failLateUnknownTargetDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(expr, std::move(message));
  };
  handledOut = false;
  // TODO-4610: some rewrite branches below re-enter validateExpr() on a
  // reshaped copy of `expr` that can still classify identically and land
  // back in this same function (observed for method-call sugar over a
  // struct-field-access chain into a Reference/Pointer<vector<T>> field,
  // e.g. `h.owner[h.position]` - each rewrite reconstructs a fresh copy of
  // the receiver, so pointer-identity dedup can't catch the cycle). Bound
  // the recursion so a misclassification fails closed with a diagnostic
  // instead of an unbounded stack recursion / hang.
  if (lateUnknownTargetRewriteDepth_ >= 32) {
    return failLateUnknownTargetDiagnostic("unknown call target: " +
                                           nameResolver_.resolveCalleePath(expr));
  }
  struct RecursionGuard {
    int &depth;
    RecursionGuard(int &d) : depth(d) { ++depth; }
    ~RecursionGuard() { --depth; }
  } recursionGuard(lateUnknownTargetRewriteDepth_);
  const std::string resolvedTarget = nameResolver_.resolveExprConcreteCallPath(
      params, locals, expr, nameResolver_.resolveCalleePath(expr));
  // Importing and calling a map helper (`m.at(k)` / `m.at_unsafe(k)`) puts
  // `/std/collections/map/at(_unsafe)` in the definition family table, which
  // would otherwise short-circuit unqualified method calls like `v.at(0)` on a
  // non-map receiver before the vector/array/string/soa access rewrite below.
  const bool mapAccessTargetForNonMapMethod =
      expr.isMethodCall && expr.namespacePrefix().empty() &&
      expr.name().find('/') == std::string::npos && !expr.args().empty() &&
      (resolvedTarget == collection_helpers::kCanonicalMapAt ||
       resolvedTarget == collection_helpers::kCanonicalMapAtUnsafe) &&
      !(context.resolveMapTarget != nullptr && context.resolveMapTarget(expr.args().front()));
  if (!mapAccessTargetForNonMapMethod && nameResolver_.hasDefinitionFamilyPath(resolvedTarget)) {
    return true;
  }
  if (!expr.isMethodCall && resolvedTarget == "/file_error/why") {
    handledOut = true;
    if (hasNamedArguments(expr.argNames())) {
      return failLateUnknownTargetDiagnostic("named arguments not supported for builtin calls");
    }
    if (!expr.templateArgs().empty()) {
      return failLateUnknownTargetDiagnostic("why does not accept template arguments");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failLateUnknownTargetDiagnostic("why does not accept block arguments");
    }
    if (expr.args().size() != 1) {
      return failLateUnknownTargetDiagnostic("why does not accept arguments");
    }
    return validateExpr(params, locals, expr.args().front());
  }
  std::string normalizedMethodName = expr.name();
  if (!normalizedMethodName.empty() && normalizedMethodName.front() == '/') {
    normalizedMethodName.erase(normalizedMethodName.begin());
  }
  const size_t methodSlash = normalizedMethodName.find_last_of('/');
  if (methodSlash != std::string::npos) {
    normalizedMethodName = normalizedMethodName.substr(methodSlash + 1);
  }
  std::string normalizedMethodNamespace = expr.namespacePrefix();
  if (!normalizedMethodNamespace.empty() &&
      normalizedMethodNamespace.front() == '/') {
    normalizedMethodNamespace.erase(normalizedMethodNamespace.begin());
  }
  const bool requestsExplicitVectorCompatibilityMethod =
      isExplicitVectorCompatibilityMethodNamespace(normalizedMethodNamespace) ||
      nameResolver_.isRootedVectorHelperPath(expr.name()) ||
      isCanonicalVectorCompatibilityPath(expr.name());
  if (context.resolveMapTarget != nullptr && expr.isMethodCall &&
      !requestsExplicitVectorCompatibilityMethod &&
      isCanonicalKeyValueMethodHelper(normalizedMethodName) && !expr.args().empty() &&
      (context.resolveMapTarget(expr.args().front()) ||
       (context.isIndexedArgsPackKeyValueReceiverTarget != nullptr &&
        context.isIndexedArgsPackKeyValueReceiverTarget(expr.args().front())))) {
    Expr rewrittenKeyValueMethodCall = expr;
    rewrittenKeyValueMethodCall.isMethodCall = false;
    rewrittenKeyValueMethodCall.mutableNamespacePrefix().clear();
    rewrittenKeyValueMethodCall.setName(nameResolver_.preferredKeyValueMethodTargetForCall(
        params, locals, expr.args().front(), normalizedMethodName));
    if (rewrittenKeyValueMethodCall.name().empty()) {
      rewrittenKeyValueMethodCall.setName(
          canonicalKeyValueMethodHelperTarget(normalizedMethodName));
    }
    handledOut = true;
    return validateExpr(params, locals, rewrittenKeyValueMethodCall);
  }
  if (expr.isMethodCall && !requestsExplicitVectorCompatibilityMethod &&
      isCanonicalVectorAccessMethodHelper(normalizedMethodName) && !expr.args().empty()) {
    const Expr &receiverExpr = expr.args().front();
    const bool isKeyValueReceiver =
        context.resolveMapTarget != nullptr &&
        context.resolveMapTarget(receiverExpr);
    if (!isKeyValueReceiver) {
      std::string vectorMethodTarget;
      if (nameResolver_.resolveVectorHelperMethodTarget(
              params, locals, receiverExpr, normalizedMethodName, vectorMethodTarget) &&
          isVectorFamilyHelperPath(vectorMethodTarget)) {
        Expr rewrittenVectorMethodCall = expr;
        rewrittenVectorMethodCall.isMethodCall = false;
        rewrittenVectorMethodCall.mutableNamespacePrefix().clear();
        rewrittenVectorMethodCall.setName(vectorMethodTarget);
        handledOut = true;
        return validateExpr(params, locals, rewrittenVectorMethodCall);
      }
      bool hasCollectionReceiver = false;
      std::string matchedCollectionTypePath;
      std::string receiverCollectionTypePath;
      if (nameResolver_.resolveCallCollectionTypePath(
              receiverExpr, params, locals, receiverCollectionTypePath)) {
        matchedCollectionTypePath = receiverCollectionTypePath;
        hasCollectionReceiver = collection_helpers::isCollectionFamilyRoot(receiverCollectionTypePath, collection_helpers::CollectionFamily::Vector) ||
                                collection_helpers::isCollectionFamilyRoot(receiverCollectionTypePath, collection_helpers::CollectionFamily::Array) ||
                                collection_helpers::isCollectionFamilyRoot(receiverCollectionTypePath, collection_helpers::CollectionFamily::String) ||
                                collection_helpers::isCollectionFamilyRoot(receiverCollectionTypePath, collection_helpers::CollectionFamily::Soa);
      }
      if (!hasCollectionReceiver) {
        std::string receiverTypeText;
        if (inference_.inferQueryExprTypeText(receiverExpr, params, locals, receiverTypeText)) {
          const std::string normalizedCollectionType =
              nameResolver_.normalizeCollectionTypePath(receiverTypeText);
          matchedCollectionTypePath = normalizedCollectionType;
          hasCollectionReceiver = collection_helpers::isCollectionFamilyRoot(normalizedCollectionType, collection_helpers::CollectionFamily::Vector) ||
                                  collection_helpers::isCollectionFamilyRoot(normalizedCollectionType, collection_helpers::CollectionFamily::Array) ||
                                  collection_helpers::isCollectionFamilyRoot(normalizedCollectionType, collection_helpers::CollectionFamily::String) ||
                                  collection_helpers::isCollectionFamilyRoot(normalizedCollectionType, collection_helpers::CollectionFamily::Soa);
        }
      }
      if (!hasCollectionReceiver) {
        const ReturnKind receiverKind =
            inference_.inferExprReturnKind(receiverExpr, params, locals);
        hasCollectionReceiver =
            receiverKind == ReturnKind::Array || receiverKind == ReturnKind::String;
      }
      if (!hasCollectionReceiver && receiverExpr.kind() == Expr::Kind::Name) {
        if (const BindingInfo *paramBinding = findParamBinding(params, receiverExpr.name())) {
          hasCollectionReceiver = primec::semantics::isArgsPackBinding(*paramBinding);
        } else {
          auto localIt = locals.find(receiverExpr.name());
          if (localIt != locals.end()) {
            hasCollectionReceiver = primec::semantics::isArgsPackBinding(localIt->second);
          }
        }
      }
      if (hasCollectionReceiver) {
        Expr rewrittenVectorMethodCall = expr;
        rewrittenVectorMethodCall.isMethodCall = false;
        rewrittenVectorMethodCall.mutableNamespacePrefix().clear();
        // array receivers keep the builtin bare array helper; only
        // vector-family receivers use the preferred vector helper
        rewrittenVectorMethodCall.setName(
            collection_helpers::isCollectionFamilyRoot(matchedCollectionTypePath,
                                                       collection_helpers::CollectionFamily::Array)
                ? normalizedMethodName
                : nameResolver_.preferredBareVectorHelperTarget(normalizedMethodName));
        handledOut = true;
        return validateExpr(params, locals, rewrittenVectorMethodCall);
      }
    }
  }

  if (expr.isMethodCall && !requestsExplicitVectorCompatibilityMethod &&
      (collection_helpers::isGetHelperName(normalizedMethodName) ||
       collection_helpers::isRefHelperName(normalizedMethodName) ||
       collection_helpers::isToAosHelperName(normalizedMethodName)) &&
      !expr.args().empty()) {
    std::string collectionMethodTarget;
    if (nameResolver_.resolveVectorHelperMethodTarget(
            params, locals, expr.args().front(), normalizedMethodName, collectionMethodTarget) &&
        nameResolver_.hasVisibleDefinitionPathForCurrentImports(collectionMethodTarget)) {
      Expr rewrittenCollectionMethodCall = expr;
      rewrittenCollectionMethodCall.isMethodCall = false;
      rewrittenCollectionMethodCall.mutableNamespacePrefix().clear();
      rewrittenCollectionMethodCall.setName(collectionMethodTarget);
      handledOut = true;
      return validateExpr(params, locals, rewrittenCollectionMethodCall);
    }
  }

  if (!requestsExplicitVectorCompatibilityMethod && normalizedMethodName == "count" &&
      expr.args().size() == 1) {
    std::string argsPackElemType;
    if (resolveArgsPackElementTypeForExpr(expr.args().front(), params, locals, argsPackElemType)) {
      handledOut = true;
      if (hasNamedArguments(expr.argNames())) {
        return failLateUnknownTargetDiagnostic(
            "named arguments not supported for builtin calls");
      }
      if (!expr.templateArgs().empty()) {
        return failLateUnknownTargetDiagnostic(
            "count does not accept template arguments");
      }
      if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
        return failLateUnknownTargetDiagnostic(
            "count does not accept block arguments");
      }
      return validateExpr(params, locals, expr.args().front());
    }
  }

  if (!expr.isMethodCall && expr.args().size() == 2 && expr.name().find('/') == std::string::npos &&
      (collection_helpers::isGetHelperName(normalizedMethodName) ||
       collection_helpers::isRefHelperName(normalizedMethodName))) {
    const std::string samePathHelper = collection_helpers::kRootedSoaPrefix + normalizedMethodName;
    if (nameResolver_.hasVisibleDefinitionPathForCurrentImports(samePathHelper)) {
      std::function<bool(const Expr &)> isVectorOrSoaLikeReceiver = [&](const Expr &receiverExpr) {
        if (receiverExpr.kind() == Expr::Kind::Call && !receiverExpr.isBinding &&
            isSimpleCallName(receiverExpr, "location") && receiverExpr.args().size() == 1) {
          return isVectorOrSoaLikeReceiver(receiverExpr.args().front());
        }
        if (receiverExpr.kind() == Expr::Kind::Call && !receiverExpr.isBinding &&
            isSimpleCallName(receiverExpr, "dereference") && receiverExpr.args().size() == 1) {
          return isVectorOrSoaLikeReceiver(receiverExpr.args().front());
        }
        std::string collectionTypePath;
        if (nameResolver_.resolveCallCollectionTypePath(
                receiverExpr, params, locals, collectionTypePath)) {
          if (collection_helpers::isCollectionFamilyRoot(collectionTypePath, collection_helpers::CollectionFamily::Vector) ||
              collection_helpers::isCollectionFamilyRoot(collectionTypePath, collection_helpers::CollectionFamily::Soa)) {
            return true;
          }
        }
        std::string receiverTypeText;
        if (!inference_.inferQueryExprTypeText(receiverExpr, params, locals, receiverTypeText)) {
          return false;
        }
        std::string normalizedReceiverType =
            normalizeBindingTypeName(receiverTypeText);
        const std::string directCollectionType =
            nameResolver_.normalizeCollectionTypePath(normalizedReceiverType);
        if (collection_helpers::isCollectionFamilyRoot(directCollectionType, collection_helpers::CollectionFamily::Vector) ||
            collection_helpers::isCollectionFamilyRoot(directCollectionType, collection_helpers::CollectionFamily::Soa)) {
          return true;
        }
        std::string base;
        std::string argText;
        if (splitTemplateTypeName(normalizedReceiverType, base, argText) &&
            (normalizeBindingTypeName(base) == "Reference" ||
             normalizeBindingTypeName(base) == "Pointer")) {
          const std::string pointeeCollectionType =
              nameResolver_.normalizeCollectionTypePath(argText);
          return collection_helpers::isCollectionFamilyRoot(pointeeCollectionType, collection_helpers::CollectionFamily::Vector) ||
                 collection_helpers::isCollectionFamilyRoot(pointeeCollectionType, collection_helpers::CollectionFamily::Soa);
        }
        return false;
      };
      if (isVectorOrSoaLikeReceiver(expr.args().front())) {
        Expr rewrittenSoaHelperCall = expr;
        rewrittenSoaHelperCall.isMethodCall = false;
        rewrittenSoaHelperCall.mutableNamespacePrefix().clear();
        rewrittenSoaHelperCall.setName(samePathHelper);
        handledOut = true;
        return validateExpr(params, locals, rewrittenSoaHelperCall);
      }
    }
  }

  if (splitSoaFieldViewHelperPath(resolvedTarget)) {
    handledOut = true;
    return failLateUnknownTargetDiagnostic(
        soaUnavailableMethodDiagnostic(resolvedTarget));
  }

  const std::string normalizedFileMethodName =
      std::string(normalizeFileLateFallbackMethodName(expr.name()));
  if (expr.isMethodCall &&
      (normalizedFileMethodName == "write" || normalizedFileMethodName == "write_line" ||
       normalizedFileMethodName == "write_byte" || normalizedFileMethodName == "read_byte" ||
       normalizedFileMethodName == "write_bytes" || normalizedFileMethodName == "flush" ||
       normalizedFileMethodName == "close") &&
      !expr.args().empty()) {
    auto normalizedTypeLeafName = [](std::string value) {
      value = normalizeBindingTypeName(value);
      std::string base;
      std::string argText;
      if (splitTemplateTypeName(value, base, argText) && !base.empty()) {
        value = base;
      }
      if (!value.empty() && value.front() == '/') {
        value.erase(value.begin());
      }
      const size_t slash = value.find_last_of('/');
      return slash == std::string::npos ? value : value.substr(slash + 1);
    };
    std::string receiverTypeText;
    if (inference_.inferQueryExprTypeText(expr.args().front(), params, locals, receiverTypeText) &&
        normalizedTypeLeafName(receiverTypeText) == "File") {
      Expr rewrittenFileBuiltin = expr;
      rewrittenFileBuiltin.isMethodCall = false;
      rewrittenFileBuiltin.mutableNamespacePrefix().clear();
      rewrittenFileBuiltin.setName("/file/" + normalizedFileMethodName);
      handledOut = true;
      return validateExpr(params, locals, rewrittenFileBuiltin);
    }
  }

  if (!expr.isMethodCall && isResolvedKeyValueConstructorPath(resolvedTarget)) {
    handledOut = true;
    if (hasNamedArguments(expr.argNames())) {
      return failLateUnknownTargetDiagnostic(
          "named arguments not supported for builtin calls");
    }
    if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
      return failLateUnknownTargetDiagnostic(
          "block arguments require a definition target: " + resolvedTarget);
    }
    for (const Expr &arg : expr.args()) {
      if (!validateExpr(params, locals, arg)) {
        return false;
      }
    }
    return true;
  }

  if (!expr.isMethodCall) {
    std::string strippedTarget = resolvedTarget;
    if (const size_t spec = strippedTarget.find("__"); spec != std::string::npos) {
      strippedTarget.erase(spec);
    }
    if (isLegacyOrCanonicalSoaHelperPath(strippedTarget, "push") ||
        isLegacyOrCanonicalSoaHelperPath(strippedTarget, "reserve")) {
      return true;
    }
  }

  handledOut = true;
  return failLateUnknownTargetDiagnostic("unknown call target: " +
                                         nameResolver_.formatUnknownCallTarget(expr));
}

} // namespace primec::semantics
