#include "core/IrLowererFunctionEmitter.h"
#include "calls/IrLowererDirectDefinitionCall.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessClassifiers.h"
#include "core/IrLowererHelpers.h"
#include "pipeline/IrLowererLowerStatementsExprHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;

bool emitInline(const DirectDefinitionCallServices &s,
                const HirExprView &expr,
                const HirDefinitionView &callee,
                const LocalMap &localsIn) {
  return s.keyValue.emitInlineDefinitionCall(expr, callee, localsIn, true);
}

// The stdlib spelling of the experimental vector constructor (`vector<T>(...)` through an alias) is rewritten to the
// canonical constructor definition and inlined.
RuleResult tryEmitExperimentalVectorConstructor(const DirectDefinitionCallServices &s,
                                                const HirExprView &expr,
                                                const LocalMap &localsIn) {
  StatementsExprContext &helpers = s.keyValue.helpers;
  std::string experimentalVectorElementType;
  const bool isCollectionVectorConstructorAlias =
      getExperimentalVectorConstructorElementTypeAlias(expr, experimentalVectorElementType) ||
      getExperimentalVectorConstructorElementTypeAliasFromPath(s.keyValue.resolveExprPath(expr),
                                                               experimentalVectorElementType);
  if (!isCollectionVectorConstructorAlias) {
    return std::nullopt;
  }
  HirBuiltExpr rewrittenVectorCtor = expr.toExpr();
  rewrittenVectorCtor.setName(helpers.experimentalCollectionMemberPath("vector", "vector"));
  rewrittenVectorCtor.mutableNamespacePrefix().clear();
  rewrittenVectorCtor.mutableTemplateArgs() = {experimentalVectorElementType};
  if (HirDefinitionPtr vectorCtor = helpers.resolveDirectHelperDefinition(rewrittenVectorCtor)) {
    return emitInline(s, rewrittenVectorCtor, *vectorCtor, localsIn);
  }
  return std::nullopt;
}

// Picks the definition a call resolves to: the resolver's answer, replaced by the soa helper the semantic product
// names, and otherwise found through the direct helper families by the raw and the resolved path. A call of the
// key-value entry constructor that no definition covers is emitted here (`handled`).
RuleResult resolveDirectCallee(const DirectDefinitionCallServices &s,
                               const HirExprView &expr,
                               const LocalMap &localsIn,
                               const std::string &rawPath,
                               std::string &resolvedExprPath,
                               HirDefinitionPtr &directCallee) {
  StatementsExprContext &helpers = s.keyValue.helpers;
  directCallee = s.resolveDefinitionCall(expr);
  if (const std::string semanticResolvedPath = helpers.resolveSemanticCallTargetPath(expr);
      !semanticResolvedPath.empty() && helpers.isSamePathSoaHelperPath(semanticResolvedPath) &&
      (directCallee == nullptr || !helpers.isSamePathSoaHelperPath(directCallee->fullPath))) {
    if (HirDefinitionPtr semanticSoaHelper =
            helpers.findDirectHelperDefinition(semanticResolvedPath)) {
      directCallee = semanticSoaHelper;
    }
  }
  if (directCallee != nullptr && helpers.isSoaWrapperHelperFamilyPath(rawPath) &&
      !helpers.isSamePathSoaHelperPath(directCallee->fullPath)) {
    if (HirDefinitionPtr preferredSoaWrapper =
            helpers.findDirectSoaWrapperDefinition(expr, rawPath, localsIn)) {
      directCallee = preferredSoaWrapper;
    }
  }
  if (directCallee == nullptr && helpers.hasKeyValueEntryCtorArgs(expr) &&
      helpers.isCanonicalKeyValueHelperFamilyPath(rawPath)) {
    directCallee = helpers.findDirectEntryKeyValueConstructorDefinition(expr);
  }
  if (directCallee == nullptr && helpers.isInternalSoaHelperFamilyPath(rawPath)) {
    directCallee = helpers.findDirectInternalSoaDefinition(rawPath);
  }
  if (directCallee == nullptr && !expr.isMethodCall) {
    directCallee = helpers.findDirectStructDefinition(expr);
  }
  if (directCallee == nullptr &&
      (helpers.isSoaWrapperHelperFamilyPath(rawPath) || helpers.isSamePathSoaHelperPath(rawPath))) {
    directCallee = helpers.findDirectSoaWrapperDefinition(expr, rawPath, localsIn);
  }
  resolvedExprPath = s.keyValue.resolveExprPath(expr);
  if (directCallee == nullptr && helpers.isDirectCollectionHelperPath(rawPath)) {
    directCallee = helpers.findDirectHelperDefinition(rawPath);
  }
  if (directCallee == nullptr && helpers.isCanonicalKeyValueConstructorPath(resolvedExprPath)) {
    directCallee = helpers.findDirectHelperDefinition(resolvedExprPath);
  }
  if (directCallee == nullptr && helpers.isDirectCollectionHelperPath(resolvedExprPath)) {
    directCallee = helpers.findDirectHelperDefinition(resolvedExprPath);
  }
  if (directCallee == nullptr) {
    bool handledBuiltinKeyValueConstructor = false;
    if (!helpers.tryEmitBuiltinKeyValueConstructor(
            expr, resolvedExprPath, handledBuiltinKeyValueConstructor, localsIn)) {
      return false;
    }
    if (handledBuiltinKeyValueConstructor) {
      return true;
    }
  }
  return std::nullopt;
}

// The vector backing definition of `set_field_count` / `set_field_capacity` called on a local, or null.
HirDefinitionPtr findVectorMetadataMethodDefinition(const DirectDefinitionCallServices &s,
                                                    const HirExprView &expr,
                                                    const LocalMap &localsIn) {
  if (expr.args().empty() || (!isSimpleCallName(expr, "set_field_count") &&
                              !isSimpleCallName(expr, "set_field_capacity"))) {
    return nullptr;
  }
  const HirExprView receiver = expr.args().front();
  if (receiver.kind() != HirExprKind::Name) {
    return nullptr;
  }
  auto localIt = localsIn.find(receiver.name());
  if (localIt == localsIn.end()) {
    return nullptr;
  }
  std::string receiverStructPath = localIt->second.structTypeName;
  if (receiverStructPath.empty()) {
    receiverStructPath = s.inferStructExprPath(receiver, localsIn);
  }
  std::vector<std::string> candidates;
  if (s.keyValue.helpers.isCollectionVectorRecordTypePath(receiverStructPath)) {
    candidates.push_back(receiverStructPath + "/" + expr.name());
  }
  candidates.push_back(vectorBackingTypePath() + "/" + expr.name());
  for (const auto &candidate : candidates) {
    auto defIt = s.defMap.find(candidate);
    if (defIt != s.defMap.end() && defIt->second != nullptr) {
      return defIt->second;
    }
  }
  const std::string methodSuffix = "/" + expr.name();
  for (const auto &[candidatePath, candidateDef] : s.defMap) {
    if (candidateDef == nullptr ||
        !s.keyValue.helpers.matchesGeneratedSpecializedType(candidatePath, "vector", "Vector") ||
        !candidatePath.ends_with(methodSuffix)) {
      continue;
    }
    return candidateDef;
  }
  return nullptr;
}

bool isInternalSoaMetadataReceiver(const DirectDefinitionCallServices &s,
                                   const HirExprView &receiver,
                                   const LocalMap &localsIn) {
  std::string structPath = s.inferStructExprPath(receiver, localsIn);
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
  const std::string internalSoaPrefix =
      collection_paths::modulePrefixBare(collection_paths::kInternalSoaStorageFolder);
  if (structPath.rfind(internalSoaPrefix, 0) == 0) {
    structPath.erase(0, internalSoaPrefix.size());
  }
  return structPath == "SoaColumn" || structPath == "SoaFieldView";
}

bool isInternalSoaStorageDefinition(const HirDefinitionView &definition) {
  return definition.fullPath.rfind(
             collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                          collection_paths::kSoaColumnTypeName),
             0) == 0 ||
         definition.fullPath.rfind(collection_paths::memberPath(
                                       collection_paths::kInternalSoaStorageFolder, "SoaFieldView"),
                                   0) == 0;
}

// `field_count` or `field_capacity` when `definition` is that helper of the internal soa storage, else empty.
std::string internalSoaMetadataHelperLeaf(const HirDefinitionView &definition) {
  if (!isInternalSoaStorageDefinition(definition)) {
    return {};
  }
  const size_t leafStart = definition.fullPath.find_last_of('/');
  std::string leaf = leafStart == std::string::npos ? definition.fullPath
                                                    : definition.fullPath.substr(leafStart + 1);
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  if (leaf == "field_count" || leaf == "field_capacity") {
    return leaf;
  }
  return {};
}

bool isInternalSoaMetadataMethodCall(const HirExprView &expr) {
  return expr.isMethodCall && expr.args().size() == 1 &&
         (isSimpleCallName(expr, "field_count") || isSimpleCallName(expr, "field_capacity"));
}

// The read of the field count or capacity slot of an internal soa column or view.
RuleResult tryEmitInternalSoaMetadataRead(const DirectDefinitionCallServices &s,
                                          const HirExprView &expr,
                                          const LocalMap &localsIn,
                                          HirDefinitionPtr directCallee) {
  if (directCallee != nullptr && expr.args().size() == 1) {
    const std::string metadataLeaf = internalSoaMetadataHelperLeaf(*directCallee);
    if (!metadataLeaf.empty() && isInternalSoaMetadataReceiver(s, expr.args().front(), localsIn)) {
      if (!s.keyValue.emitExpr(expr.args().front(), localsIn)) {
        return false;
      }
      const uint64_t slotOffset = metadataLeaf == "field_capacity" ? IrSlotBytes * 2 : IrSlotBytes;
      IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::PushI64, slotOffset);
      IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::LoadIndirect, 0);
      return true;
    }
  }
  const bool hasInternalSoaMetadataCallee =
      directCallee != nullptr && isInternalSoaStorageDefinition(*directCallee);
  if (isInternalSoaMetadataMethodCall(expr) &&
      (isInternalSoaMetadataReceiver(s, expr.args().front(), localsIn) ||
       hasInternalSoaMetadataCallee)) {
    if (!s.keyValue.emitExpr(expr.args().front(), localsIn)) {
      return false;
    }
    const uint64_t slotOffset = isSimpleCallName(expr, "field_count") ? 1ull : 2ull;
    IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::PushI64, slotOffset * IrSlotBytes);
    IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(s.instructions).emit(IrOpcode::LoadIndirect, 0);
    return true;
  }
  return std::nullopt;
}

std::string firstParameterCollectionName(const HirDefinitionView &callee) {
  if (callee.parameters.empty()) {
    return std::string{};
  }
  std::string typeName;
  std::vector<std::string> templateArgs;
  if (!extractFirstBindingTypeTransform(callee.parameters.front(), typeName, templateArgs)) {
    return std::string{};
  }
  return normalizeCollectionBindingTypeName(typeName);
}

// A call of a builtin vector helper (`count`, `capacity`, `at`, `at_unsafe`) that resolved to a user definition of the
// vector family: inlined unless the builtin vector access is meant.
RuleResult tryEmitVectorFamilyHelper(const DirectDefinitionCallServices &s,
                                     const HirExprView &expr,
                                     const LocalMap &localsIn,
                                     const HirDefinitionView &callee) {
  StatementsExprContext &helpers = s.keyValue.helpers;
  std::string vectorHelperName;
  const bool isMaterializableVectorMetadataReceiver =
      resolveVectorHelperAliasName(expr, vectorHelperName) && expr.args().size() == 1 &&
      expr.args().front().kind() == HirExprKind::Call && !expr.args().front().isFieldAccess &&
      helpers.resolveDirectHelperDefinition(expr.args().front()) != nullptr &&
      (vectorHelperName == "count" || vectorHelperName == "capacity");
  const bool isExplicitVectorMetadataHelper =
      resolveVectorHelperAliasName(expr, vectorHelperName) && expr.args().size() == 1 &&
      (vectorHelperName == "count" || vectorHelperName == "capacity");
  if (isExplicitVectorMetadataHelper && firstParameterCollectionName(callee) == "map") {
    return emitInline(s, expr, callee, localsIn);
  }
  const bool isDirectVectorBuiltin =
      (helpers.resolveBuiltinAccessName(expr, vectorHelperName) && expr.args().size() == 2 &&
       (vectorHelperName == "at" || vectorHelperName == "at_unsafe")) ||
      isMaterializableVectorMetadataReceiver || isExplicitVectorMetadataHelper;
  if (!isDirectVectorBuiltin) {
    return emitInline(s, expr, callee, localsIn);
  }
  return std::nullopt;
}

// A call whose definition is known: struct constructors and the soa, array and vector helper families are inlined,
// then the key-value paths get their turn.
RuleResult tryEmitResolvedCallee(const DirectDefinitionCallServices &s,
                                 const HirExprView &expr,
                                 const LocalMap &localsIn,
                                 const HirDefinitionView &callee,
                                 const std::string &rawPath,
                                 const std::string &resolvedExprPath) {
  StatementsExprContext &helpers = s.keyValue.helpers;
  if (!expr.args().empty() && definitionFirstParameterIsStruct(s.resolveStructTypeName, callee) &&
      isWrapperReturnedKeyValueAccessCall(expr.args().front(), s.keyValue)) {
    s.error = "struct parameter type mismatch";
    return false;
  }
  if (isStructDefinition(callee)) {
    return emitInline(s, expr, callee, localsIn);
  }
  if (!isInternalSoaMetadataMethodCall(expr) &&
      callee.fullPath.rfind(
          collection_paths::modulePrefix(collection_paths::kInternalSoaStorageFolder), 0) == 0 &&
      helpers.isInternalSoaHelperFamilyPath(callee.fullPath)) {
    return emitInline(s, expr, callee, localsIn);
  }
  const bool isVisibleSamePathSoaHelper = helpers.isSamePathSoaHelperPath(rawPath) &&
                                          helpers.isDirectHelperDefinitionFamily(expr, callee);
  const bool isResolvedSoaWrapperHelper = helpers.isSoaWrapperHelperFamilyPath(callee.fullPath);
  if (isResolvedSoaWrapperHelper || isVisibleSamePathSoaHelper) {
    return emitInline(s, expr, callee, localsIn);
  }
  if ((primec::collection_helpers::isRootedArrayPath(rawPath) ||
       primec::collection_helpers::isRootedArrayPath(resolvedExprPath) ||
       primec::collection_helpers::isRootedArrayPath(callee.fullPath)) &&
      helpers.isDirectHelperDefinitionFamily(expr, callee)) {
    return emitInline(s, expr, callee, localsIn);
  }
  if ((rawPath.rfind(collectionMemberRoot("vector"), 0) == 0 ||
       rawPath.rfind(vectorBackingMemberRoot(), 0) == 0 ||
       callee.fullPath.rfind(collectionMemberRoot("vector"), 0) == 0 ||
       callee.fullPath.rfind(vectorBackingMemberRoot(), 0) == 0) &&
      helpers.isDirectHelperDefinitionFamily(expr, callee)) {
    if (const RuleResult vectorResult = tryEmitVectorFamilyHelper(s, expr, localsIn, callee);
        vectorResult.has_value()) {
      return vectorResult;
    }
  }
  switch (tryLowerKeyValueDirectCall(
      expr, localsIn, callee, rawPath, resolvedExprPath, s.keyValue, s.error)) {
  case KeyValueCallResult::Failed:
    return false;
  case KeyValueCallResult::Emitted:
    return true;
  case KeyValueCallResult::NotThisKind:
    break;
  }
  return std::nullopt;
}

} // namespace

bool definitionFirstParameterIsStruct(
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const HirDefinitionView &callee) {
  if (callee.parameters.empty()) {
    return false;
  }
  std::string typeName;
  std::vector<std::string> templateArgs;
  if (!extractFirstBindingTypeTransform(callee.parameters.front(), typeName, templateArgs) ||
      !templateArgs.empty()) {
    return false;
  }
  std::string resolvedStructPath;
  return resolveStructTypeName(typeName, callee.namespacePrefix, resolvedStructPath);
}

std::optional<bool> tryLowerDirectDefinitionCall(const DirectDefinitionCallServices &services,
                                                 const HirExprView &expr,
                                                 const LocalMap &localsIn) {
  if (expr.isMethodCall) {
    return std::nullopt;
  }
  const std::string rawPath = services.keyValue.helpers.resolveDirectHelperPath(expr);
  if (const RuleResult ctorResult = tryEmitExperimentalVectorConstructor(services, expr, localsIn);
      ctorResult.has_value()) {
    return ctorResult;
  }
  HirDefinitionPtr directCallee = nullptr;
  std::string resolvedExprPath;
  if (const RuleResult calleeResult =
          resolveDirectCallee(services, expr, localsIn, rawPath, resolvedExprPath, directCallee);
      calleeResult.has_value()) {
    return calleeResult;
  }
  if (HirDefinitionPtr vectorMetadataMethod =
          findVectorMetadataMethodDefinition(services, expr, localsIn)) {
    return emitInline(services, expr, *vectorMetadataMethod, localsIn);
  }
  if (const RuleResult soaResult =
          tryEmitInternalSoaMetadataRead(services, expr, localsIn, directCallee);
      soaResult.has_value()) {
    return soaResult;
  }
  if (directCallee != nullptr && isStructDefinition(*directCallee) &&
      !isStructConstructorCallShape(expr)) {
    directCallee = nullptr;
  }
  if (directCallee == nullptr) {
    return std::nullopt;
  }
  return tryEmitResolvedCallee(services, expr, localsIn, *directCallee, rawPath, resolvedExprPath);
}

} // namespace primec::ir_lowerer
