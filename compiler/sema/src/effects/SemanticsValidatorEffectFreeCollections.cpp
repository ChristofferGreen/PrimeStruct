#include "typecheck/TypeCheckerInference.h"
#include "typecheck/NameResolver.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/CollectionHelperNames.h"

#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

std::string unrootedCanonicalKeyValueHelperPrefixLocal() {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return "";
  }
  std::string prefix(metadata->canonicalPath);
  if (!prefix.empty() && prefix.front() == '/') {
    prefix.erase(prefix.begin());
  }
  return prefix + "/";
}

} // namespace

std::string
TypeCheckerInference::normalizeEffectFreeCollectionMethodName(const std::string &receiverPath,
                                                              std::string methodName) const {
  if (!methodName.empty() && methodName.front() == '/') {
    methodName.erase(methodName.begin());
  }
  if (collection_helpers::isCollectionFamilyRoot(receiverPath, collection_helpers::CollectionFamily::Vector) || collection_helpers::isCollectionFamilyRoot(receiverPath, collection_helpers::CollectionFamily::Array)) {
    const std::string arrayPrefix = "array/";
    const std::string stdVectorPrefix =
        unrootedCanonicalVectorCompatibilityPrefixOrFallback() + "/";
    if (nameResolver_.isUnrootedVectorHelperPath(methodName)) {
      return methodName.substr(nameResolver_.unrootedVectorHelperPrefix().size());
    }
    if (methodName.rfind(arrayPrefix, 0) == 0) {
      return methodName.substr(arrayPrefix.size());
    }
    if (methodName.rfind(stdVectorPrefix, 0) == 0) {
      return methodName.substr(stdVectorPrefix.size());
    }
  }
  if (collection_helpers::isCollectionFamilyRoot(receiverPath, collection_helpers::CollectionFamily::Map)) {
    const std::string stdKeyValueHelperPrefix =
        unrootedCanonicalKeyValueHelperPrefixLocal();
    if (!stdKeyValueHelperPrefix.empty() &&
        methodName.rfind(stdKeyValueHelperPrefix, 0) == 0) {
      return methodName.substr(stdKeyValueHelperPrefix.size());
    }
  }
  return methodName;
}

std::vector<std::string> TypeCheckerInference::effectFreeMethodPathCandidatesForReceiver(
    const std::string &receiverPath, const std::string &methodName) const {
  if (collection_helpers::isCollectionFamilyRoot(receiverPath, collection_helpers::CollectionFamily::Vector)) {
    if (methodName == "count") {
      return {canonicalVectorCompatibilityHelperPathOrFallback(methodName)};
    }
    return {canonicalVectorCompatibilityHelperPathOrFallback(methodName),
            collection_helpers::kRootedArrayPrefix + methodName};
  }
  if (collection_helpers::isCollectionFamilyRoot(receiverPath, collection_helpers::CollectionFamily::Array)) {
    if (methodName == "count") {
      return {collection_helpers::kRootedArrayPrefix + methodName};
    }
    return {collection_helpers::kRootedArrayPrefix + methodName,
            canonicalVectorCompatibilityHelperPathOrFallback(methodName)};
  }
  if (collection_helpers::isCollectionFamilyRoot(receiverPath, collection_helpers::CollectionFamily::Map)) {
    return {canonicalKeyValueHelperPathLocal(methodName)};
  }
  return {receiverPath + "/" + methodName};
}

std::string
TypeCheckerInference::preferEffectFreeCollectionHelperPath(const std::string &path) const {
  auto allowsArrayVectorCompatibilitySuffix = [](const std::string &suffix) {
    return suffix != "count" && suffix != "capacity" && suffix != "at" && suffix != "at_unsafe" &&
           suffix != "push" && suffix != "pop" && suffix != "reserve" && suffix != "clear" &&
           suffix != "remove_at" && suffix != "remove_swap";
  };
  std::string preferred = path;
  if (collection_helpers::isRootedArrayPath(preferred) && state_.defMap.count(preferred) == 0) {
    const std::string suffix = preferred.substr(std::string(collection_helpers::kRootedArrayPrefix).size());
    if (allowsArrayVectorCompatibilitySuffix(suffix)) {
      const std::string stdlibAlias =
          canonicalVectorCompatibilityHelperPathOrFallback(suffix);
      if (state_.defMap.count(stdlibAlias) > 0) {
        return stdlibAlias;
      }
    }
  }
  return preferred;
}

std::vector<std::string>
TypeCheckerInference::effectFreeCollectionHelperPathCandidates(const std::string &path) const {
  auto allowsArrayVectorCompatibilitySuffix = [](const std::string &suffix) {
    return suffix != "count" && suffix != "capacity" && suffix != "at" && suffix != "at_unsafe" &&
           suffix != "push" && suffix != "pop" && suffix != "reserve" && suffix != "clear" &&
           suffix != "remove_at" && suffix != "remove_swap";
  };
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

  std::string normalizedPath = path;
  if (!normalizedPath.empty() && normalizedPath.front() != '/') {
    const std::string stdKeyValueHelperPrefix =
        unrootedCanonicalKeyValueHelperPrefixLocal();
    if (normalizedPath.rfind("array/", 0) == 0 ||
        nameResolver_.isUnrootedVectorHelperPath(normalizedPath) ||
        isUnrootedCanonicalVectorCompatibilityPath(normalizedPath) ||
        (!stdKeyValueHelperPrefix.empty() &&
         normalizedPath.rfind(stdKeyValueHelperPrefix, 0) == 0)) {
      normalizedPath.insert(normalizedPath.begin(), '/');
    }
  }

  appendUnique(path);
  appendUnique(normalizedPath);
  if (collection_helpers::isRootedArrayPath(normalizedPath)) {
    const std::string suffix = normalizedPath.substr(std::string(collection_helpers::kRootedArrayPrefix).size());
    if (allowsArrayVectorCompatibilitySuffix(suffix)) {
      appendUnique(canonicalVectorCompatibilityHelperPathOrFallback(suffix));
    }
  }
  return candidates;
}

std::string
TypeCheckerInference::effectFreeCollectionPathFromType(const std::string &typeName,
                                                       const std::string &typeTemplateArg) const {
  if (typeName == "string") {
    return collection_helpers::kRootedString;
  }
  if ((typeName == "array" || typeName == "vector" || typeName == "soa") && !typeTemplateArg.empty()) {
    return "/" + typeName;
  }
  if (isKeyValueSurfaceTypeName(typeName) && !typeTemplateArg.empty()) {
    return collection_helpers::kRootedMap;
  }
  std::string base;
  std::string argsText;
  if (!splitTemplateTypeName(typeName, base, argsText)) {
    return "";
  }
  std::vector<std::string> args;
  if (!splitTopLevelTemplateArgs(argsText, args)) {
    return "";
  }
  if ((base == "array" || base == "vector" || base == "soa") && args.size() == 1) {
    return "/" + base;
  }
  if (isKeyValueSurfaceTypeName(base) && args.size() == 2) {
    return collection_helpers::kRootedMap;
  }
  if ((base == "Reference" || base == "Pointer") && args.size() == 1) {
    return effectFreeCollectionPathFromType(normalizeBindingTypeName(args.front()), "");
  }
  return "";
}

std::string
TypeCheckerInference::effectFreeCollectionPathFromBinding(const BindingInfo &binding) const {
  if ((binding.typeName == "Reference" || binding.typeName == "Pointer") && !binding.typeTemplateArg.empty()) {
    return effectFreeCollectionPathFromType(normalizeBindingTypeName(binding.typeTemplateArg), "");
  }
  return effectFreeCollectionPathFromType(normalizeBindingTypeName(binding.typeName), binding.typeTemplateArg);
}

std::string TypeCheckerInference::effectFreeCollectionPathFromCallExpr(const Expr &callExpr) const {
  if (callExpr.kind() != Expr::Kind::Call || callExpr.isMethodCall) {
    return "";
  }
  std::string builtinCollection;
  if (getBuiltinCollectionName(callExpr, builtinCollection)) {
    if (builtinCollection == "string") {
      return collection_helpers::kRootedString;
    }
    if ((builtinCollection == "array" || builtinCollection == "vector" ||
         builtinCollection == "soa") &&
        callExpr.templateArgs().size() == 1) {
      return "/" + builtinCollection;
    }
    if (builtinCollection == "map" && callExpr.templateArgs().size() == 2) {
      return collection_helpers::kRootedMap;
    }
  }

  auto resolvedCandidates =
      effectFreeCollectionHelperPathCandidates(nameResolver_.resolveCalleePath(callExpr));
  if (resolvedCandidates.empty()) {
    resolvedCandidates.push_back(nameResolver_.resolveCalleePath(callExpr));
  }
  for (const auto &candidate : resolvedCandidates) {
    auto defIt = state_.defMap.find(candidate);
    if (defIt == state_.defMap.end() || !defIt->second) {
      continue;
    }
    for (const auto &transform : defIt->second->transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      const std::string collectionPath =
          effectFreeCollectionPathFromType(normalizeBindingTypeName(transform.templateArgs.front()), "");
      if (!collectionPath.empty()) {
        return collectionPath;
      }
    }
  }
  return "";
}

std::string
TypeCheckerInference::resolveEffectFreeBareMapCallPath(const Expr &callExpr,
                                                       const EffectFreeContext &ctx) const {
  if (callExpr.isMethodCall || callExpr.args().empty()) {
    return "";
  }
  std::string helperName;
  std::string normalizedName = callExpr.name();
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  if (normalizedName == "count") {
    helperName = "count";
  } else if (normalizedName == "at") {
    helperName = "at";
  } else if (normalizedName == "at_unsafe") {
    helperName = "at_unsafe";
  } else {
    const std::string resolved = nameResolver_.resolveCalleePath(callExpr);
    if (resolved == "/count") {
      helperName = "count";
    } else if (resolved == "/at") {
      helperName = "at";
    } else if (resolved == "/at_unsafe") {
      helperName = "at_unsafe";
    } else {
      return "";
    }
  }
  if (state_.defMap.count("/" + helperName) > 0) {
    return "";
  }
  auto tryResolveReceiverIndex = [&](size_t index) -> bool {
    if (index >= callExpr.args().size()) {
      return false;
    }
    const Expr &receiver = callExpr.args()[index];
    if (receiver.kind() == Expr::Kind::Name) {
      auto it = ctx.locals.find(receiver.name());
      if (it != ctx.locals.end() && collection_helpers::isCollectionFamilyRoot(effectFreeCollectionPathFromBinding(it->second), collection_helpers::CollectionFamily::Map)) {
        return true;
      }
    }
    return collection_helpers::isCollectionFamilyRoot(effectFreeCollectionPathFromCallExpr(receiver), collection_helpers::CollectionFamily::Map);
  };
  if (hasNamedArguments(callExpr.argNames())) {
    bool foundValues = false;
    for (size_t i = 0; i < callExpr.args().size(); ++i) {
      if (i < callExpr.argNames().size() && callExpr.argNames()[i].has_value() &&
          *callExpr.argNames()[i] == "values") {
        foundValues = true;
        if (tryResolveReceiverIndex(i)) {
          return canonicalKeyValueHelperPathLocal(helperName);
        }
        break;
      }
    }
    if (!foundValues) {
      for (size_t i = 0; i < callExpr.args().size(); ++i) {
        if (tryResolveReceiverIndex(i)) {
          return canonicalKeyValueHelperPathLocal(helperName);
        }
      }
    }
  } else {
    for (size_t i = 0; i < callExpr.args().size(); ++i) {
      if (tryResolveReceiverIndex(i)) {
        return canonicalKeyValueHelperPathLocal(helperName);
      }
    }
  }
  return "";
}

} // namespace primec::semantics
