#pragma once

// Helpers shared by the IrLowererCountAccessHelpers*.cpp units (split out of
// IrLowererCountAccessHelpers.cpp without changes, ticket).
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include <algorithm>
#include <cctype>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>
#include "collections/IrLowererCollectionTypeNames.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirScope.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/CollectionSpellingClassifier.h"

namespace primec::ir_lowerer {
using count_access_detail::isDereferencedCollectionCountTarget;
using count_access_detail::isExplicitArrayCountName;
using count_access_detail::isVectorCountTarget;

bool resolvePublishedSemanticStdlibSurfaceMemberName(const HirExprView &expr,
                                                     StdlibSurfaceId surfaceId,
                                                     std::string &memberNameOut);
bool resolvePublishedStdlibSurfaceMemberName(std::string_view path,
                                             StdlibSurfaceId surfaceId,
                                             std::string &memberNameOut);

namespace count_access_internal {

inline std::string_view resolveSemanticProductText(SymbolId id, const std::string &fallback) {
  if (id != InvalidSymbolId) {
    const std::string_view resolved = hirString(id);
    if (!resolved.empty()) {
      return resolved;
    }
  }
  return fallback;
}

inline bool getArrayVectorAccessClassifierName(const HirExprView &expr,
                                               std::string &accessNameOut) {
  if (getBuiltinArrayAccessName(expr, accessNameOut)) {
    return true;
  }
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || !expr.namespacePrefix().empty() ||
      expr.name().find('/') != std::string::npos || expr.args().size() != 2) {
    return false;
  }
  if (expr.name() != "at" && expr.name() != "at_unsafe") {
    return false;
  }
  accessNameOut = expr.name();
  return true;
}

inline std::string collectionMemberPath(std::string_view collectionName,
                                 std::string_view memberName) {
  return std::string(collectionName) + "/" + std::string(memberName);
}

inline std::string rootedCollectionMemberPath(std::string_view collectionName,
                                       std::string_view memberName) {
  return "/" + collectionMemberPath(collectionName, memberName);
}

inline bool isExperimentalCollectionStructPath(const std::string &structTypeName,
                                        std::string_view collectionName,
                                        std::string_view typeName) {
  const std::string basePath = experimentalCollectionTypePath(collectionName, typeName);
  return structTypeName == basePath ||
         structTypeName.rfind(basePath + "__", 0) == 0;
}

inline std::string experimentalVectorWrapperAlias(std::string_view suffix) {
  return std::string("vector") + std::string(suffix);
}

inline std::string canonicalCollectionMemberPrefix(std::string_view collectionName) {
  return stdCollectionsRoot().substr(1) + "/" +
         std::string(collectionName) + "/";
}

inline bool hasCanonicalCollectionMemberPrefix(std::string_view text,
                                        std::string_view collectionName) {
  const std::string prefixStorage =
      canonicalCollectionMemberPrefix(collectionName);
  const std::string_view prefix(prefixStorage);
  if (text.rfind(prefix, 0) == 0) {
    return true;
  }
  return !text.empty() && text.front() == '/' &&
         text.substr(1).rfind(prefix, 0) == 0;
}

inline std::string normalizeUnrootedHelperPath(std::string path) {
  if (!path.empty() && path.front() == '/') {
    path.erase(path.begin());
  }
  return classifierStripGeneratedHelperSuffix(std::move(path));
}

inline std::string resolveCallLeafName(const HirExprView &expr) {
  std::string path = resolveScopedCallPath(expr);
  const size_t leafStart = path.find_last_of('/');
  if (leafStart != std::string::npos) {
    path.erase(0, leafStart + 1);
  }
  const size_t generatedSuffix = path.find("__");
  if (generatedSuffix != std::string::npos) {
    path.erase(generatedSuffix);
  }
  return path;
}

inline bool isInternalSoaStorageMetadataCall(const HirExprView &expr, std::string_view fieldName) {
  return expr.kind() == HirExprKind::Call && expr.args().size() == 1 &&
         resolveCallLeafName(expr) == fieldName;
}

inline bool isExplicitVectorCountMethodCall(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || !expr.isMethodCall) {
    return false;
  }
  const auto *metadata =
      vectorHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return false;
  }
  std::string resolvedHelperName;
  return (resolvePublishedStdlibSurfaceExprMemberName(
              expr, metadata->id, resolvedHelperName) ||
          resolvePublishedStdlibSurfaceMemberName(
              resolveScopedCallPath(expr), metadata->id, resolvedHelperName)) &&
         resolvedHelperName == "count";
}

inline bool isResolvedVectorCountMethodCall(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || !expr.isMethodCall || expr.args().size() != 1) {
    return false;
  }
  if (isExplicitVectorCountMethodCall(expr)) {
    return true;
  }
  const std::string canonicalVectorCountPath =
      stdlibSurfaceCanonicalHelperPath(
          StdlibSurfaceId::CollectionsManifestSurface0, "count");
  return !canonicalVectorCountPath.empty() &&
         findHirMethodCallTarget(expr) == canonicalVectorCountPath;
}

inline bool isExplicitPublishedVectorMetadataCall(const HirExprView &expr,
                                                  std::string_view helperName) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall) {
    return false;
  }
  std::string resolvedHelperName;
  if (!count_access_detail::resolveVectorHelperAliasName(expr, resolvedHelperName) ||
      resolvedHelperName != helperName) {
    return false;
  }
  const std::string normalizedPath =
      normalizeUnrootedHelperPath(resolveScopedCallPath(expr));
  return normalizedPath.rfind(canonicalCollectionMemberPrefix("vector"), 0) == 0;
}

inline bool isExplicitPublishedKeyValueMetadataCall(const HirExprView &expr,
                                                    std::string_view helperName) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall) {
    return false;
  }
  const auto *metadata =
      keyValueHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return false;
  }
  std::string resolvedHelperName;
  if (resolvePublishedSemanticStdlibSurfaceMemberName(expr, metadata->id, resolvedHelperName) ||
      resolvePublishedStdlibSurfaceMemberName(
          resolveScopedCallPath(expr), metadata->id, resolvedHelperName)) {
    return resolvedHelperName == helperName;
  }
  return false;
}

inline bool isSemanticVectorCountBridgeCall(const HirExprView &expr) {
  if (!hasHirPublishedFacts() || expr.kind() != HirExprKind::Call || expr.isMethodCall ||
      expr.semanticNodeId == 0) {
    return false;
  }
  const std::optional<StdlibSurfaceId> surfaceId = findHirBridgePathChoiceStdlibSurfaceId(expr);
  if (!surfaceId.has_value() ||
      *surfaceId != StdlibSurfaceId::CollectionsManifestSurface0) {
    return false;
  }
  const std::string bridgePath = normalizeUnrootedHelperPath(findHirBridgePathChoice(expr));
  return bridgePath == canonicalCollectionMemberPrefix("vector") + "count";
}

inline bool isSemanticArrayCountMethodTarget(const HirExprView &expr) {
  return hasHirPublishedFacts() && expr.kind() == HirExprKind::Call && expr.isMethodCall &&
         expr.semanticNodeId != 0 &&
         findHirMethodCallTarget(expr) == collection_helpers::kRootedArrayCount;
}

inline std::string semanticMethodReceiverTypeText(const HirExprView &expr) {
  if (expr.kind() != HirExprKind::Call || !expr.isMethodCall || expr.semanticNodeId == 0) {
    return {};
  }
  const HirIndex *index = currentHirIndex();
  if (index == nullptr) {
    return {};
  }
  const HirResolvedCallTargets *targets = index->findCallTargets(expr.semanticNodeId);
  if (targets == nullptr || targets->methodReceiverTypeTextId == InvalidSymbolId) {
    return {};
  }
  return std::string(index->module().resolveSymbol(targets->methodReceiverTypeTextId));
}

inline bool isInternalVectorMetadataCall(const HirExprView &expr, std::string_view helperName) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || expr.args().size() != 1) {
    return false;
  }
  std::string scopedPath = resolveScopedCallPath(expr);
  if (!scopedPath.empty() && scopedPath.front() == '/') {
    scopedPath.erase(scopedPath.begin());
  }
  const std::string Prefix = collection_paths::modulePrefixBare(collection_paths::kVectorFolder);
  if (scopedPath.rfind(Prefix, 0) != 0 ||
      scopedPath.find('/', Prefix.size()) != std::string::npos) {
    return false;
  }
  std::string leaf = scopedPath.substr(Prefix.size());
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  if (helperName == "count") {
    return leaf == experimentalVectorWrapperAlias("Count");
  }
  if (helperName == "capacity") {
    return leaf == experimentalVectorWrapperAlias("Capacity");
  }
  return false;
}

inline bool isExplicitRemovedCountLikeAliasCall(const HirExprView &expr,
                                                std::string_view helperName) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall) {
    return false;
  }
  const std::string scopedPath = resolveScopedCallPath(expr);
  if (helperName == "count") {
    const auto *metadata =
        vectorHelperSurfaceMetadata();
    std::string resolvedHelperName;
    if (metadata != nullptr &&
        (resolvePublishedStdlibSurfaceExprMemberName(
             expr, metadata->id, resolvedHelperName) ||
         resolvePublishedStdlibSurfaceMemberName(
             scopedPath, metadata->id, resolvedHelperName)) &&
        resolvedHelperName == helperName) {
      return false;
    }
  }
  auto matchesCollectionRoot = [&](std::string_view collectionName) {
    return scopedPath == rootedCollectionMemberPath(collectionName, helperName) ||
           scopedPath == collectionMemberPath(collectionName, helperName);
  };
  return matchesCollectionRoot("vector") ||
         matchesCollectionRoot("array") ||
         matchesCollectionRoot(soa_paths::legacySoaFolder());
}

inline bool isNamedArgumentCollectionTemporary(const HirExprView &expr,
                                               std::string_view collectionName) {
  if (expr.kind() != HirExprKind::Call || !hasNamedArguments(expr.argNames())) {
    return false;
  }
  std::string collection;
  return getBuiltinCollectionName(expr, collection) && collection == collectionName;
}

inline bool isCollectionVectorStructValueLocal(const LocalInfo &info) {
  return info.kind == LocalInfo::Kind::Value &&
         isExperimentalCollectionStructPath(info.structTypeName, "vector", "Vector");
}

inline bool isExperimentalSoaVectorStructLocal(const LocalInfo &info) {
  const std::string backingTypePath =
      soa_paths::collectionPath(soa_paths::experimentalSoaFolder(),
                                soa_paths::soaBackingTypeName());
  return info.structTypeName == backingTypePath ||
         info.structTypeName.rfind(backingTypePath + "__", 0) == 0;
}

inline std::string normalizedInternalSoaStorageMetadataLeaf(std::string structPath) {
  auto trimTypeText = [](std::string text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
      text.erase(text.begin());
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
      text.pop_back();
    }
    return text;
  };
  structPath = trimTypeText(std::move(structPath));
  for (std::string_view wrapper : {"Reference<", "Pointer<"}) {
    if (structPath.rfind(wrapper, 0) == 0 && structPath.size() > wrapper.size() &&
        structPath.back() == '>') {
      structPath =
          trimTypeText(structPath.substr(wrapper.size(),
                                         structPath.size() - wrapper.size() - 1));
      break;
    }
  }
  const size_t templateStart = structPath.find('<');
  if (templateStart != std::string::npos) {
    structPath.erase(templateStart);
  }
  const size_t leafStart = structPath.find_last_of('/');
  const size_t suffixStart =
      structPath.find("__", leafStart == std::string::npos ? 0 : leafStart + 1);
  if (suffixStart != std::string::npos) {
    structPath.erase(suffixStart);
  }
  if (!structPath.empty() && structPath.front() == '/') {
    structPath.erase(structPath.begin());
  }
  const std::string Prefix = collection_paths::modulePrefixBare(collection_paths::kInternalSoaStorageFolder);
  if (structPath.rfind(Prefix, 0) == 0) {
    structPath.erase(0, Prefix.size());
  }
  if (structPath == "SoaColumn" || structPath == "SoaFieldView") {
    return structPath;
  }
  return {};
}

inline bool isInternalSoaStorageMetadataTarget(const HirExprView &target,
                                               const LocalMap &localsIn) {
  if (target.kind() != HirExprKind::Name) {
    return false;
  }
  auto it = localsIn.find(target.name());
  return it != localsIn.end() &&
         !normalizedInternalSoaStorageMetadataLeaf(it->second.structTypeName).empty();
}

inline bool emitInternalSoaStorageMetadataBase(
    const HirExprView &target,
    const LocalMap &localsIn,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr) {
  if (target.kind() == HirExprKind::Name) {
    auto it = localsIn.find(target.name());
    if (it != localsIn.end() &&
        !normalizedInternalSoaStorageMetadataLeaf(it->second.structTypeName).empty()) {
      emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
      return true;
    }
  }
  return emitExpr(target, localsIn);
}

inline void emitInternalSoaStorageMetadataLoad(
    std::string_view fieldName,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  const uint64_t fieldOffset =
      fieldName == "field_capacity" ? IrSlotBytes * 2 : IrSlotBytes;
  emitInstruction(IrOpcode::PushI64, fieldOffset);
  emitInstruction(IrOpcode::AddI64, 0);
  emitInstruction(IrOpcode::LoadIndirect, 0);
}

inline bool hasInferredTypedWrappedKeyValue(const LocalInfo &info, LocalInfo::Kind kind) {
  return (kind == LocalInfo::Kind::Reference || kind == LocalInfo::Kind::Pointer) &&
         info.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         info.keyValueValueKind != LocalInfo::ValueKind::Unknown;
}

struct SemanticCountTargetInfo {
  bool isCollection = false;
  bool isVector = false;
  bool isString = false;
};

enum class SemanticStringKeyValueAccessResolution {
  NoFact,
  StringKeyValueAccess,
  NonStringKeyValueAccess,
};

enum class SemanticDereferencedCountTargetResolution {
  NoFact,
  Collection,
  NonCollection,
};

enum class SemanticStringCountTargetResolution {
  NoFact,
  String,
  NonString,
};

inline bool classifySemanticCountTarget(const HirExprView &target,
                                        SemanticCountTargetInfo &infoOut);
inline bool hasPublishedSemanticCountTargetFact(const HirExprView &target);

inline bool classifySemanticCountTargetTypeText(std::string typeText,
                                         SemanticCountTargetInfo &infoOut) {
  infoOut = {};
  typeText = trimTemplateTypeText(std::move(typeText));
  if (typeText.empty()) {
    return false;
  }
  if (isStringTypeName(typeText)) {
    infoOut.isString = true;
    return true;
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(typeText, base, argText)) {
    return true;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  if (base == "Reference" || base == "Pointer") {
    std::vector<std::string> args;
    if (!splitTemplateArgs(argText, args) || args.size() != 1) {
      return true;
    }
    return classifySemanticCountTargetTypeText(args.front(), infoOut);
  }
  if (base == "array" || base == "vector" || base == soa_paths::legacySoaFolder() ||
      base == "map" || base == "Buffer") {
    infoOut.isCollection = true;
    infoOut.isVector = base == "vector";
    return true;
  }
  return true;
}

inline bool classifySemanticStringKeyValueTargetTypeText(std::string typeText,
                                             bool &isStringKeyValueOut) {
  isStringKeyValueOut = false;
  typeText = trimTemplateTypeText(std::move(typeText));
  if (typeText.empty()) {
    return false;
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(typeText, base, argText)) {
    return true;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args)) {
    return true;
  }
  if ((base == "Reference" || base == "Pointer") && args.size() == 1) {
    return classifySemanticStringKeyValueTargetTypeText(args.front(), isStringKeyValueOut);
  }
  if (base != "map" || args.size() != 2) {
    return true;
  }
  isStringKeyValueOut =
      valueKindFromTypeName(args.back()) == LocalInfo::ValueKind::String;
  return true;
}

inline bool classifySemanticStringKeyValueTargetTypeText(const std::string &typeText,
                                                         SymbolId typeTextId,
                                                         bool &isStringKeyValueOut) {
  const std::string resolvedTypeText =
      std::string(resolveSemanticProductText(typeTextId, typeText));
  return classifySemanticStringKeyValueTargetTypeText(resolvedTypeText, isStringKeyValueOut);
}

inline bool classifySemanticStringKeyValueCollectionTarget(
    const SemanticProgramCollectionSpecialization &collectionFact,
    bool &isStringKeyValueOut) {
  isStringKeyValueOut = false;
  const std::string collectionFamily =
      normalizeCollectionBindingTypeName(std::string(resolveSemanticProductText(
          collectionFact.collectionFamilyId, collectionFact.collectionFamily)));
  if (collectionFamily != "map") {
    return true;
  }
  const std::string valueType = std::string(
      resolveSemanticProductText(collectionFact.valueTypeTextId, collectionFact.valueTypeText));
  isStringKeyValueOut =
      valueKindFromTypeName(valueType) == LocalInfo::ValueKind::String;
  return true;
}

inline bool classifySemanticStringKeyValueTarget(const HirExprView &target,
                                                 bool &isStringKeyValueOut) {
  isStringKeyValueOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || target.semanticNodeId == 0) {
    return false;
  }
  if (const auto *collectionFact = findHirCollectionSpecialization(target)) {
    return classifySemanticStringKeyValueCollectionTarget(*collectionFact, isStringKeyValueOut);
  }
  if (std::string factTypeText; findHirBindingFactTypeText(target, factTypeText) ||
                                findHirLocalAutoTypeText(target, factTypeText)) {
    return classifySemanticStringKeyValueTargetTypeText(
        factTypeText, InvalidSymbolId, isStringKeyValueOut);
  }
  if (const auto *queryFact = findHirQueryFact(target)) {
    if (classifySemanticStringKeyValueTargetTypeText(
            queryFact->queryTypeText, queryFact->queryTypeTextId, isStringKeyValueOut)) {
      return true;
    }
    if (classifySemanticStringKeyValueTargetTypeText(
            queryFact->bindingTypeText, queryFact->bindingTypeTextId, isStringKeyValueOut)) {
      return true;
    }
    return classifySemanticStringKeyValueTargetTypeText(queryFact->receiverBindingTypeText,
                                                        queryFact->receiverBindingTypeTextId,
                                                        isStringKeyValueOut);
  }
  return false;
}

inline SemanticStringKeyValueAccessResolution
classifySemanticStringKeyValueAccess(const HirExprView &accessExpr) {
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts()) {
    return SemanticStringKeyValueAccessResolution::NoFact;
  }
  if (hasPublishedSemanticCountTargetFact(accessExpr)) {
    SemanticCountTargetInfo accessInfo;
    if (classifySemanticCountTarget(accessExpr, accessInfo) && accessInfo.isString) {
      return SemanticStringKeyValueAccessResolution::StringKeyValueAccess;
    }
    return SemanticStringKeyValueAccessResolution::NonStringKeyValueAccess;
  }
  if (accessExpr.args().empty()) {
    return SemanticStringKeyValueAccessResolution::NoFact;
  }
  const HirExprView accessTarget = accessExpr.args().front();
  if (!hasPublishedSemanticCountTargetFact(accessTarget)) {
    return SemanticStringKeyValueAccessResolution::NoFact;
  }
  bool isStringKeyValueTarget = false;
  if (classifySemanticStringKeyValueTarget(accessTarget, isStringKeyValueTarget) &&
      isStringKeyValueTarget) {
    return SemanticStringKeyValueAccessResolution::StringKeyValueAccess;
  }
  return SemanticStringKeyValueAccessResolution::NonStringKeyValueAccess;
}

inline bool classifySemanticCountTargetTypeText(const std::string &typeText,
                                                SymbolId typeTextId,
                                                SemanticCountTargetInfo &infoOut) {
  const std::string resolvedTypeText =
      std::string(resolveSemanticProductText(typeTextId, typeText));
  return classifySemanticCountTargetTypeText(resolvedTypeText, infoOut);
}

inline bool
classifySemanticCollectionTarget(const SemanticProgramCollectionSpecialization &collectionFact,
                                 SemanticCountTargetInfo &infoOut) {
  infoOut = {};
  const std::string collectionFamily =
      normalizeCollectionBindingTypeName(std::string(resolveSemanticProductText(
          collectionFact.collectionFamilyId, collectionFact.collectionFamily)));
  if (collectionFamily == "array" ||
      collectionFamily == "vector" ||
      collectionFamily == soa_paths::legacySoaFolder() ||
      collectionFamily == "map" ||
      collectionFamily == "Buffer") {
    infoOut.isCollection = true;
    infoOut.isVector = collectionFamily == "vector";
  }
  return true;
}

inline bool classifySemanticCountTarget(const HirExprView &target,
                                        SemanticCountTargetInfo &infoOut) {
  infoOut = {};
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || target.semanticNodeId == 0) {
    return false;
  }
  if (const auto *collectionFact = findHirCollectionSpecialization(target)) {
    return classifySemanticCollectionTarget(*collectionFact, infoOut);
  }
  if (std::string factTypeText; findHirBindingFactTypeText(target, factTypeText) ||
                                findHirLocalAutoTypeText(target, factTypeText)) {
    classifySemanticCountTargetTypeText(factTypeText, InvalidSymbolId, infoOut);
    return true;
  }
  if (const auto *queryFact = findHirQueryFact(target)) {
    if (classifySemanticCountTargetTypeText(
            queryFact->queryTypeText, queryFact->queryTypeTextId, infoOut) ||
        classifySemanticCountTargetTypeText(
            queryFact->bindingTypeText, queryFact->bindingTypeTextId, infoOut) ||
        classifySemanticCountTargetTypeText(
            queryFact->receiverBindingTypeText, queryFact->receiverBindingTypeTextId, infoOut)) {
      return true;
    }
    return true;
  }
  return true;
}

inline bool hasPublishedSemanticCountTargetFact(const HirExprView &target) {
  if (!hasHirPublishedFacts() || target.semanticNodeId == 0) {
    return false;
  }
  return findHirCollectionSpecialization(target) != nullptr || hasHirBindingFact(target) ||
         hasHirLocalAutoFact(target) || findHirQueryFact(target) != nullptr;
}

inline SemanticDereferencedCountTargetResolution
classifySemanticDereferencedCountTarget(const HirExprView &target) {
  if (!(target.kind() == HirExprKind::Call && isSimpleCallName(target, "dereference") &&
        target.args().size() == 1)) {
    return SemanticDereferencedCountTargetResolution::NoFact;
  }
  const HirExprView derefTarget = target.args().front();
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || derefTarget.semanticNodeId == 0) {
    return SemanticDereferencedCountTargetResolution::NoFact;
  }
  SemanticCountTargetInfo semanticInfo;
  if (!classifySemanticCountTarget(derefTarget, semanticInfo)) {
    return SemanticDereferencedCountTargetResolution::NoFact;
  }
  return semanticInfo.isCollection
             ? SemanticDereferencedCountTargetResolution::Collection
             : SemanticDereferencedCountTargetResolution::NonCollection;
}

inline SemanticStringCountTargetResolution
classifySemanticStringCountTarget(const HirExprView &target) {
  SemanticCountTargetInfo semanticInfo;
  if (!classifySemanticCountTarget(target, semanticInfo)) {
    return SemanticStringCountTargetResolution::NoFact;
  }
  return semanticInfo.isString
             ? SemanticStringCountTargetResolution::String
             : SemanticStringCountTargetResolution::NonString;
}

inline const SemanticProgramQueryFact *findSourceMethodAccessQueryFact(const HirExprView &target) {
  if (!hasHirPublishedFacts()) {
    return nullptr;
  }
  if (hasHirPublishedFacts()) {
    if (const auto *queryFact = findHirQueryFact(target); queryFact != nullptr) {
      return queryFact;
    }
  }
  std::vector<std::pair<int, int>> sourcePositions;
  if (target.sourceLine != 0 && target.sourceColumn != 0) {
    sourcePositions.emplace_back(target.sourceLine, target.sourceColumn);
  }
  if (!target.args().empty() && target.args().front().sourceLine != 0 &&
      target.args().front().sourceColumn != 0) {
    sourcePositions.emplace_back(target.args().front().sourceLine,
                                 target.args().front().sourceColumn);
  }
  for (const auto &queryFact : hirQueryFacts()) {
    const bool sameSourcePosition =
        std::any_of(sourcePositions.begin(), sourcePositions.end(),
                    [&](const auto &sourcePosition) {
                      return queryFact.sourceLine == sourcePosition.first &&
                             queryFact.sourceColumn == sourcePosition.second;
                    });
    if (!sameSourcePosition) {
      continue;
    }
    const std::string_view callName =
        resolveSemanticProductText(queryFact.callNameId, queryFact.callName);
    if (callName == target.name() ||
        (!target.sourceName().empty() && callName == target.sourceName())) {
      return &queryFact;
    }
  }
  return nullptr;
}

inline bool isSourceMethodStringKeyValueAccessTarget(const HirExprView &target,
                                                     std::string *accessNameOut = nullptr) {
  std::string accessName;
  if (target.kind() != HirExprKind::Call || target.args().size() != 2 ||
      !getBuiltinArrayAccessName(target, accessName) ||
      (accessName != "at" && accessName != "at_unsafe")) {
    return false;
  }
  const auto *queryFact = findSourceMethodAccessQueryFact(target);
  if (queryFact == nullptr || queryFact->resolvedPathId == InvalidSymbolId) {
    return false;
  }
  const std::string resolvedPath = std::string(hirString(queryFact->resolvedPathId));
  if (resolvedPath != "/" + accessName &&
      resolvedPath != canonicalKeyValueHelperPath(accessName)) {
    return false;
  }
  const std::string queryType = trimTemplateTypeText(std::string(
      resolveSemanticProductText(queryFact->queryTypeTextId, queryFact->queryTypeText)));
  const std::string bindingType = trimTemplateTypeText(std::string(
      resolveSemanticProductText(queryFact->bindingTypeTextId, queryFact->bindingTypeText)));
  if (queryType != "string" && !collection_helpers::isCollectionFamilyRoot(queryType, collection_helpers::CollectionFamily::String) &&
      bindingType != "string" && !collection_helpers::isCollectionFamilyRoot(bindingType, collection_helpers::CollectionFamily::String)) {
    return false;
  }
  if (accessNameOut != nullptr) {
    *accessNameOut = std::move(accessName);
  }
  return true;
}

inline bool publishedKeyValueAccessHelperReturnsString(std::string_view accessName) {
  if (!hasHirPublishedFacts() || (accessName != "at" && accessName != "at_unsafe")) {
    return false;
  }
  const std::string helperPath =
      canonicalKeyValueHelperPath(accessName);
  const auto *returnFact = findHirReturnFactByPath(helperPath);
  if (returnFact == nullptr) {
    return false;
  }
  const std::string structPath = trimTemplateTypeText(
      std::string(resolveSemanticProductText(returnFact->structPathId, returnFact->structPath)));
  const std::string bindingType = trimTemplateTypeText(std::string(
      resolveSemanticProductText(returnFact->bindingTypeTextId, returnFact->bindingTypeText)));
  return collection_helpers::isCollectionFamilyRoot(structPath, collection_helpers::CollectionFamily::String) || structPath == "string" ||
         collection_helpers::isCollectionFamilyRoot(bindingType, collection_helpers::CollectionFamily::String) || bindingType == "string";
}

inline bool hasExplicitStdKeyValueSourceSpelling(const HirExprView &expr) {
  const auto hasStdMapPrefix = [](std::string_view text) {
    return hasCanonicalCollectionMemberPrefix(text, "map");
  };
  return hasStdMapPrefix(expr.name()) || hasStdMapPrefix(expr.namespacePrefix());
}

inline bool resolveEntryArgsParameterFromSemanticProduct(const HirDefinitionView &entryDef,
                                                         bool &hasEntryArgsOut,
                                                         std::string &entryArgsNameOut,
                                                         std::string &error) {
  hasEntryArgsOut = false;
  entryArgsNameOut.clear();
  if (!hasHirPublishedFacts()) {
    return true;
  }

  const SemanticProgramBindingFact *entryParamFact = nullptr;
  std::size_t entryParamCount = 0;
  const HirPublishedFacts *hirFacts = currentHirPublishedFacts();
  std::vector<std::size_t> publishedBindingFactIndices;
  publishedBindingFactIndices.reserve(hirFacts->bindingFactIndexByExpr.size());
  for (const auto &[semanticNodeId, entryIndex] : hirFacts->bindingFactIndexByExpr) {
    (void)semanticNodeId;
    if (entryIndex < hirFacts->bindingFactList.size()) {
      publishedBindingFactIndices.push_back(entryIndex);
    }
  }
  std::sort(publishedBindingFactIndices.begin(), publishedBindingFactIndices.end());
  publishedBindingFactIndices.erase(
      std::unique(publishedBindingFactIndices.begin(), publishedBindingFactIndices.end()),
      publishedBindingFactIndices.end());
  for (const std::size_t entryIndex : publishedBindingFactIndices) {
    const auto *entry = &hirFacts->bindingFactList[entryIndex];
    const std::string_view scopePath =
        resolveSemanticProductText(entry->scopePathId, entry->scopePath);
    const std::string_view siteKind =
        resolveSemanticProductText(entry->siteKindId, entry->siteKind);
    if (scopePath != entryDef.fullPath || siteKind != "parameter") {
      continue;
    }
    ++entryParamCount;
    if (entryParamFact == nullptr) {
      entryParamFact = entry;
    }
  }

  if (entryParamCount == 0) {
    if (!entryDef.parameters.empty()) {
      error = "missing semantic-product entry parameter fact: " + entryDef.fullPath;
      return false;
    }
    return true;
  }
  if (entryParamCount != 1) {
    error = "native backend only supports a single array<string> entry parameter";
    return false;
  }
  const std::string_view bindingTypeText = resolveSemanticProductText(
      entryParamFact->bindingTypeTextId, entryParamFact->bindingTypeText);
  if (bindingTypeText != "array<string>") {
    error = "native backend entry parameter must be array<string>";
    return false;
  }

  hasEntryArgsOut = true;
  entryArgsNameOut =
      std::string(resolveSemanticProductText(entryParamFact->nameId, entryParamFact->name));
  return true;
}

} // namespace count_access_internal
} // namespace primec::ir_lowerer
