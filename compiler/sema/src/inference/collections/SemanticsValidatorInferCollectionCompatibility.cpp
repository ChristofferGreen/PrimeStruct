#include "typecheck/NameResolver.h"
#include "primec/support/Hash.h"

#include <array>
#include <cctype>
#include <functional>
#include <memory>
#include <optional>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityHelpers.h"

namespace primec::semantics {
using namespace collectionCompatibilityHelpers;

std::string NameResolver::normalizeCollectionTypePath(const std::string &typePath) const {
  std::string normalizedType = normalizeBindingTypeName(typePath);
  std::string base;
  std::string argText;
  if (splitTemplateTypeName(normalizedType, base, argText)) {
    base = normalizeBindingTypeName(base);
    std::vector<std::string> args;
    if ((base == "Reference" || base == "Pointer") && splitTopLevelTemplateArgs(argText, args) &&
        args.size() == 1) {
      return normalizeCollectionTypePath(args.front());
    }
    if ((base == "array" || base == "vector" || base == "soa" || base == "Buffer") &&
        splitTopLevelTemplateArgs(argText, args) && args.size() == 1) {
      return "/" + base;
    }
    if (isExperimentalSoaVectorTypePath(base) && splitTopLevelTemplateArgs(argText, args) &&
        args.size() == 1) {
      return collection_helpers::kRootedSoa;
    }
    if ((isKeyValueSurfaceTypeName(base) ||
         collection_helpers::isCollectionFamilyRoot(base,
                                                    collection_helpers::CollectionFamily::Map) ||
         isCanonicalMapCollectionTypeRootLocal(base)) &&
        splitTopLevelTemplateArgs(argText, args) && args.size() == 2) {
      return collection_helpers::kRootedMap;
    }
    normalizedType = base;
  }
  if (collection_helpers::isCollectionFamilyRoot(normalizedType,
                                                 collection_helpers::CollectionFamily::Array) ||
      normalizedType == "array") {
    return collection_helpers::kRootedArray;
  }
  if (collection_helpers::isCollectionFamilyRoot(normalizedType,
                                                 collection_helpers::CollectionFamily::Vector) ||
      normalizedType == "vector" ||
      trimLeadingSlash(normalizedType) ==
          trimLeadingSlash(canonicalVectorCompatibilityPrefixOrFallback())) {
    return collection_helpers::kRootedVector;
  }
  if (normalizedType == "Vector" ||
      isLegacyExperimentalVectorCompatibilityTypePath(normalizedType) ||
      isLegacyExperimentalVectorCompatibilityTypePath("/" + normalizedType)) {
    return collection_helpers::kRootedVector;
  }
  if (normalizedType == "Buffer" || normalizedType == "std/gfx/Buffer" ||
      normalizedType == "/std/gfx/Buffer" || normalizedType == "std/gfx/experimental/Buffer" ||
      normalizedType == "/std/gfx/experimental/Buffer" ||
      normalizedType.rfind("/std/gfx/Buffer__", 0) == 0 ||
      normalizedType.rfind("std/gfx/Buffer__", 0) == 0 ||
      normalizedType.rfind("/std/gfx/experimental/Buffer__", 0) == 0 ||
      normalizedType.rfind("std/gfx/experimental/Buffer__", 0) == 0) {
    return "/Buffer";
  }
  if (collection_helpers::isCollectionFamilyRoot(normalizedType,
                                                 collection_helpers::CollectionFamily::Soa) ||
      normalizedType == "soa" || normalizedType == collection_paths::kSoaVectorTypeName ||
      normalizedType == collection_paths::memberPath(collection_paths::kSoaFolder,
                                                     collection_paths::kSoaVectorTypeName) ||
      normalizedType == collection_paths::memberPathBare(collection_paths::kSoaFolder,
                                                         collection_paths::kSoaVectorTypeName)) {
    return collection_helpers::kRootedSoa;
  }
  if (normalizedType.rfind(collection_paths::specializedTypePrefix(
                               collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName),
                           0) == 0 ||
      normalizedType.rfind(collection_paths::specializedTypePrefixBare(
                               collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName),
                           0) == 0) {
    return collection_helpers::kRootedSoa;
  }
  if (isKeyValueSurfaceTypeName(normalizedType) ||
      collection_helpers::isCollectionFamilyRoot(normalizedType,
                                                 collection_helpers::CollectionFamily::Map) ||
      isCanonicalMapCollectionTypeRootLocal(normalizedType)) {
    return collection_helpers::kRootedMap;
  }
  if (isSpecializedExperimentalKeyValueBackingPath(normalizedType)) {
    return collection_helpers::kRootedMap;
  }
  if (collection_helpers::isCollectionFamilyRoot(normalizedType,
                                                 collection_helpers::CollectionFamily::String) ||
      normalizedType == "string") {
    return collection_helpers::kRootedString;
  }
  return "";
}

bool NameResolver::hasImportedDefinitionPath(const std::string &path) const {
  std::string canonicalPath = path;
  const size_t suffix = canonicalPath.find("__");
  if (suffix != std::string::npos) {
    canonicalPath.erase(suffix);
  }
  if (canonicalPath.rfind("/File/", 0) == 0 || canonicalPath.rfind("/FileError/", 0) == 0) {
    canonicalPath.insert(0, "/std/file");
  }
  // The import spellings the loop below compares against are the same for every call.
  static const std::string vectorCompatibilityPrefix =
      canonicalVectorCompatibilityPrefixOrFallback();
  static const std::string vectorModuleRoot =
      collection_paths::moduleRoot(collection_paths::kVectorFolder);
  static const std::string vectorModuleWildcard =
      collection_paths::modulePrefix(collection_paths::kVectorFolder) + "*";
  static const std::string keyValueHelperRoot = canonicalKeyValueHelperRootPathLocal();
  std::optional<bool> vectorCompatibilityPathCache;
  const auto vectorCompatibilityPath = [&]() {
    if (!vectorCompatibilityPathCache.has_value()) {
      vectorCompatibilityPathCache = isCanonicalVectorCompatibilityPath(canonicalPath);
    }
    return *vectorCompatibilityPathCache;
  };
  auto isImportedBy = [&](const std::vector<std::string> &importPaths) {
    for (const auto &importPath : importPaths) {
      if (importPath == canonicalPath) {
        return true;
      }
      if (const auto *metadata = findStdlibSurfaceMetadataBySpelling(importPath);
          metadata != nullptr && metadata->shape != StdlibSurfaceShape::ConstructorFamily &&
          canonicalPath.size() > metadata->canonicalPath.size() &&
          canonicalPath.compare(0, metadata->canonicalPath.size(), metadata->canonicalPath) == 0 &&
          canonicalPath[metadata->canonicalPath.size()] == '/') {
        return true;
      }
      if ((importPath == vectorCompatibilityPrefix || importPath == vectorModuleRoot ||
           importPath == vectorModuleWildcard) &&
          vectorCompatibilityPath()) {
        return true;
      }
      if (importPath == keyValueHelperRoot && canonicalPath.size() > importPath.size() &&
          canonicalPath.compare(0, importPath.size(), importPath) == 0 &&
          canonicalPath[importPath.size()] == '/') {
        return true;
      }
      if (importPath.size() >= 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
        const size_t prefixSize = importPath.size() - 2;
        if (canonicalPath.size() >= prefixSize &&
            canonicalPath.compare(0, prefixSize, importPath, 0, prefixSize) == 0 &&
            (canonicalPath.size() == prefixSize || canonicalPath[prefixSize] == '/')) {
          return true;
        }
      }
    }
    return false;
  };
  // Each answer is a function of the canonical path and the import lists, which do not change while a program is
  // validated, so a path scans the imports once.
  const std::vector<std::string> *const sourceImportList = &state_.program.sourceImports;
  const std::vector<std::string> *const importList = &state_.program.imports;
  if (importedPathCacheSourceImports_ != sourceImportList ||
      importedPathCacheImports_ != importList ||
      importedPathCacheSourceImportCount_ != sourceImportList->size() ||
      importedPathCacheImportCount_ != importList->size()) {
    importedPathCache_.clear();
    importedPathCacheSourceImports_ = sourceImportList;
    importedPathCacheImports_ = importList;
    importedPathCacheSourceImportCount_ = sourceImportList->size();
    importedPathCacheImportCount_ = importList->size();
  }
  const bool inStdDefinition =
      state_.currentValidationState.context.definitionPath.rfind("/std/", 0) == 0;
  const bool consultsStdImports = !sourceImportList->empty() && inStdDefinition;
  const auto cached = importedPathCache_.find(canonicalPath);
  if (cached != importedPathCache_.end()) {
    const ImportedPathAnswer &answer = cached->second;
    if (answer.byMainImports) {
      return true;
    }
    if (!consultsStdImports) {
      return false;
    }
    if (answer.byProgramImports.has_value()) {
      return *answer.byProgramImports;
    }
    const bool imported = isImportedBy(state_.program.imports);
    importedPathCache_[canonicalPath].byProgramImports = imported;
    return imported;
  }
  const auto &importPaths = sourceImportList->empty() ? *importList : *sourceImportList;
  ImportedPathAnswer answer;
  answer.byMainImports = isImportedBy(importPaths);
  if (answer.byMainImports) {
    importedPathCache_.emplace(canonicalPath, answer);
    return true;
  }
  bool result = false;
  if (consultsStdImports) {
    answer.byProgramImports = isImportedBy(state_.program.imports);
    result = *answer.byProgramImports;
  }
  importedPathCache_.emplace(canonicalPath, answer);
  return result;
}

bool NameResolver::hasDefinitionPath(const std::string &path) const {
  // Every key of the definition map is the path of a declared definition.
  return hasDeclaredDefinitionPath(path);
}

bool NameResolver::typeHasCollectionCategoryTrait(const std::string &typeName,
                                                  const std::string &namespacePrefix,
                                                  std::string_view traitName) const {
  if (traitName != "Collection" && traitName != "KeyValue") {
    return false;
  }
  std::string normalizedType = normalizeBindingTypeName(typeName);
  if (normalizedType.empty()) {
    return false;
  }
  std::string base;
  std::string argText;
  if (splitTemplateTypeName(normalizedType, base, argText)) {
    normalizedType = normalizeBindingTypeName(base);
  }
  const std::string lookupNamespace = [&]() -> std::string {
    if (!namespacePrefix.empty()) {
      return namespacePrefix;
    }
    const std::string &definitionPath = state_.currentValidationState.context.definitionPath;
    const size_t slash = definitionPath.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      return {};
    }
    return definitionPath.substr(0, slash);
  }();
  std::string resolvedType = resolveTypePath(normalizedType, lookupNamespace);
  if (state_.structNames.count(resolvedType) == 0 && state_.defMap.count(resolvedType) == 0) {
    auto importIt = importAliases_.find(normalizedType);
    if (importIt != importAliases_.end()) {
      resolvedType = importIt->second;
    }
  }
  if (resolvedType.empty()) {
    return false;
  }
  auto defIt = state_.defMap.find(resolvedType);
  if (defIt == state_.defMap.end() || defIt->second == nullptr) {
    const size_t specializationSuffix = resolvedType.find("__");
    if (specializationSuffix != std::string::npos) {
      defIt = state_.defMap.find(resolvedType.substr(0, specializationSuffix));
    }
  }
  if (defIt == state_.defMap.end() || defIt->second == nullptr) {
    return false;
  }
  for (const auto &transform : defIt->second->transforms) {
    if (transform.name == "collection_type" && traitName == "Collection") {
      return true;
    }
    if (transform.name == "key_value_type") {
      return true;
    }
  }
  return false;
}

std::string
NameResolver::preferredExperimentalKeyValueHelperTarget(std::string_view helperName) const {
  const std::string prefix = experimentalCollectionConstructorRootLocal("map");
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return std::string(helperName);
  }
  std::string experimentalPath =
      preferredPublishedCollectionLoweringPath(helperName, metadata->id, prefix);
  if (experimentalPath.empty()) {
    return std::string(helperName);
  }
  experimentalPath.erase(0, prefix.size());
  return experimentalPath;
}

std::string NameResolver::preferredCanonicalExperimentalKeyValueHelperTarget(
    std::string_view helperName) const {
  const StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return experimentalCollectionConstructorPathLocal("map", helperName);
  }
  const std::string experimentalPath = preferredPublishedCollectionLoweringPath(
      helperName, metadata->id, experimentalCollectionConstructorRootLocal("map"));
  if (experimentalPath.empty()) {
    return experimentalCollectionConstructorPathLocal("map", helperName);
  }
  return experimentalPath;
}

std::string
NameResolver::preferredCanonicalExperimentalVectorHelperTarget(std::string_view helperName) const {
  const StdlibSurfaceMetadata *metadata = vectorHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return legacyExperimentalVectorCompatibilityPrefix() + std::string(helperName);
  }
  const std::string experimentalPath = preferredPublishedCollectionLoweringPath(
      helperName, metadata->id, legacyExperimentalVectorCompatibilityPrefix());
  if (experimentalPath.empty()) {
    return legacyExperimentalVectorCompatibilityPrefix() + std::string(helperName);
  }
  return experimentalPath;
}

std::string_view NameResolver::rootedVectorHelperPrefix() const {
  static const std::string Prefix = "/" + std::string("vector") + "/";
  return Prefix;
}

std::string_view NameResolver::unrootedVectorHelperPrefix() const {
  return rootedVectorHelperPrefix().substr(1);
}

std::string NameResolver::rootedVectorHelperPath(std::string_view helperName) const {
  return std::string(rootedVectorHelperPrefix()) + std::string(helperName);
}

bool NameResolver::isRootedVectorHelperPath(std::string_view path) const {
  return path.rfind(rootedVectorHelperPrefix(), 0) == 0;
}

bool NameResolver::isUnrootedVectorHelperPath(std::string_view path) const {
  return path.rfind(unrootedVectorHelperPrefix(), 0) == 0;
}

std::string_view NameResolver::stripRootedVectorHelperPrefix(std::string_view path) const {
  return path.substr(rootedVectorHelperPrefix().size());
}

std::string_view NameResolver::stripUnrootedVectorHelperPrefix(std::string_view path) const {
  return path.substr(unrootedVectorHelperPrefix().size());
}

std::string
NameResolver::specializedExperimentalVectorHelperTarget(std::string_view helperName,
                                                        const std::string &elemType) const {
  auto stripWhitespace = [](const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (unsigned char ch : text) {
      if (!std::isspace(ch)) {
        out.push_back(static_cast<char>(ch));
      }
    }
    return out;
  };
  const std::string currentNamespacePrefix = [&]() -> std::string {
    if (state_.currentValidationState.context.definitionPath.empty()) {
      return {};
    }
    const size_t slash = state_.currentValidationState.context.definitionPath.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      return {};
    }
    return state_.currentValidationState.context.definitionPath.substr(0, slash);
  }();
  std::function<std::string(const std::string &)> canonicalizeTypeText =
      [&](const std::string &typeText) -> std::string {
    const std::string normalizedType = normalizeBindingTypeName(typeText);
    if (normalizedType.empty()) {
      return normalizedType;
    }
    std::string base;
    std::string argText;
    if (splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(argText, args)) {
        return normalizedType;
      }
      for (std::string &arg : args) {
        arg = canonicalizeTypeText(arg);
      }
      std::string canonicalBase = normalizeBindingTypeName(base);
      if (!canonicalBase.empty() && canonicalBase.front() != '/' &&
          std::isupper(static_cast<unsigned char>(canonicalBase.front()))) {
        std::string resolved =
            resolveStructTypePath(canonicalBase, currentNamespacePrefix, state_.structNames);
        if (resolved.empty()) {
          resolved = resolveTypePath(canonicalBase, currentNamespacePrefix);
        }
        if (!resolved.empty()) {
          canonicalBase = resolved;
        }
      }
      return canonicalBase + "<" + joinTemplateArgs(args) + ">";
    }
    if (!normalizedType.empty() && normalizedType.front() != '/' &&
        std::isupper(static_cast<unsigned char>(normalizedType.front()))) {
      std::string resolved =
          resolveStructTypePath(normalizedType, currentNamespacePrefix, state_.structNames);
      if (resolved.empty()) {
        resolved = resolveTypePath(normalizedType, currentNamespacePrefix);
      }
      if (!resolved.empty()) {
        return resolved;
      }
    }
    return normalizedType;
  };

  const std::string basePath = preferredCanonicalExperimentalVectorHelperTarget(helperName);
  std::ostringstream specializedPath;
  specializedPath << basePath << "__t" << std::hex
                  << nameHash(stripWhitespace(joinTemplateArgs({canonicalizeTypeText(elemType)})));
  if (state_.defMap.count(specializedPath.str()) > 0) {
    return specializedPath.str();
  }
  const std::string canonicalElemType = canonicalizeTypeText(elemType);
  const std::string specializationPrefix = basePath + "__t";
  for (const auto &[path, params] : state_.paramsByDef) {
    if (path.rfind(specializationPrefix, 0) != 0 || params.empty()) {
      continue;
    }
    std::string candidateElemType;
    if (!extractCollectionVectorElementType(params.front().binding, candidateElemType)) {
      continue;
    }
    if (canonicalizeTypeText(candidateElemType) == canonicalElemType) {
      return path;
    }
  }
  return basePath;
}

std::string NameResolver::categoryCollectionVectorHelperTarget(std::string_view helperName,
                                                               const std::string &elemType) const {
  return specializedExperimentalVectorHelperTarget(helperName, elemType);
}

bool NameResolver::canonicalExperimentalVectorHelperPath(const std::string &resolvedPath,
                                                         std::string &canonicalPathOut,
                                                         std::string &helperNameOut) const {
  helperNameOut.clear();
  std::string normalizedPath = resolvedPath;
  if (!normalizedPath.empty() && normalizedPath.front() != '/' &&
      normalizedPath.find('/') == std::string::npos) {
    if (isVectorCompatibilityHelperName(normalizedPath)) {
      helperNameOut = normalizedPath;
    }
  } else {
    if (!normalizedPath.empty() && normalizedPath.front() != '/') {
      normalizedPath.insert(normalizedPath.begin(), '/');
    }
    resolveCanonicalVectorHelperNameFromResolvedPath(normalizedPath, helperNameOut);
  }
  if (helperNameOut.empty() || helperNameOut == "vector") {
    canonicalPathOut.clear();
    helperNameOut.clear();
    return false;
  }
  const StdlibSurfaceMetadata *metadata = vectorHelperSurfaceMetadata();
  if (metadata == nullptr) {
    canonicalPathOut.clear();
    return false;
  }
  canonicalPathOut = canonicalCollectionHelperPath(metadata->id, helperNameOut);
  return !canonicalPathOut.empty();
}

bool NameResolver::canonicalExperimentalKeyValueHelperPath(const std::string &resolvedPath,
                                                           std::string &canonicalPathOut,
                                                           std::string &helperNameOut) const {
  if (!resolveCanonicalCompatibilityKeyValueHelperNameFromResolvedPath(resolvedPath,
                                                                       helperNameOut)) {
    canonicalPathOut.clear();
    helperNameOut.clear();
    return false;
  }
  canonicalPathOut = canonicalKeyValueHelperPathLocal(helperNameOut);
  return !canonicalPathOut.empty();
}

bool NameResolver::canonicalizeExperimentalKeyValueHelperResolvedPath(
    const std::string &resolvedPath, std::string &canonicalPathOut) const {
  canonicalPathOut.clear();
  if (resolvedPath.rfind(experimentalCollectionConstructorRootLocal("map"), 0) != 0) {
    return false;
  }
  std::string helperName;
  if (!resolvePublishedKeyValueHelperResolvedPathLocal(resolvedPath, helperName)) {
    return false;
  }
  if (helperName == collection_helpers::kCountRef) {
    helperName = "count";
  } else if (helperName == collection_helpers::kContainsRef) {
    helperName = "contains";
  } else if (helperName == collection_helpers::kTryAtRef) {
    helperName = "tryAt";
  } else if (helperName == collection_helpers::kAtRef) {
    helperName = "at";
  } else if (helperName == collection_helpers::kAtUnsafeRef) {
    helperName = "at_unsafe";
  }
  canonicalPathOut = canonicalKeyValueHelperPathLocal(helperName);
  return !canonicalPathOut.empty();
}

bool NameResolver::shouldLogicalCanonicalizeDefinedExperimentalKeyValueHelperPath(
    const std::string &resolvedPath) const {
  if (resolvedPath.rfind(experimentalCollectionConstructorRootLocal("map"), 0) != 0) {
    return false;
  }
  const std::string &definitionPath = state_.currentValidationState.context.definitionPath;
  return isCanonicalKeyValueHelperResolvedPathLocal(definitionPath);
}

bool NameResolver::shouldBuiltinValidateCurrentMapWrapperHelper(std::string_view helperName) const {
  auto definitionPathContains = [&](std::string_view needle) {
    return state_.currentValidationState.context.definitionPath.find(std::string(needle)) !=
           std::string::npos;
  };
  // Wrapper validation depends on the current implementation body being visited,
  // so this stays as an explicit definition-path rule rather than a surface table.
  if (helperName == "count") {
    return definitionPathContains("/Reference/count") || definitionPathContains("/count_ref");
  }
  if (helperName == collection_helpers::kCountRef) {
    return definitionPathContains("/count_ref");
  }
  if (helperName == "contains") {
    return definitionPathContains("/Reference/contains") || definitionPathContains("/contains_ref");
  }
  if (helperName == collection_helpers::kContainsRef) {
    return definitionPathContains("/contains_ref");
  }
  if (helperName == "tryAt") {
    return definitionPathContains("/Reference/tryAt") || definitionPathContains("/tryAt_ref");
  }
  if (helperName == collection_helpers::kTryAtRef) {
    return definitionPathContains("/tryAt_ref");
  }
  if (helperName == "at") {
    return definitionPathContains("/Reference/at") || definitionPathContains("/at_ref");
  }
  if (helperName == collection_helpers::kAtRef) {
    return definitionPathContains("/at_ref");
  }
  if (helperName == "at_unsafe") {
    return definitionPathContains("/Reference/at_unsafe") ||
           definitionPathContains("/at_unsafe_ref");
  }
  if (helperName == collection_helpers::kAtUnsafeRef) {
    return definitionPathContains("/at_unsafe_ref");
  }
  if (helperName == "insert") {
    return definitionPathContains("/Reference/insert") || definitionPathContains("/insert_ref");
  }
  if (helperName == collection_helpers::kInsertRef) {
    return definitionPathContains("/insert_ref");
  }
  return false;
}

std::string NameResolver::keyValueNamespacedMethodCompatibilityPath(
    const Expr &candidate,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const BuiltinCollectionDispatchResolverAdapters &adapters) {
  if (candidate.kind() != Expr::Kind::Call || !candidate.isMethodCall || candidate.name().empty() ||
      candidate.args().empty()) {
    return "";
  }
  std::string helperName;
  if (!resolveExplicitPublishedKeyValueHelperExprMemberName(
          candidate.name(), candidate.namespacePrefix(), helperName)) {
    return "";
  }
  const BuiltinCollectionDispatchResolvers dispatchResolvers =
      makeBuiltinCollectionDispatchResolvers(params, locals, adapters);
  auto resolveAnyKeyValueTarget = [&](const Expr &target) {
    std::string keyType;
    std::string valueType;
    return dispatchResolvers.resolveMapTarget(target, keyType, valueType) ||
           dispatchResolvers.resolveKeyValueTarget(target, keyType, valueType);
  };
  const std::string removedPath = rootedKeyValueCompatibilityHelperPath(helperName);
  if (removedPath.empty()) {
    return "";
  }
  if (declaredDefinitionPathFamilyExists(removedPath)) {
    return "";
  }
  if (!resolveAnyKeyValueTarget(candidate.args().front())) {
    return "";
  }
  return removedPath;
}

} // namespace primec::semantics
