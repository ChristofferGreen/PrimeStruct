#include "typecheck/TypeCheckerStatements.h"
#include "typecheck/NameResolver.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerExprs.h"

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

// Removed-name membership delegates to the single authoritative sets in
// primec/support/CollectionSpellingClassifier.h (decision D2).
bool isRemovedKeyValueCompatibilityHelper(std::string_view helperName) {
  return classifierRemovedKeyValueCompatibilityHelper(helperName);
}

const StdlibSurfaceMetadata *keyValueHelperSurfaceMetadataForBodyArguments() {
  return keyValueHelperSurfaceMetadataLocal();
}

std::string_view resolveKeyValueHelperPathMemberName(std::string_view path) {
  const StdlibSurfaceMetadata *metadata =
      keyValueHelperSurfaceMetadataForBodyArguments();
  if (metadata == nullptr) {
    return {};
  }
  const StdlibSurfaceMetadata *resolvedMetadata =
      findStdlibSurfaceMetadataByResolvedPath(path);
  if (resolvedMetadata != nullptr && resolvedMetadata->id == metadata->id) {
    return resolveStdlibSurfaceMemberName(*metadata, path);
  }
  const std::string legacyAliasPrefix = std::string("/") + "map" + "/";
  if (path.rfind(legacyAliasPrefix, 0) != 0 ||
      path.size() <= legacyAliasPrefix.size()) {
    return {};
  }
  return resolveStdlibSurfaceMemberName(
      *metadata, path.substr(legacyAliasPrefix.size()));
}

bool isRemovedKeyValueCompatibilityHelperPath(std::string_view path) {
  return isRemovedKeyValueCompatibilityHelper(
      resolveKeyValueHelperPathMemberName(path));
}

std::string
canonicalKeyValueHelperPathForBodyArguments(std::string_view helperName) {
  const StdlibSurfaceMetadata *metadata =
      keyValueHelperSurfaceMetadataForBodyArguments();
  if (metadata == nullptr) {
    return {};
  }
  return stdlibSurfaceCanonicalHelperPath(metadata->id, helperName);
}

std::string legacyKeyValueHelperAliasPath(std::string_view helperName) {
  return std::string("/") + "map" + "/" + std::string(helperName);
}

} // namespace

bool TypeCheckerStatements::validateStatementBodyArguments(
    const std::vector<ParameterInfo> &params,
    std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &stmt,
    ReturnKind returnKind,
    const std::string &namespacePrefix,
    const std::vector<Expr> *enclosingStatements,
    size_t statementIndex,
    bool &handled) {
  handled = false;
  auto failStatementDiagnostic = [&](std::string message) -> bool {
    return diagnostics_.failExprDiagnostic(stmt, std::move(message));
  };
  if (!(stmt.hasBodyArguments || !stmt.bodyArguments().empty()) ||
      nameResolver_.isBuiltinBlockCall(stmt) || stmt.isLambda) {
    return true;
  }
  handled = true;

  std::string collectionName;
  if (state_.defMap.find(nameResolver_.resolveCalleePath(stmt)) == state_.defMap.end() &&
      getBuiltinCollectionName(stmt, collectionName)) {
    const std::string diagnosticSubject =
        collectionName == "vector" ? "collection literal" : collectionName + " literal";
    return failStatementDiagnostic(diagnosticSubject + " does not accept block arguments");
  }

  auto shouldPreserveBodyArgumentTarget = [&](const std::string &path) -> bool {
    auto helperSuffix = [](std::string_view candidate,
                           std::string_view prefix) -> std::string_view {
      const size_t prefixLen = prefix.size();
      if (candidate.rfind(prefix, 0) != 0 || candidate.size() <= prefixLen) {
        return std::string_view();
      }
      return candidate.substr(prefixLen);
    };

    std::string_view helper = helperSuffix(path, collection_helpers::kRootedArrayPrefix);
    if (helper.empty()) {
      const std::string canonicalVectorPrefix =
          canonicalVectorCompatibilityPrefixOrFallback() + "/";
      helper = helperSuffix(path, canonicalVectorPrefix);
    }
    if (!helper.empty()) {
      return classifierRemovedVectorCompatibilityHelper(helper);
    }

    return isRemovedKeyValueCompatibilityHelperPath(path);
  };

  auto normalizeBodyArgumentTarget = [&](const std::string &path) {
    if (shouldPreserveBodyArgumentTarget(path)) {
      return path;
    }
    return nameResolver_.preferVectorStdlibHelperPath(path);
  };

  auto preferredKeyValueBodyArgumentTarget = [&](const std::string &helperName) {
    const std::string canonical =
        canonicalKeyValueHelperPathForBodyArguments(helperName);
    const std::string alias = legacyKeyValueHelperAliasPath(helperName);
    if (isRemovedKeyValueCompatibilityHelper(helperName)) {
      return canonical;
    }
    if (state_.defMap.count(canonical) > 0) {
      return canonical;
    }
    if (state_.defMap.count(alias) > 0) {
      return alias;
    }
    return canonical;
  };

  auto isKeyValueReceiverExpr = [&](const Expr &target) {
    if (target.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, target.name())) {
        std::string keyType;
        std::string valueType;
        return extractKeyValueCollectionTypes(*paramBinding, keyType, valueType);
      }

      auto it = locals.find(target.name());
      if (it == locals.end()) {
        return false;
      }
      std::string keyType;
      std::string valueType;
      return extractKeyValueCollectionTypes(it->second, keyType, valueType);
    }

    if (target.kind() != Expr::Kind::Call) {
      return false;
    }

    auto defIt = state_.defMap.find(nameResolver_.resolveCalleePath(target));
    if (defIt != state_.defMap.end() && defIt->second != nullptr) {
      for (const auto &transform : defIt->second->transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        return returnsKeyValueCollectionType(transform.templateArgs.front());
      }
      return false;
    }

    std::string builtinCollectionName;
    return getBuiltinCollectionName(target, builtinCollectionName) &&
           builtinCollectionName == "map" && target.templateArgs().size() == 2;
  };

  auto resolveBodyArgumentTarget = [&](const Expr &callExpr, std::string &resolvedOut) {
    auto resolveBareKeyValueCallBodyArgumentTarget = [&](const Expr &candidate) -> bool {
      if (candidate.kind() != Expr::Kind::Call || candidate.isMethodCall ||
          candidate.name().empty()) {
        return false;
      }

      std::string normalized = candidate.name();
      if (!normalized.empty() && normalized.front() == '/') {
        normalized.erase(normalized.begin());
      }

      std::string helperName;
      if (normalized == "count") {
        helperName = "count";
      } else if (normalized == "at") {
        helperName = "at";
      } else if (normalized == "at_unsafe") {
        helperName = "at_unsafe";
      } else {
        const std::string resolvedPath = nameResolver_.resolveCalleePath(candidate);
        if (resolvedPath == "/count") {
          helperName = "count";
        } else if (resolvedPath == "/at") {
          helperName = "at";
        } else if (resolvedPath == "/at_unsafe") {
          helperName = "at_unsafe";
        } else {
          return false;
        }
      }

      if (state_.defMap.count("/" + helperName) > 0 || candidate.args().empty()) {
        return false;
      }

      if (hasNamedArguments(candidate.argNames())) {
        bool foundValues = false;
        for (size_t i = 0; i < candidate.args().size(); ++i) {
          if (i < candidate.argNames().size() && candidate.argNames()[i].has_value() &&
              *candidate.argNames()[i] == "values") {
            foundValues = true;
            if (isKeyValueReceiverExpr(candidate.args()[i])) {
              resolvedOut = preferredKeyValueBodyArgumentTarget(helperName);
              return true;
            }
            break;
          }
        }
        if (!foundValues) {
          for (size_t i = 0; i < candidate.args().size(); ++i) {
            if (isKeyValueReceiverExpr(candidate.args()[i])) {
              resolvedOut = preferredKeyValueBodyArgumentTarget(helperName);
              return true;
            }
          }
        }
      } else {
        for (size_t i = 0; i < candidate.args().size(); ++i) {
          if (isKeyValueReceiverExpr(candidate.args()[i])) {
            resolvedOut = preferredKeyValueBodyArgumentTarget(helperName);
            return true;
          }
        }
      }
      return false;
    };

    if (!callExpr.isMethodCall) {
      if (resolveBareKeyValueCallBodyArgumentTarget(callExpr)) {
        return;
      }
      resolvedOut = normalizeBodyArgumentTarget(nameResolver_.resolveCalleePath(callExpr));
      return;
    }

    if (callExpr.args().empty()) {
      resolvedOut = normalizeBodyArgumentTarget(nameResolver_.resolveCalleePath(callExpr));
      return;
    }

    const Expr &receiver = callExpr.args().front();
    std::string methodName = callExpr.name();
    const bool isExplicitMethodPath = !methodName.empty() && methodName.front() == '/';
    if (!methodName.empty() && methodName.front() == '/') {
      methodName.erase(methodName.begin());
    }

    std::string ignoredCollection;
    std::string namespacedHelper;
    if (getNamespacedCollectionHelperName(callExpr, ignoredCollection, namespacedHelper) &&
        !namespacedHelper.empty()) {
      methodName = namespacedHelper;
    }

    if (receiver.kind() == Expr::Kind::Call && !receiver.isBinding) {
      const std::string resolvedType = nameResolver_.resolveCalleePath(receiver);
      if (!resolvedType.empty() && state_.structNames.count(resolvedType) > 0) {
        resolvedOut = normalizeBodyArgumentTarget(resolvedType + "/" + methodName);
        return;
      }
      if (!isExplicitMethodPath &&
          isRemovedKeyValueCompatibilityHelper(methodName) &&
          isKeyValueReceiverExpr(receiver)) {
        resolvedOut = nameResolver_.preferredKeyValueMethodTargetForCall(
            params, locals, receiver, methodName);
        if (resolvedOut.empty()) {
          resolvedOut = preferredKeyValueBodyArgumentTarget(methodName);
        }
        return;
      }
    }

    std::string typeName;
    if (receiver.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, receiver.name())) {
        typeName = paramBinding->typeName;
      } else {
        auto it = locals.find(receiver.name());
        if (it != locals.end()) {
          typeName = it->second.typeName;
        }
      }
    }

    if (typeName.empty()) {
      typeName = nameResolver_.inferPointerLikeCallReturnType(receiver, params, locals);
    }

    if (typeName.empty()) {
      ReturnKind inferredKind = inference_.inferExprReturnKind(receiver, params, locals);
      std::string inferredTypeName;
      if (inferredKind == ReturnKind::Array) {
        inferredTypeName = inference_.inferStructReturnPath(receiver, params, locals);
        if (inferredTypeName.empty()) {
          inferredTypeName = typeNameForReturnKind(inferredKind);
        }
      } else {
        inferredTypeName = typeNameForReturnKind(inferredKind);
      }
      if (!inferredTypeName.empty()) {
        typeName = inferredTypeName;
      }
    }

    auto shouldPreferCanonicalKeyValueBodyArgumentTarget =
        [&](const std::string &candidateType) {
      if (isExplicitMethodPath) {
        return false;
      }
      if (!isRemovedKeyValueCompatibilityHelper(methodName)) {
        return false;
      }
      std::string normalized = normalizeBindingTypeName(candidateType);
      if (!normalized.empty() && normalized.front() == '/') {
        normalized.erase(normalized.begin());
      }
      return isKeyValueSurfaceTypeName(normalized);
    };

    if (typeName.empty()) {
      if (isPointerExpr(receiver, params, locals)) {
        typeName = "Pointer";
      } else if (isPointerLikeExpr(receiver, params, locals)) {
        typeName = "Reference";
      }
    }

    if (typeName == "Pointer" || typeName == "Reference") {
      if (!isExplicitMethodPath &&
          isRemovedKeyValueCompatibilityHelper(methodName) &&
          isKeyValueReceiverExpr(receiver)) {
        resolvedOut = nameResolver_.preferredKeyValueMethodTargetForCall(
            params, locals, receiver, methodName);
        if (resolvedOut.empty()) {
          resolvedOut = preferredKeyValueBodyArgumentTarget(methodName);
        }
        return;
      }
      resolvedOut = "/" + typeName + "/" + methodName;
      return;
    }

    if (typeName.empty()) {
      resolvedOut = normalizeBodyArgumentTarget(nameResolver_.resolveCalleePath(callExpr));
      return;
    }

    if (isPrimitiveBindingTypeName(typeName)) {
      resolvedOut = normalizeBodyArgumentTarget("/" + normalizeBindingTypeName(typeName) + "/" + methodName);
      return;
    }

    std::string resolvedType = resolveTypePath(typeName, receiver.namespacePrefix());
    if (state_.structNames.count(resolvedType) == 0 && state_.defMap.count(resolvedType) == 0) {
      auto importIt = nameResolver_.importAliases().find(typeName);
      if (importIt != nameResolver_.importAliases().end()) {
        resolvedType = importIt->second;
      }
    }

    if (shouldPreferCanonicalKeyValueBodyArgumentTarget(resolvedType.empty() ? typeName : resolvedType)) {
      resolvedOut =
          nameResolver_.preferredKeyValueMethodTargetForCall(params, locals, receiver, methodName);
      if (resolvedOut.empty()) {
        resolvedOut = preferredKeyValueBodyArgumentTarget(methodName);
      }
      return;
    }

    resolvedOut = normalizeBodyArgumentTarget(resolvedType + "/" + methodName);
  };

  std::string resolved;
  resolveBodyArgumentTarget(stmt, resolved);
  if (state_.defMap.count(resolved) == 0) {
    return failStatementDiagnostic("block arguments require a definition target: " + resolved);
  }

  Expr call = stmt;
  call.mutableBodyArguments().clear();
  call.hasBodyArguments = false;
  if (!exprs_.validateExpr(params, locals, call)) {
    return false;
  }

  LocalBindingScope blockScope(state_, locals);
  const std::vector<Expr> *postMergeStatements = enclosingStatements;
  const size_t postMergeStartIndex = enclosingStatements == nullptr
                                         ? 0
                                         : std::min(statementIndex + 1, enclosingStatements->size());
  BorrowEndScope borrowScope(state_.currentValidationState.borrowState,
                             state_.currentValidationState.borrowState.endedReferenceBorrows);
  for (size_t bodyIndex = 0; bodyIndex < stmt.bodyArguments().size(); ++bodyIndex) {
    const Expr &bodyExpr = stmt.bodyArguments()[bodyIndex];
    BorrowContinuationScope continuationScope(state_.currentValidationState.borrowState, &bodyExpr);
    continuationScope.push(&stmt.bodyArguments(), bodyIndex + 1);
    continuationScope.push(postMergeStatements, postMergeStartIndex);
    if (!validateStatement(params,
                           locals,
                           bodyExpr,
                           returnKind,
                           false,
                           true,
                           nullptr,
                           namespacePrefix,
                           &stmt.bodyArguments(),
                           bodyIndex)) {
      return false;
    }
    borrowChecker_.expireReferenceBorrowsForRanges(
        params,
        locals,
        state_.currentValidationState.borrowState.tailLivenessRanges,
        state_.currentValidationState.borrowState);
  }
  return true;
}

} // namespace primec::semantics
