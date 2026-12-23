#pragma once

#include "primec/support/StdlibSurfaceRegistry.h"

#include <array>
#include <string>
#include <string_view>
#include <utility>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

inline std::string stripCollectionConstructorSuffixes(std::string resolvedPath) {
  const size_t specializationSuffix = resolvedPath.find("__t");
  if (specializationSuffix != std::string::npos) {
    resolvedPath.erase(specializationSuffix);
  }
  const size_t overloadSuffix = resolvedPath.find("__ov");
  if (overloadSuffix != std::string::npos) {
    resolvedPath.erase(overloadSuffix);
  }
  return resolvedPath;
}

inline std::string stripKeyValueConstructorSuffixes(std::string resolvedPath) {
  return stripCollectionConstructorSuffixes(std::move(resolvedPath));
}

inline std::string experimentalCollectionConstructorRootLocal(std::string_view collectionName) {
  return primec::collection_paths::modulePrefix(
      primec::collection_paths::experimentalFolder(collectionName));
}

inline std::string experimentalCollectionConstructorPathLocal(std::string_view collectionName,
                                                              std::string_view memberName) {
  return experimentalCollectionConstructorRootLocal(collectionName) + std::string(memberName);
}

inline bool isExperimentalCollectionConstructorPathLocal(const std::string &path,
                                                         std::string_view collectionName,
                                                         std::string_view memberName) {
  const std::string expected =
      experimentalCollectionConstructorPathLocal(collectionName, memberName);
  return path == expected || path.rfind(expected + "__", 0) == 0;
}

inline std::string experimentalKeyValueConstructorMemberPathLocal(std::string_view memberName) {
  return experimentalCollectionConstructorPathLocal("map", memberName);
}

inline bool isExperimentalKeyValueConstructorMemberPathLocal(const std::string &path,
                                                             std::string_view memberName) {
  const std::string expected = experimentalKeyValueConstructorMemberPathLocal(memberName);
  return path == expected || path.rfind(expected + "__", 0) == 0;
}

inline bool isExperimentalCollectionBackingTypeName(std::string_view collectionName,
                                                    std::string_view backingTypeName,
                                                    std::string_view typeName) {
  // A bare `Map` or `Entry` spelling is an ordinary struct name (the public
  // canonical stdlib map wrapper or a user struct, which a template
  // instance names with its bare name), never the builtin key/value backing
  // identity; only the backing path names it.
  std::string expected = experimentalCollectionConstructorRootLocal(collectionName);
  if (!expected.empty() && expected.front() == '/') {
    expected.erase(expected.begin());
  }
  expected += std::string(backingTypeName);
  const std::string specializedExpected = expected + "__";
  return typeName == expected || typeName.rfind(specializedExpected, 0) == 0;
}

inline bool isExperimentalKeyValueEntryBackingTypeName(std::string_view typeName) {
  std::string normalized(typeName);
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return isExperimentalCollectionBackingTypeName("map", "Entry", normalized);
}

inline std::string experimentalKeyValueBackingLeafName(std::string typeName) {
  if (!typeName.empty() && typeName.front() == '/') {
    typeName.erase(typeName.begin());
  }
  const size_t leafStart = typeName.find_last_of('/');
  return leafStart == std::string::npos ? typeName : typeName.substr(leafStart + 1);
}

inline bool isUnspecializedExperimentalKeyValueBackingTypeName(std::string_view typeName) {
  std::string normalized(typeName);
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return experimentalKeyValueBackingLeafName(normalized) == "Map" &&
         isExperimentalCollectionBackingTypeName("map", "Map", normalized);
}

inline bool isQualifiedExperimentalKeyValueBackingTypeName(std::string_view typeName) {
  std::string normalized(typeName);
  if (!normalized.empty() && normalized.front() == '/') {
    normalized.erase(normalized.begin());
  }
  return experimentalKeyValueBackingLeafName(normalized) != "Map" &&
         isExperimentalCollectionBackingTypeName("map", "Map", normalized);
}

inline const primec::StdlibSurfaceMetadata *
collectionSurfaceMetadataByCanonicalPathLocal(std::string_view canonicalPath,
                                              primec::StdlibSurfaceShape expectedShape) {
  const primec::StdlibSurfaceMetadata *metadata =
      primec::findStdlibSurfaceMetadataByCanonicalPath(canonicalPath);
  if (metadata == nullptr || metadata->domain != primec::StdlibSurfaceDomain::Collections ||
      metadata->shape != expectedShape) {
    return nullptr;
  }
  return metadata;
}

inline const primec::StdlibSurfaceMetadata *
collectionHelperSurfaceMetadataLocal(std::string_view canonicalPath) {
  return collectionSurfaceMetadataByCanonicalPathLocal(canonicalPath,
                                                       primec::StdlibSurfaceShape::HelperFamily);
}

inline const primec::StdlibSurfaceMetadata *
collectionConstructorSurfaceMetadataLocal(std::string_view canonicalPath) {
  return collectionSurfaceMetadataByCanonicalPathLocal(
      canonicalPath, primec::StdlibSurfaceShape::ConstructorFamily);
}

inline const primec::StdlibSurfaceMetadata *vectorHelperSurfaceMetadataLocal() {
  return collectionHelperSurfaceMetadataLocal(primec::collection_helpers::kCanonicalVector);
}

inline const primec::StdlibSurfaceMetadata *vectorConstructorSurfaceMetadataLocal() {
  return collectionConstructorSurfaceMetadataLocal(
      primec::collection_helpers::kCanonicalVectorVector);
}

inline const primec::StdlibSurfaceMetadata *keyValueHelperSurfaceMetadataLocal() {
  return collectionHelperSurfaceMetadataLocal(primec::collection_helpers::kCanonicalMap);
}

inline std::string keyValueBackingTypePathLocal() {
  const primec::StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  return metadata == nullptr ? std::string{} : primec::stdlibSurfaceBackingTypePath(*metadata);
}

inline const primec::StdlibSurfaceMetadata *keyValueConstructorSurfaceMetadataLocal() {
  return collectionConstructorSurfaceMetadataLocal(primec::collection_helpers::kCanonicalMapMap);
}

inline bool stripStdlibSurfaceRootedMemberName(std::string_view rawPath,
                                               std::string_view rawRoot,
                                               std::string &memberNameOut) {
  if (rawPath.empty() || rawRoot.empty()) {
    return false;
  }
  std::string path(rawPath);
  if (!path.empty() && path.front() == '/') {
    path.erase(path.begin());
  }
  std::string root(rawRoot);
  if (!root.empty() && root.front() == '/') {
    root.erase(root.begin());
  }
  if (path.size() <= root.size() || path.rfind(root, 0) != 0 || path[root.size()] != '/') {
    return false;
  }
  std::string memberName = path.substr(root.size() + 1);
  if (memberName.empty() || memberName.find('/') != std::string::npos) {
    return false;
  }
  memberNameOut = std::move(memberName);
  return true;
}

inline std::string metadataBackedKeyValueHelperMethodName(std::string_view methodName) {
  const primec::StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return std::string(methodName);
  }
  std::array<std::string, 2> candidates = {
      std::string(methodName),
      std::string{},
  };
  if (!methodName.empty() && methodName.front() != '/' &&
      methodName.find('/') != std::string_view::npos) {
    candidates[1] = "/" + std::string(methodName);
  }
  for (const std::string &candidate : candidates) {
    if (candidate.empty()) {
      continue;
    }
    const std::string_view memberName =
        primec::resolveStdlibSurfaceMemberName(*metadata, candidate);
    if (!memberName.empty()) {
      return std::string(memberName);
    }
  }
  std::string strippedMemberName;
  if (stripStdlibSurfaceRootedMemberName(methodName, metadata->canonicalPath, strippedMemberName)) {
    return strippedMemberName;
  }
  for (const std::string_view alias : metadata->importAliasSpellings) {
    if (stripStdlibSurfaceRootedMemberName(methodName, alias, strippedMemberName)) {
      return strippedMemberName;
    }
  }
  return std::string(methodName);
}

inline std::string metadataBackedKeyValueHelperRootAliasMethodName(std::string_view methodName) {
  const primec::StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  std::string strippedMemberName;
  for (const std::string_view alias : metadata->importAliasSpellings) {
    if (alias.find('/') != std::string_view::npos) {
      continue;
    }
    if (stripStdlibSurfaceRootedMemberName(methodName, alias, strippedMemberName)) {
      return strippedMemberName;
    }
  }
  return {};
}

inline std::string metadataBackedCanonicalKeyValueHelperPath(std::string_view helperName) {
  const primec::StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  const std::string memberName = metadataBackedKeyValueHelperMethodName(helperName);
  if (memberName.empty()) {
    return {};
  }
  std::string canonicalPath = primec::stdlibSurfaceCanonicalHelperPath(metadata->id, memberName);
  if (!canonicalPath.empty()) {
    return canonicalPath;
  }
  return std::string(metadata->canonicalPath) + "/" + memberName;
}

inline bool resolveCollectionConstructorMemberPath(const primec::StdlibSurfaceMetadata &metadata,
                                                   std::string_view rawPath,
                                                   std::string &memberNameOut) {
  memberNameOut.clear();
  const std::string normalizedPath = stripCollectionConstructorSuffixes(std::string(rawPath));
  auto matchesRootedMemberPath = [&](std::string_view rootPath) {
    return normalizedPath.size() > rootPath.size() &&
           normalizedPath.rfind(std::string(rootPath) + "/", 0) == 0;
  };

  if (!primec::stdlibSurfaceMatchesSpelling(metadata, normalizedPath) &&
      !matchesRootedMemberPath(metadata.canonicalPath)) {
    bool matchedImportAliasRoot = false;
    for (const std::string_view alias : metadata.importAliasSpellings) {
      if (matchesRootedMemberPath(alias)) {
        matchedImportAliasRoot = true;
        break;
      }
    }
    if (!matchedImportAliasRoot) {
      return false;
    }
  }

  const std::string_view memberName =
      primec::resolveStdlibSurfaceMemberName(metadata, normalizedPath);
  if (memberName.empty()) {
    return false;
  }
  memberNameOut.assign(memberName);
  return true;
}

inline bool resolveCollectionConstructorMemberPath(primec::StdlibSurfaceId surfaceId,
                                                   std::string_view rawPath,
                                                   std::string &memberNameOut) {
  memberNameOut.clear();
  const primec::StdlibSurfaceMetadata *metadata = primec::findStdlibSurfaceMetadata(surfaceId);
  if (metadata == nullptr) {
    return false;
  }
  return resolveCollectionConstructorMemberPath(*metadata, rawPath, memberNameOut);
}

inline bool resolveKeyValueConstructorMemberPath(std::string_view rawPath,
                                                 std::string &memberNameOut) {
  memberNameOut.clear();
  const primec::StdlibSurfaceMetadata *metadata = keyValueConstructorSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  return resolveCollectionConstructorMemberPath(*metadata, rawPath, memberNameOut);
}

inline bool isResolvedCanonicalKeyValueConstructorPath(const std::string &rawPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(rawPath);
  if (normalizedPath.rfind("/std/collections/", 0) != 0 ||
      normalizedPath.rfind(experimentalCollectionConstructorRootLocal("map"), 0) == 0) {
    return false;
  }
  std::string memberName;
  return resolveKeyValueConstructorMemberPath(normalizedPath, memberName);
}

inline bool isResolvedPublishedKeyValueConstructorPath(const std::string &rawPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(rawPath);
  if (normalizedPath.rfind("/std/collections/", 0) != 0) {
    return false;
  }
  std::string memberName;
  if (!resolveKeyValueConstructorMemberPath(normalizedPath, memberName)) {
    return false;
  }
  return !(memberName == "map" &&
           normalizedPath == experimentalCollectionConstructorPathLocal("map", "map"));
}

// Public wrapper constructors (the struct itself plus the single/pair
// helpers); they allocate like the key/value constructors.
inline bool isResolvedKeyValueWrapperConstructorPath(const std::string &rawPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(rawPath);
  for (std::string_view memberName : {primec::collection_paths::kMapTypeName,
                                      std::string_view(primec::collection_helpers::kMapSingleName),
                                      std::string_view(primec::collection_helpers::kMapPairName)}) {
    if (normalizedPath == primec::collection_paths::memberPath("map", memberName)) {
      return true;
    }
  }
  return false;
}

inline bool isResolvedKeyValueConstructorPath(const std::string &rawPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(rawPath);
  std::string memberName;
  if (!resolveKeyValueConstructorMemberPath(normalizedPath, memberName)) {
    return false;
  }
  return !(memberName == "map" &&
           normalizedPath == experimentalCollectionConstructorPathLocal("map", "map"));
}

inline bool isResolvedVectorConstructorHelperPath(const std::string &rawPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(rawPath);
  if (normalizedPath.rfind("/std/collections/", 0) != 0) {
    return false;
  }
  const primec::StdlibSurfaceMetadata *metadata = vectorConstructorSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  std::string memberName;
  return resolveCollectionConstructorMemberPath(*metadata, normalizedPath, memberName) &&
         memberName != "vector";
}

inline bool isResolvedExperimentalVectorConstructorPath(const std::string &rawPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(rawPath);
  if (normalizedPath.rfind(experimentalCollectionConstructorRootLocal("vector"), 0) != 0) {
    return false;
  }
  const primec::StdlibSurfaceMetadata *metadata = vectorConstructorSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return false;
  }
  std::string memberName;
  return resolveCollectionConstructorMemberPath(*metadata, normalizedPath, memberName);
}

inline std::string
preferredCollectionConstructorSpelling(primec::StdlibSurfaceId surfaceId,
                                       std::string_view memberName,
                                       std::span<const std::string_view> spellings,
                                       std::string_view preferredPrefix) {
  const primec::StdlibSurfaceMetadata *metadata = primec::findStdlibSurfaceMetadata(surfaceId);
  if (metadata == nullptr) {
    return {};
  }
  std::string fallback;
  for (const std::string_view spelling : spellings) {
    if (primec::resolveStdlibSurfaceMemberName(*metadata, spelling) != memberName) {
      continue;
    }
    if (spelling.rfind(preferredPrefix, 0) == 0) {
      return std::string(spelling);
    }
    if (fallback.empty()) {
      fallback.assign(spelling);
    }
  }
  return fallback;
}

inline std::string
metadataBackedKeyValueConstructorAliasRewritePath(std::string_view resolvedPath) {
  const primec::StdlibSurfaceMetadata *metadata = keyValueConstructorSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  const std::string normalizedPath = stripCollectionConstructorSuffixes(std::string(resolvedPath));
  if (!primec::stdlibSurfaceMatchesSpelling(*metadata, normalizedPath)) {
    return {};
  }
  return std::string(metadata->canonicalPath);
}

inline std::string
metadataBackedExperimentalVectorConstructorCompatibilityPath(const std::string &resolvedPath) {
  const std::string normalizedPath = stripCollectionConstructorSuffixes(resolvedPath);
  if (normalizedPath.rfind(experimentalCollectionConstructorRootLocal("vector"), 0) == 0) {
    return {};
  }
  const primec::StdlibSurfaceMetadata *metadata = vectorConstructorSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  std::string memberName;
  if (!resolveCollectionConstructorMemberPath(*metadata, normalizedPath, memberName) ||
      memberName == "vector") {
    return {};
  }
  return preferredCollectionConstructorSpelling(
      metadata->id,
      memberName,
      metadata->compatibilitySpellings,
      experimentalCollectionConstructorRootLocal("vector"));
}

// --- One copy of the key-value and collection path predicates (TODO-5964) ---

namespace primec::semantics {
std::string normalizeBindingTypeName(const std::string &name);
} // namespace primec::semantics

// True for a specialized backing type of the experimental key-value map
// (the generated `__t` form of the experimental map); the bare `Map` is a user spelling.
inline bool isSpecializedExperimentalKeyValueBackingPath(std::string typeName) {
  typeName = primec::semantics::normalizeBindingTypeName(typeName);
  if (!typeName.empty() && typeName.front() == '/') {
    typeName.erase(typeName.begin());
  }
  return isQualifiedExperimentalKeyValueBackingTypeName(typeName) &&
         typeName.find("__") != std::string::npos;
}

// `<canonical key-value helper root>/<helperName>`; empty without metadata.
inline std::string canonicalKeyValueHelperPathLocal(std::string_view helperName) {
  const primec::StdlibSurfaceMetadata *metadata = keyValueHelperSurfaceMetadataLocal();
  if (metadata == nullptr) {
    return {};
  }
  return std::string(metadata->canonicalPath) + "/" + std::string(helperName);
}

// `at` / `at_unsafe` (and their `_ref` spellings): the access helpers.
inline bool isCanonicalKeyValueAccessHelperName(std::string_view helperName) {
  return primec::collection_helpers::isAtHelperName(helperName) ||
         primec::collection_helpers::isAtUnsafeHelperName(helperName);
}

// The access helpers plus `tryAt`.
inline bool isCanonicalKeyValueAccessOrTryAtHelperName(std::string_view helperName) {
  return primec::collection_helpers::isTryAtHelperName(helperName) ||
         isCanonicalKeyValueAccessHelperName(helperName);
}

// Strips the generated overload (`__ov`) or specialization (`__t`) suffix from
// the leaf of a path, whichever comes first; parent components keep theirs.
inline std::string stripGeneratedHelperSuffix(std::string path) {
  const size_t leafStart = path.find_last_of('/');
  const size_t searchStart = leafStart == std::string::npos ? 0 : leafStart + 1;
  size_t cut = path.find("__t", searchStart);
  const size_t overloadSuffix = path.find("__ov", searchStart);
  if (overloadSuffix != std::string::npos && (cut == std::string::npos || overloadSuffix < cut)) {
    cut = overloadSuffix;
  }
  if (cut != std::string::npos) {
    path.erase(cut);
  }
  return path;
}
