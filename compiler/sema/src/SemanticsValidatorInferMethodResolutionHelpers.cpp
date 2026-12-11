#include "typecheck/NameResolver.h"

#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

std::string_view pathLeaf(std::string_view path) {
  const size_t slash = path.find_last_of('/');
  return slash == std::string_view::npos ? path : path.substr(slash + 1);
}

bool isRootedPath(std::string_view path) {
  return !path.empty() && path.front() == '/';
}

bool isSurfaceBasePath(const StdlibSurfaceMetadata &metadata, std::string_view path) {
  return isRootedPath(path) && pathLeaf(path) == pathLeaf(metadata.canonicalPath);
}

void appendUniqueRooted(std::vector<std::string_view> &out, std::string_view path) {
  if (!isRootedPath(path)) {
    return;
  }
  if (std::find(out.begin(), out.end(), path) == out.end()) {
    out.push_back(path);
  }
}

void appendUniquePath(std::vector<std::string> &out, std::string_view path) {
  if (std::find(out.begin(), out.end(), path) == out.end()) {
    out.emplace_back(path);
  }
}

void appendSurfaceBasePaths(std::vector<std::string_view> &out,
                            const StdlibSurfaceMetadata &metadata) {
  appendUniqueRooted(out, metadata.canonicalPath);
  for (const std::string_view spelling : metadata.importAliasSpellings) {
    if (isSurfaceBasePath(metadata, spelling)) {
      appendUniqueRooted(out, spelling);
    }
  }
  for (const std::string_view spelling : metadata.compatibilitySpellings) {
    if (isSurfaceBasePath(metadata, spelling)) {
      appendUniqueRooted(out, spelling);
    }
  }
  for (const std::string_view spelling : metadata.loweringSpellings) {
    if (isSurfaceBasePath(metadata, spelling)) {
      appendUniqueRooted(out, spelling);
    }
  }
}

void appendSurfaceHelperPaths(std::vector<std::string> &out,
                              const StdlibSurfaceMetadata &metadata,
                              std::string_view helperName) {
  std::vector<std::string_view> basePaths;
  appendSurfaceBasePaths(basePaths, metadata);
  for (const std::string_view basePath : basePaths) {
    appendUniquePath(out, std::string(basePath) + "/" + std::string(helperName));
  }
}

void appendSurfaceExactHelperFallbacks(std::vector<std::string> &out,
                                       const StdlibSurfaceMetadata &metadata,
                                       std::string_view helperName) {
  auto appendFrom = [&](std::span<const std::string_view> spellings) {
    for (const std::string_view spelling : spellings) {
      if (isRootedPath(spelling) && pathLeaf(spelling) == helperName) {
        appendUniquePath(out, spelling);
      }
    }
  };
  appendFrom(metadata.compatibilitySpellings);
  appendFrom(metadata.loweringSpellings);
}

const StdlibSurfaceMetadata *keyValueHelperSurfaceMetadataForInferMethodResolution() {
  return keyValueHelperSurfaceMetadataLocal();
}

std::string canonicalKeyValueHelperPathForInferMethodResolution(
    std::string_view helperName) {
  const StdlibSurfaceMetadata *metadata =
      keyValueHelperSurfaceMetadataForInferMethodResolution();
  if (metadata == nullptr) {
    return {};
  }
  return stdlibSurfaceCanonicalHelperPath(metadata->id, helperName);
}

std::string_view normalizeFileHelperName(std::string_view helperName) {
  if (helperName == "openRead") {
    return "open_read";
  }
  if (helperName == "openWrite") {
    return "open_write";
  }
  if (helperName == "openAppend") {
    return "open_append";
  }
  if (helperName == "readByte") {
    return "read_byte";
  }
  if (helperName == "writeLine") {
    return "write_line";
  }
  if (helperName == "writeByte") {
    return "write_byte";
  }
  if (helperName == "writeBytes") {
    return "write_bytes";
  }
  return helperName;
}

std::string_view normalizeFileErrorHelperName(std::string_view helperName) {
  if (helperName == "isEof") {
    return "is_eof";
  }
  return helperName;
}

template <typename Predicate>
std::string firstMatchingPath(const std::vector<std::string> &candidates,
                              Predicate &&predicate) {
  for (const auto &candidate : candidates) {
    if (predicate(candidate)) {
      return candidate;
    }
  }
  return {};
}

}  // namespace

std::string
NameResolver::inferMethodCollectionTypePathFromTypeText(const std::string &typeText) const {
  const std::string normalizedType = normalizeBindingTypeName(typeText);
  std::string normalizedCollectionType = normalizeCollectionTypePath(normalizedType);
  if (!normalizedCollectionType.empty()) {
    return normalizedCollectionType;
  }
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalizedType, base, argText)) {
    return {};
  }
  base = normalizeBindingTypeName(base);
  if (base == "Reference" || base == "Pointer") {
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
      return {};
    }
    return inferMethodCollectionTypePathFromTypeText(args.front());
  }
  std::vector<std::string> args;
  if (!splitTopLevelTemplateArgs(argText, args)) {
    return {};
  }
  if ((base == "array" || base == "vector" || base == "soa" || base == "Buffer") &&
      args.size() == 1) {
    return "/" + base;
  }
  if (isExperimentalSoaVectorTypePath(base) && args.size() == 1) {
    return collection_helpers::kRootedSoa;
  }
  if (isKeyValueSurfaceTypeName(base) && args.size() == 2) {
    return collection_helpers::kRootedMap;
  }
  return {};
}

std::string NameResolver::resolveMethodStructTypePath(const std::string &typeName,
                                                      const std::string &namespacePrefix) const {
  if (typeName.empty()) {
    return {};
  }
  if (typeName[0] == '/') {
    return typeName;
  }
  std::string current = namespacePrefix;
  while (true) {
    if (!current.empty()) {
      std::string scoped = current + "/" + typeName;
      if (state_.structNames.count(scoped) > 0) {
        return scoped;
      }
      if (current.size() > typeName.size()) {
        const size_t start = current.size() - typeName.size();
        if (start > 0 && current[start - 1] == '/' &&
            current.compare(start, typeName.size(), typeName) == 0 &&
            state_.structNames.count(current) > 0) {
          return current;
        }
      }
    } else {
      std::string root = "/" + typeName;
      if (state_.structNames.count(root) > 0) {
        return root;
      }
    }
    if (current.empty()) {
      break;
    }
    const size_t slash = current.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      current.clear();
    } else {
      current.erase(slash);
    }
  }
  auto importIt = importAliases_.find(typeName);
  if (importIt != importAliases_.end()) {
    return importIt->second;
  }
  return {};
}

const std::set<std::string> &NameResolver::definitionFamilyPathIndex() const {
  if (!definitionFamilyPathIndexValid_) {
    definitionFamilyPathIndex_.clear();
    // A namespace definition only groups paths: it is no name to resolve a call to.
    std::set<std::string> namespacePaths;
    for (const auto &def : state_.program.definitions) {
      if (std::any_of(def.transforms.begin(), def.transforms.end(), [](const Transform &transform) {
            return transform.name == "namespace";
          })) {
        namespacePaths.insert(def.fullPath);
      }
    }
    for (const auto &[resolvedPath, params] : state_.paramsByDef) {
      (void)params;
      if (namespacePaths.count(resolvedPath) == 0) {
        definitionFamilyPathIndex_.insert(resolvedPath);
      }
    }
    for (const auto &def : state_.program.definitions) {
      if (namespacePaths.count(def.fullPath) == 0) {
        definitionFamilyPathIndex_.insert(def.fullPath);
      }
    }
    definitionFamilyPathIndexValid_ = true;
  }
  return definitionFamilyPathIndex_;
}

namespace {

// True if `sortedPaths` contains any element starting with `prefix`. Relies
// on lexicographic ordering: every element sharing `prefix` sorts
// contiguously starting at lower_bound(prefix), so it suffices to check the
// first candidate at or after `prefix`.
bool anyIndexedPathStartsWith(const std::set<std::string> &sortedPaths,
                              const std::string &prefix) {
  const auto it = sortedPaths.lower_bound(prefix);
  return it != sortedPaths.end() && it->compare(0, prefix.size(), prefix) == 0;
}

bool matchesFamilyPathAgainstIndex(const std::set<std::string> &sortedPaths,
                                   const std::string &familyPath) {
  return sortedPaths.count(familyPath) > 0 ||
         anyIndexedPathStartsWith(sortedPaths, familyPath + "<") ||
         anyIndexedPathStartsWith(sortedPaths, familyPath + "__t") ||
         anyIndexedPathStartsWith(sortedPaths, familyPath + "__ov");
}

}  // namespace

// Shared O(log N) prefix-existence query against the same index
// hasDefinitionFamilyPath() uses, for call sites that need to replicate its
// scan-over-program_.definitions-or-paramsByDef_ pattern with their own
// exact-match/prefix-set combination instead of calling
// hasDefinitionFamilyPath() directly.
bool NameResolver::anyDefinitionFamilyPathStartsWith(const std::string &prefix) const {
  return anyIndexedPathStartsWith(definitionFamilyPathIndex(), prefix);
}

bool NameResolver::hasDefinitionFamilyPath(std::string_view path) const {
  const std::string pathText(path);
  if (state_.defMap.count(pathText) > 0 || state_.paramsByDef.count(pathText) > 0) {
    return true;
  }
  const std::string baseFamilyPath = [&]() {
    const size_t lastSlash = pathText.find_last_of('/');
    const size_t nameStart = lastSlash == std::string::npos ? 0 : lastSlash + 1;
    const size_t specializationSuffix = pathText.find("__t", nameStart);
    if (specializationSuffix == std::string::npos) {
      return pathText;
    }
    return pathText.substr(0, specializationSuffix);
  }();
  if (baseFamilyPath != pathText &&
      (state_.defMap.count(baseFamilyPath) > 0 || state_.paramsByDef.count(baseFamilyPath) > 0)) {
    return true;
  }
  const std::set<std::string> &index = definitionFamilyPathIndex();
  if (matchesFamilyPathAgainstIndex(index, pathText)) {
    return true;
  }
  if (baseFamilyPath != pathText &&
      matchesFamilyPathAgainstIndex(index, baseFamilyPath)) {
    return true;
  }
  return false;
}

std::string NameResolver::preferredFileHelperTarget(std::string_view helperName,
                                                    std::string_view currentDefinitionPath) const {
  helperName = normalizeFileHelperName(helperName);
  const std::string builtinPath = "/file/" + std::string(helperName);
  if (helperName != "write" && helperName != "write_line" && helperName != "close") {
    return builtinPath;
  }
  const StdlibSurfaceMetadata *metadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::FileHelpers);
  if (metadata == nullptr) {
    return builtinPath;
  }
  std::vector<std::string> surfacedHelperPaths;
  appendSurfaceHelperPaths(surfacedHelperPaths, *metadata, helperName);
  for (const auto &surfacedHelperPath : surfacedHelperPaths) {
    if (!currentDefinitionPath.empty() &&
        currentDefinitionPath.rfind(surfacedHelperPath, 0) == 0) {
      return builtinPath;
    }
  }
  const std::string preferred = firstMatchingPath(
      surfacedHelperPaths, [&](const std::string &candidate) {
        return hasDefinitionFamilyPath(candidate);
      });
  return preferred.empty() ? builtinPath : preferred;
}

std::string NameResolver::preferredFileErrorHelperTarget(std::string_view helperName) const {
  helperName = normalizeFileErrorHelperName(helperName);
  const StdlibSurfaceMetadata *metadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::FileErrorHelpers);
  if (metadata == nullptr) {
    return helperName == "why" ? "/file_error/why" : std::string{};
  }
  std::vector<std::string> helperPaths;
  appendSurfaceHelperPaths(helperPaths, *metadata, helperName);
  appendSurfaceExactHelperFallbacks(helperPaths, *metadata, helperName);
  const std::string preferred = firstMatchingPath(
      helperPaths, [&](const std::string &candidate) {
        return hasDefinitionFamilyPath(candidate);
      });
  if (!preferred.empty()) {
    return preferred;
  }
  const std::string importedPreferred = firstMatchingPath(
      helperPaths, [&](const std::string &candidate) {
        return hasImportedDefinitionPath(candidate);
      });
  if (!importedPreferred.empty()) {
    return importedPreferred;
  }
  return helperName == "why" ? "/file_error/why" : std::string{};
}

std::string NameResolver::preferredImageErrorHelperTarget(std::string_view helperName) const {
  if (helperName == "why") {
    if (state_.defMap.count("/std/image/ImageError/why") > 0) {
      return "/std/image/ImageError/why";
    }
    if (state_.defMap.count("/ImageError/why") > 0) {
      return "/ImageError/why";
    }
    return {};
  }
  if (helperName == "status") {
    if (state_.defMap.count("/std/image/ImageError/status") > 0) {
      return "/std/image/ImageError/status";
    }
    if (state_.defMap.count("/ImageError/status") > 0) {
      return "/ImageError/status";
    }
    if (state_.defMap.count("/std/image/imageErrorStatus") > 0) {
      return "/std/image/imageErrorStatus";
    }
    return {};
  }
  if (helperName == "result") {
    if (state_.defMap.count("/std/image/ImageError/result") > 0) {
      return "/std/image/ImageError/result";
    }
    if (state_.defMap.count("/ImageError/result") > 0) {
      return "/ImageError/result";
    }
    if (state_.defMap.count("/std/image/imageErrorResult") > 0) {
      return "/std/image/imageErrorResult";
    }
    return {};
  }
  return {};
}

std::string NameResolver::preferredContainerErrorHelperTarget(std::string_view helperName) const {
  const std::string key(helperName);
  if (const auto cached = containerErrorHelperTargetCache_.find(key);
      cached != containerErrorHelperTargetCache_.end()) {
    return cached->second;
  }
  const StdlibSurfaceMetadata *metadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::CollectionsContainerErrorHelpers);
  if (metadata == nullptr) {
    return {};
  }
  std::vector<std::string> helperPaths;
  appendSurfaceHelperPaths(helperPaths, *metadata, helperName);
  appendSurfaceExactHelperFallbacks(helperPaths, *metadata, helperName);
  std::string target = firstMatchingPath(helperPaths, [&](const std::string &candidate) {
    return hasDefinitionFamilyPath(candidate);
  });
  containerErrorHelperTargetCache_.emplace(key, target);
  return target;
}

std::string
NameResolver::preferredGfxErrorHelperTarget(std::string_view helperName,
                                            const std::string &resolvedStructPath) const {
  const StdlibSurfaceMetadata *metadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::GfxErrorHelpers);
  if (metadata == nullptr) {
    return {};
  }
  std::vector<std::string_view> basePaths;
  appendSurfaceBasePaths(basePaths, *metadata);
  auto helperForBasePath = [&](std::string_view basePath) -> std::string {
    const std::string helperPath = std::string(basePath) + "/" + std::string(helperName);
    if (hasDefinitionFamilyPath(helperPath)) {
      return helperPath;
    }
    return {};
  };
  if (!resolvedStructPath.empty()) {
    const std::string resolvedHelperPath = helperForBasePath(resolvedStructPath);
    if (!resolvedHelperPath.empty()) {
      return resolvedHelperPath;
    }
    if (std::find(basePaths.begin(), basePaths.end(), std::string_view(resolvedStructPath)) !=
        basePaths.end()) {
      return {};
    }
  }
  const std::string canonicalHelperPath = helperForBasePath(metadata->canonicalPath);
  std::string experimentalHelperPath;
  std::string rootedAliasHelperPath;
  for (const std::string_view basePath : basePaths) {
    if (basePath == metadata->canonicalPath) {
      continue;
    }
    const std::string candidate = helperForBasePath(basePath);
    if (candidate.empty()) {
      continue;
    }
    if (basePath.rfind("/std/gfx/experimental/", 0) == 0) {
      experimentalHelperPath = candidate;
      continue;
    }
    if (basePath == "/GfxError") {
      rootedAliasHelperPath = candidate;
    }
  }
  if (!canonicalHelperPath.empty() && experimentalHelperPath.empty()) {
    return canonicalHelperPath;
  }
  if (canonicalHelperPath.empty() && !experimentalHelperPath.empty()) {
    return experimentalHelperPath;
  }
  if (canonicalHelperPath.empty() && experimentalHelperPath.empty() &&
      !rootedAliasHelperPath.empty()) {
    return rootedAliasHelperPath;
  }
  std::vector<std::string> helperPaths;
  appendSurfaceExactHelperFallbacks(helperPaths, *metadata, helperName);
  return firstMatchingPath(helperPaths, [&](const std::string &candidate) {
    return hasDefinitionFamilyPath(candidate);
  });
}

std::string NameResolver::preferredKeyValueMethodTargetForCall(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &receiverExpr,
    const std::string &helperName) {
  auto bindingTypeText = [](const BindingInfo &binding) {
    if (binding.typeTemplateArg.empty()) {
      return binding.typeName;
    }
    return binding.typeName + "<" + binding.typeTemplateArg + ">";
  };
  auto isWrappedKeyValueTypeText = [](const std::string &typeText) {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(normalizeBindingTypeName(typeText), base,
                               argText)) {
      return false;
    }
    base = normalizeBindingTypeName(base);
    if (base != "Reference" && base != "Pointer") {
      return false;
    }
    std::vector<std::string> args;
    if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
      return false;
    }
    std::string keyType;
    std::string valueType;
    return extractKeyValueCollectionTypesFromTypeText(args.front(), keyType, valueType);
  };
  auto isWrappedKeyValueBinding = [&](const BindingInfo &binding) {
    return isWrappedKeyValueTypeText(bindingTypeText(binding));
  };
  auto isWrappedArgsPackAccess = [&](const Expr &candidate) {
    if (candidate.kind() != Expr::Kind::Call || candidate.isBinding ||
        candidate.args().size() != 2) {
      return false;
    }
    std::string accessName;
    if (!getBuiltinArrayAccessName(candidate, accessName)) {
      return false;
    }
    const Expr *accessReceiver = resolveBuiltinAccessReceiverExpr(candidate);
    if (accessReceiver == nullptr || accessReceiver->kind() != Expr::Kind::Name) {
      return false;
    }
    std::string elemType;
    if (const BindingInfo *paramBinding = findParamBinding(params, accessReceiver->name())) {
      return getArgsPackElementType(*paramBinding, elemType) &&
             isWrappedKeyValueTypeText(elemType);
    }
    auto localIt = locals.find(accessReceiver->name());
    return localIt != locals.end() &&
           getArgsPackElementType(localIt->second, elemType) &&
           isWrappedKeyValueTypeText(elemType);
  };
  auto isWrappedKeyValueReceiver = [&](const Expr &candidate) {
    if (candidate.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, candidate.name())) {
        return isWrappedKeyValueBinding(*paramBinding);
      }
      auto localIt = locals.find(candidate.name());
      return localIt != locals.end() && isWrappedKeyValueBinding(localIt->second);
    }
    if (isWrappedArgsPackAccess(candidate)) {
      return true;
    }
    const std::string previousError = diagnostics_.error();
    diagnostics_.error().clear();
    std::string inferredTypeText;
    const bool inferred = host_.inferQueryExprTypeText(candidate, params, locals, inferredTypeText);
    diagnostics_.error().clear();
    diagnostics_.error() = previousError;
    return inferred && isWrappedKeyValueTypeText(inferredTypeText);
  };
  auto borrowedHelperNameForReceiver = [&](std::string selectedHelperName) {
    if (!isWrappedKeyValueReceiver(receiverExpr)) {
      return selectedHelperName;
    }
    if (selectedHelperName == "count") {
      return std::string(collection_helpers::kCountRef);
    }
    if (selectedHelperName == "contains") {
      return std::string(collection_helpers::kContainsRef);
    }
    if (selectedHelperName == "tryAt") {
      return std::string(collection_helpers::kTryAtRef);
    }
    if (selectedHelperName == "at") {
      return std::string(collection_helpers::kAtRef);
    }
    if (selectedHelperName == "at_unsafe") {
      return std::string(collection_helpers::kAtUnsafeRef);
    }
    if (selectedHelperName == "insert") {
      return std::string(collection_helpers::kInsertRef);
    }
    return selectedHelperName;
  };
  const std::string selectedHelperName = borrowedHelperNameForReceiver(helperName);
  std::string keyType;
  std::string valueType;
  const std::string canonical =
      canonicalKeyValueHelperPathForInferMethodResolution(selectedHelperName);
  if (resolveInferExperimentalKeyValueTarget(params, locals, receiverExpr, keyType, valueType)) {
    if (!canonical.empty() &&
        (hasDefinitionPath(canonical) || hasImportedDefinitionPath(canonical))) {
      return canonical;
    }
    return preferredCanonicalExperimentalKeyValueHelperTarget(selectedHelperName);
  }
  if (!canonical.empty() &&
      (hasDefinitionPath(canonical) || hasImportedDefinitionPath(canonical))) {
    return canonical;
  }
  if (!canonical.empty()) {
    return canonical;
  }
  return preferredCanonicalExperimentalKeyValueHelperTarget(selectedHelperName);
}

std::string NameResolver::preferredBufferMethodTargetForCall(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &receiverExpr,
    const std::string &helperName) {
  auto helperForBasePath = [&](std::string_view basePath) -> std::string {
    const std::string helperPath = std::string(basePath) + "/" + helperName;
    if (state_.defMap.count(helperPath) > 0) {
      return helperPath;
    }
    return {};
  };
  auto resolveBufferStructPath = [&](const Expr &candidate) -> std::string {
    std::string candidateTypeText;
    if (candidate.kind() == Expr::Kind::Name) {
      if (const BindingInfo *paramBinding = findParamBinding(params, candidate.name())) {
        candidateTypeText = paramBinding->typeName;
      } else {
        auto localIt = locals.find(candidate.name());
        if (localIt != locals.end()) {
          candidateTypeText = localIt->second.typeName;
        }
      }
    }
    if (candidateTypeText.empty() &&
        host_.inferQueryExprTypeText(candidate, params, locals, candidateTypeText) &&
        !candidateTypeText.empty()) {
      candidateTypeText = normalizeBindingTypeName(candidateTypeText);
    }
    if (candidateTypeText.empty()) {
      return {};
    }
    return resolveMethodStructTypePath(normalizeBindingTypeName(candidateTypeText),
                                       candidate.namespacePrefix());
  };
  const StdlibSurfaceMetadata *metadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::GfxBufferHelpers);
  if (metadata == nullptr) {
    return {};
  }
  auto isGfxBufferSurfaceBasePath = [&](std::string_view path) {
    const StdlibSurfaceMetadata *pathMetadata =
        findStdlibSurfaceMetadataByResolvedPath(path);
    return pathMetadata != nullptr && pathMetadata->id == metadata->id &&
           isSurfaceBasePath(*metadata, path);
  };
  const std::string resolvedStructPath = resolveBufferStructPath(receiverExpr);
  if (isGfxBufferSurfaceBasePath(resolvedStructPath)) {
    return helperForBasePath(resolvedStructPath);
  }
  const std::string canonicalHelperPath = helperForBasePath(metadata->canonicalPath);
  std::string compatibilityHelperPath;
  for (const std::string_view spelling : metadata->compatibilitySpellings) {
    if (!isSurfaceBasePath(*metadata, spelling)) {
      continue;
    }
    if (std::string candidate = helperForBasePath(spelling); !candidate.empty()) {
      compatibilityHelperPath = candidate;
      break;
    }
  }
  if (!canonicalHelperPath.empty() && compatibilityHelperPath.empty()) {
    return canonicalHelperPath;
  }
  if (canonicalHelperPath.empty() && !compatibilityHelperPath.empty()) {
    return compatibilityHelperPath;
  }
  return {};
}

} // namespace primec::semantics
