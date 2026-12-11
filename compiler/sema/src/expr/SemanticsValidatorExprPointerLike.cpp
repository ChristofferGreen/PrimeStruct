#include "typecheck/NameResolver.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <string>
#include <vector>

namespace primec::semantics {
namespace {

bool allowsArrayVectorCompatibilitySuffix(const std::string &suffix) {
  return suffix != "count" && suffix != "capacity" && suffix != "at" && suffix != "at_unsafe" &&
         suffix != "push" && suffix != "pop" && suffix != "reserve" && suffix != "clear" &&
         suffix != "remove_at" && suffix != "remove_swap";
}

std::string unrootedCanonicalKeyValueHelperPrefix() {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return "";
  }
  std::string prefix(metadata->canonicalPath);
  if (!prefix.empty() && prefix.front() == '/') {
    prefix.erase(prefix.begin());
  }
  if (!prefix.empty()) {
    prefix += "/";
  }
  return prefix;
}

std::string unrootedKeyValueImportAliasHelperPrefix() {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return "";
  }
  for (std::string_view alias : metadata->importAliasSpellings) {
    std::string prefix(alias);
    if (!prefix.empty() && prefix.front() == '/') {
      prefix.erase(prefix.begin());
    }
    if (!prefix.empty() && prefix.find('/') == std::string::npos) {
      prefix += "/";
      return prefix;
    }
  }
  return "";
}

std::vector<std::string> pointerLikeCallPathCandidates(const std::string &path) {
  std::vector<std::string> candidates;
  auto appendUnique = [&](const std::string &candidate) {
    if (candidate.empty()) {
      return;
    }
    for (const auto &existing : candidates) {
      if (existing == candidate) {
        return;
      }
    }
    candidates.push_back(candidate);
  };
  auto canonicalizePath = [](const std::string &candidate) {
    const size_t instantiationPos = candidate.find("__t");
    if (instantiationPos == std::string::npos) {
      return candidate;
    }
    return candidate.substr(0, instantiationPos);
  };

  const std::string canonicalPath = canonicalizePath(path);
  appendUnique(path);
  appendUnique(canonicalPath);
  if (collection_helpers::isRootedArrayPath(canonicalPath)) {
    const std::string suffix = canonicalPath.substr(std::string(collection_helpers::kRootedArrayPrefix).size());
    if (allowsArrayVectorCompatibilitySuffix(suffix)) {
      appendUnique(canonicalVectorCompatibilityHelperPathOrFallback(suffix));
    }
  }

  return candidates;
}

} // namespace

std::string NameResolver::normalizeCollectionMethodName(const std::string &methodName) const {
  std::string normalized = methodName;
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  const std::string arrayPrefix = "array/";
  const std::string keyValueAliasPrefix =
      unrootedKeyValueImportAliasHelperPrefix();
  const std::string canonicalKeyValuePrefix =
      unrootedCanonicalKeyValueHelperPrefix();
  if (isUnrootedVectorHelperPath(normalized)) {
    normalized = normalized.substr(unrootedVectorHelperPrefix().size());
  } else if (normalized.rfind(arrayPrefix, 0) == 0) {
    normalized = normalized.substr(arrayPrefix.size());
  } else if (isUnrootedCanonicalVectorCompatibilityPath(normalized)) {
    normalized =
        std::string(stripUnrootedCanonicalVectorCompatibilityPrefix(normalized));
  } else if (!keyValueAliasPrefix.empty() &&
             normalized.rfind(keyValueAliasPrefix, 0) == 0) {
    normalized = normalized.substr(keyValueAliasPrefix.size());
  } else if (!canonicalKeyValuePrefix.empty() &&
             normalized.rfind(canonicalKeyValuePrefix, 0) == 0) {
    normalized = normalized.substr(canonicalKeyValuePrefix.size());
  }
  return normalized;
}

std::string NameResolver::inferPointerLikeCallReturnType(
    const Expr &receiverExpr,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals) const {
  (void)params;
  (void)locals;
  if (receiverExpr.kind() != Expr::Kind::Call || receiverExpr.isBinding ||
      receiverExpr.isMethodCall) {
    return "";
  }

  std::vector<std::string> candidatePaths;
  auto appendCandidatePaths = [&](const std::string &path) {
    for (const auto &candidate : pointerLikeCallPathCandidates(path)) {
      bool seen = false;
      for (const auto &existing : candidatePaths) {
        if (existing == candidate) {
          seen = true;
          break;
        }
      }
      if (!seen) {
        candidatePaths.push_back(candidate);
      }
    }
  };

  appendCandidatePaths(resolveCalleePath(receiverExpr));
  std::string rawPath = receiverExpr.name();
  if (!receiverExpr.namespacePrefix().empty()) {
    rawPath = receiverExpr.namespacePrefix() + "/" + receiverExpr.name();
  }
  if (!rawPath.empty() && rawPath.front() != '/') {
    rawPath.insert(rawPath.begin(), '/');
  }
  appendCandidatePaths(rawPath);

  for (const auto &callPath : candidatePaths) {
    auto defIt = state_.defMap.find(callPath);
    if (defIt == state_.defMap.end() || defIt->second == nullptr) {
      continue;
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
      if (base == "Pointer") {
        return "Pointer";
      }
      if (base == "Reference") {
        return "Reference";
      }
    }
  }

  return "";
}

bool NameResolver::resolvePointerLikeMethodTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &receiverExpr,
    const std::string &methodName,
    std::string &resolvedOut) {
  std::string typeName;
  if (receiverExpr.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, receiverExpr.name())) {
      typeName = paramBinding->typeName;
    } else {
      auto it = locals.find(receiverExpr.name());
      if (it != locals.end()) {
        typeName = it->second.typeName;
      }
    }
  }
  if (typeName.empty()) {
    typeName = inferPointerLikeCallReturnType(receiverExpr, params, locals);
  }
  if (typeName.empty()) {
    ReturnKind inferredKind = host_.inferExprReturnKind(receiverExpr, params, locals);
    std::string inferred = typeNameForReturnKind(inferredKind);
    if (!inferred.empty()) {
      typeName = inferred;
    }
  }
  if (typeName.empty()) {
    if (isPointerExpr(receiverExpr, params, locals)) {
      typeName = "Pointer";
    } else if (isPointerLikeExpr(receiverExpr, params, locals)) {
      typeName = "Reference";
    }
  }
  if (typeName != "Pointer" && typeName != "Reference") {
    return false;
  }
  resolvedOut = "/" + typeName + "/" + normalizeCollectionMethodName(methodName);
  return true;
}

} // namespace primec::semantics
