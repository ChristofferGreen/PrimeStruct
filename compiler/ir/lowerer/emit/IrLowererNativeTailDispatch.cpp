#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "calls/IrLowererCallHelpers.h"

#include "access/IrLowererCountAccessClassifiers.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace primec::ir_lowerer {
using count_access_detail::isVectorCountTarget;

namespace {

std::string resolveNativeTailCallPathWithoutFallbackProbes(const HirExprView &expr) {
  if (!expr.name().empty() && expr.name().front() == '/') {
    return expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    std::string scoped = expr.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    return scoped + "/" + expr.name();
  }
  return expr.name();
}

const StdlibSurfaceMetadata *nativeTailVectorHelperMetadata() {
  return vectorHelperSurfaceMetadata();
}

const StdlibSurfaceMetadata *nativeTailKeyValueHelperMetadata() {
  return keyValueHelperSurfaceMetadata();
}

bool semanticSurfaceMatches(std::optional<StdlibSurfaceId> surfaceId,
                            const StdlibSurfaceMetadata *metadata) {
  return surfaceId.has_value() && metadata != nullptr && *surfaceId == metadata->id;
}

const SemanticProgramQueryFact *findSourceQueryFact(const HirExprView &expr) {
  if (!hasHirPublishedFacts()) {
    return nullptr;
  }
  std::vector<std::pair<int, int>> sourcePositions;
  if (expr.sourceLine != 0 && expr.sourceColumn != 0) {
    sourcePositions.emplace_back(expr.sourceLine, expr.sourceColumn);
  }
  if (!expr.args().empty() && expr.args().front().sourceLine != 0 &&
      expr.args().front().sourceColumn != 0) {
    sourcePositions.emplace_back(expr.args().front().sourceLine, expr.args().front().sourceColumn);
  }
  const auto matchesCallName = [&](const SemanticProgramQueryFact &queryFact) {
    const std::string_view callName = queryFact.callNameId != InvalidSymbolId
                                          ? hirString(queryFact.callNameId)
                                          : std::string_view(queryFact.callName);
    return callName == expr.name() || (!expr.sourceName().empty() && callName == expr.sourceName());
  };
  const auto &bySourcePosition = hirQueryFactIndicesBySourcePosition();
  if (!bySourcePosition.empty()) {
    // Buckets keep publication order; the lowest matching index across both positions equals
    // the first hit of a full scan. Facts without a source position are never indexed.
    std::size_t best = hirQueryFacts().size();
    for (const auto &sourcePosition : sourcePositions) {
      const auto bucket = bySourcePosition.find(
          makeQueryFactSourcePositionKey(sourcePosition.first, sourcePosition.second));
      if (bucket == bySourcePosition.end()) {
        continue;
      }
      for (const std::size_t index : bucket->second) {
        if (index < best && matchesCallName(hirQueryFacts()[index])) {
          best = index;
          break;
        }
      }
    }
    return best < hirQueryFacts().size() ? &hirQueryFacts()[best] : nullptr;
  }
  for (const auto &queryFact : hirQueryFacts()) {
    const bool sameSourcePosition =
        std::any_of(sourcePositions.begin(), sourcePositions.end(),
                    [&](const auto &sourcePosition) {
                      return queryFact.sourceLine == sourcePosition.first &&
                             queryFact.sourceColumn == sourcePosition.second;
                    });
    if (sameSourcePosition && matchesCallName(queryFact)) {
      return &queryFact;
    }
  }
  return nullptr;
}

bool resolvePublishedNativeTailHelperName(const HirExprView &expr,
                                          StdlibSurfaceId surfaceId,
                                          std::string &helperNameOut) {
  if (resolvePublishedSemanticStdlibSurfaceMemberName(expr, surfaceId, helperNameOut)) {
    return true;
  }
  if (resolvePublishedStdlibSurfaceMemberName(
          resolveNativeTailCallPathWithoutFallbackProbes(expr),
          surfaceId,
          helperNameOut)) {
    return true;
  }
  const SemanticProgramQueryFact *queryFact = findSourceQueryFact(expr);
  if (queryFact == nullptr || queryFact->resolvedPathId == InvalidSymbolId) {
    return false;
  }
  return resolvePublishedStdlibSurfaceMemberName(
      hirString(queryFact->resolvedPathId), surfaceId, helperNameOut);
}

bool resolvePublishedNativeTailVectorHelperName(const HirExprView &expr,
                                                std::string &helperNameOut) {
  const auto *metadata = nativeTailVectorHelperMetadata();
  return metadata != nullptr &&
         resolvePublishedNativeTailHelperName(expr, metadata->id, helperNameOut);
}

bool resolvePublishedNativeTailKeyValueHelperName(const HirExprView &expr,
                                                  std::string &helperNameOut) {
  const auto *metadata = nativeTailKeyValueHelperMetadata();
  return metadata != nullptr &&
         resolvePublishedNativeTailHelperName(expr, metadata->id, helperNameOut);
}

std::string nativeTailKeyValueHelperPath(std::string_view helperName) {
  const auto *metadata = nativeTailKeyValueHelperMetadata();
  if (metadata == nullptr) {
    return {};
  }
  return stdlibSurfaceCanonicalHelperPath(metadata->id, helperName);
}

bool isCanonicalPublishedNativeTailVectorHelperPath(std::string_view path) {
  const auto *metadata = nativeTailVectorHelperMetadata();
  return metadata != nullptr &&
         isCanonicalPublishedStdlibSurfaceHelperPath(path, metadata->id);
}

bool isCanonicalPublishedNativeTailKeyValueHelperPath(std::string_view path) {
  const auto *metadata = nativeTailKeyValueHelperMetadata();
  return metadata != nullptr &&
         isCanonicalPublishedStdlibSurfaceHelperPath(path, metadata->id);
}

bool hasCanonicalNativeTailKeyValueHelperPrefix(std::string_view text) {
  const auto *metadata = nativeTailKeyValueHelperMetadata();
  if (metadata == nullptr || metadata->canonicalPath.empty()) {
    return false;
  }
  auto hasPrefix = [&](std::string_view root) {
    return text.size() > root.size() && text.rfind(root, 0) == 0 &&
           text[root.size()] == '/';
  };
  if (hasPrefix(metadata->canonicalPath)) {
    return true;
  }
  std::string_view unrooted = metadata->canonicalPath;
  if (!unrooted.empty() && unrooted.front() == '/') {
    unrooted.remove_prefix(1);
  }
  return hasPrefix(unrooted);
}

bool semanticDirectCallMatchesVectorHelperSurface(const HirExprView &expr) {
  return semanticSurfaceMatches(findHirDirectCallStdlibSurfaceId(expr),
                                nativeTailVectorHelperMetadata());
}

bool isExplicitDirectKeyValueCountContainsTryAtCall(const HirExprView &expr) {
  if (expr.isMethodCall || expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string helperName;
  return resolvePublishedNativeTailKeyValueHelperName(expr, helperName) &&
         (helperName == "count" || helperName == "contains" || helperName == "tryAt");
}

bool isKeyValueReadHelperName(std::string_view helperName) {
  return collection_helpers::isCountHelperName(helperName) ||
         collection_helpers::isContainsHelperName(helperName) ||
         collection_helpers::isTryAtHelperName(helperName);
}

bool importPathCoversNativeTailTarget(const std::string &importPath,
                                      const std::string &targetPath) {
  if (importPath.empty() || importPath.front() != '/') {
    return false;
  }
  if (importPath == targetPath) {
    return true;
  }
  if (importPath.size() >= 2 &&
      importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
    const std::string prefix = importPath.substr(0, importPath.size() - 2);
    return targetPath == prefix || targetPath.rfind(prefix + "/", 0) == 0;
  }
  return false;
}

bool isExplicitDirectVectorCountCall(const HirExprView &expr) {
  if (expr.isMethodCall || expr.kind() != Expr::Kind::Call) {
    return false;
  }
  std::string helperName;
  if (!resolvePublishedNativeTailVectorHelperName(expr, helperName) || helperName != "count") {
    return false;
  }
  return true;
}

bool isNamedArgumentVectorTemporary(const HirExprView &expr) {
  if (expr.kind() != Expr::Kind::Call || !hasNamedArguments(expr.argNames())) {
    return false;
  }
  std::string collectionName;
  return getBuiltinCollectionName(expr, collectionName) &&
         collectionName == "vector";
}

bool isExplicitDirectSoaAccessCall(const HirExprView &expr) {
  if (expr.isMethodCall || expr.kind() != Expr::Kind::Call) {
    return false;
  }
  const std::string rawPath = resolveNativeTailCallPathWithoutFallbackProbes(expr);
  return rawPath == collection_helpers::kRootedSoaGet ||
         rawPath == collection_helpers::kCanonicalSoaGet ||
         rawPath == collection_helpers::kCanonicalSoaGet ||
         rawPath == collection_helpers::kRootedSoaGetRef ||
         rawPath == collection_helpers::kCanonicalSoaGetRef ||
         rawPath == collection_helpers::kCanonicalSoaGetRef;
}

bool hasSemanticKeyValueAccessHelperDefinition(
    std::string_view accessName) {
  if (!hasHirPublishedFacts() || (accessName != "at" && accessName != "at_unsafe")) {
    return false;
  }
  const std::string canonicalPath = nativeTailKeyValueHelperPath(accessName);
  const std::string canonicalRefPath = nativeTailKeyValueHelperPath(
      std::string(accessName) + "_ref");
  if (canonicalPath.empty() || canonicalRefPath.empty()) {
    return false;
  }
  auto importsKeyValueHelpers = [&](const std::vector<std::string> &imports) {
    for (const std::string &importPath : imports) {
      if (importPathCoversNativeTailTarget(importPath, canonicalPath) ||
          importPathCoversNativeTailTarget(importPath, canonicalRefPath)) {
        return true;
      }
    }
    return false;
  };
  if (importsKeyValueHelpers(hirImportTexts(true)) ||
      importsKeyValueHelpers(hirImportTexts(false))) {
    return true;
  }
  for (const auto &definition : hirDefinitions()) {
    std::string path = definition.fullPath;
    const size_t leafStart = path.find_last_of('/');
    const size_t generatedSuffix =
        path.find("__", leafStart == std::string::npos ? 0 : leafStart + 1);
    if (generatedSuffix != std::string::npos) {
      path.erase(generatedSuffix);
    }
    if (path == canonicalPath || path == canonicalRefPath) {
      return true;
    }
  }
  return false;
}

bool hasSemanticRootDefinition(const std::string &path) {
  if (!hasHirPublishedFacts()) {
    return false;
  }
  for (const auto &definition : hirDefinitions()) {
    if (definition.fullPath == path) {
      return true;
    }
  }
  return false;
}

const SemanticProgramQueryFact *findSourceKeyValueAccessAliasQueryFact(const HirExprView &expr) {
  if (!hasHirPublishedFacts()) {
    return nullptr;
  }
  if (hasHirPublishedFacts()) {
    if (const auto *queryFact = findHirQueryFact(expr); queryFact != nullptr) {
      return queryFact;
    }
  }
  return findSourceQueryFact(expr);
}

bool isStringReturningKeyValueAccessAlias(const HirExprView &expr) {
  const auto *queryFact = findSourceKeyValueAccessAliasQueryFact(expr);
  if (queryFact == nullptr || queryFact->resolvedPathId == InvalidSymbolId) {
    return false;
  }
  const std::string resolvedPath = std::string(hirString(queryFact->resolvedPathId));
  std::string accessName;
  if (!getBuiltinArrayAccessName(expr, accessName) ||
      (accessName != "at" && accessName != "at_unsafe")) {
    return false;
  }
  if (resolvedPath != "/" + accessName &&
      resolvedPath != nativeTailKeyValueHelperPath(accessName)) {
    return false;
  }
  const std::string queryType = trimTemplateTypeText(std::string(
      queryFact->queryTypeTextId != InvalidSymbolId ? hirString(queryFact->queryTypeTextId)
                                                    : std::string_view(queryFact->queryTypeText)));
  const std::string bindingType =
      trimTemplateTypeText(std::string(queryFact->bindingTypeTextId != InvalidSymbolId
                                           ? hirString(queryFact->bindingTypeTextId)
                                           : std::string_view(queryFact->bindingTypeText)));
  return queryType == "string" || collection_helpers::isCollectionFamilyRoot(queryType, collection_helpers::CollectionFamily::String) ||
         bindingType == "string" || collection_helpers::isCollectionFamilyRoot(bindingType, collection_helpers::CollectionFamily::String);
}

bool hasExplicitStdKeyValueSourceSpelling(const HirExprView &expr) {
  return hasCanonicalNativeTailKeyValueHelperPrefix(expr.name()) ||
         hasCanonicalNativeTailKeyValueHelperPrefix(expr.namespacePrefix());
}

} // namespace

bool isKeyValueContainsHelperName(const HirExprView &expr);
bool isKeyValueTryAtHelperName(const HirExprView &expr);
bool isVectorTarget(const HirExprView &expr, const LocalMap &localsIn);
bool isSoaVectorTarget(const HirExprView &expr, const LocalMap &localsIn);

std::string resolveNativeTailSemanticText(SymbolId textId, const std::string &fallback) {
  if (textId != InvalidSymbolId) {
    const std::string_view resolved = hirString(textId);
    if (!resolved.empty()) {
      return std::string(resolved);
    }
  }
  return fallback;
}

std::optional<bool> classifyNativeTailVectorTargetType(std::string typeText) {
  typeText = trimTemplateTypeText(std::move(typeText));
  if (typeText.empty()) {
    return std::nullopt;
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(typeText, base, argText)) {
    const std::string normalizedType =
        normalizeCollectionBindingTypeName(typeText);
    if (normalizedType == "vector") {
      return true;
    }
    return false;
  }

  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  if (base == "Reference" || base == "Pointer") {
    std::vector<std::string> args;
    if (!splitTemplateArgs(argText, args) || args.size() != 1) {
      return false;
    }
    return classifyNativeTailVectorTargetType(args.front());
  }
  return base == "vector";
}

std::optional<bool> classifyNativeTailSemanticVectorTarget(const HirExprView &target) {
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || target.semanticNodeId == 0) {
    return std::nullopt;
  }
  if (const auto *collectionFact = findHirCollectionSpecialization(target)) {
    const std::string family = normalizeCollectionBindingTypeName(resolveNativeTailSemanticText(
        collectionFact->collectionFamilyId, collectionFact->collectionFamily));
    return family == "vector";
  }
  if (std::string factTypeText; findHirBindingFactTypeText(target, factTypeText) ||
                                findHirLocalAutoTypeText(target, factTypeText)) {
    return classifyNativeTailVectorTargetType(
        resolveNativeTailSemanticText(InvalidSymbolId, factTypeText));
  }
  if (const auto *queryFact = findHirQueryFact(target)) {
    const auto classifyQueryType = [&](SymbolId typeId, const std::string &typeText) {
      return classifyNativeTailVectorTargetType(resolveNativeTailSemanticText(typeId, typeText));
    };
    if (auto classified =
            classifyQueryType(queryFact->queryTypeTextId, queryFact->queryTypeText);
        classified.has_value()) {
      return classified;
    }
    if (auto classified =
            classifyQueryType(queryFact->bindingTypeTextId, queryFact->bindingTypeText);
        classified.has_value()) {
      return classified;
    }
    if (auto classified = classifyQueryType(queryFact->receiverBindingTypeTextId,
                                            queryFact->receiverBindingTypeText);
        classified.has_value()) {
      return classified;
    }
    return false;
  }
  return std::nullopt;
}

UnsupportedNativeCallResult emitUnsupportedNativeCallDiagnosticImpl(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, std::string &)> &tryGetPrintBuiltinName,
    std::string &error) {
  const auto isBareSimpleCountLikeCall = [&](std::string_view helperName) {
    return expr.kind() == Expr::Kind::Call && !expr.isMethodCall &&
           expr.namespacePrefix().empty() &&
           isSimpleCallName(expr, std::string(helperName).c_str()) && expr.args().size() == 1;
  };
  const auto isDiagnosticVectorTarget = [&](const HirExprView &target) {
    if (const auto semanticTarget = classifyNativeTailSemanticVectorTarget(target);
        semanticTarget.has_value()) {
      return *semanticTarget;
    }
    return isVectorTarget(target, localsIn);
  };
  const auto isDiagnosticPublishedVectorMetadataTarget = [&](const HirExprView &target) {
    if (const auto semanticTarget = classifyNativeTailSemanticVectorTarget(target);
        semanticTarget.has_value()) {
      return *semanticTarget;
    }
    return isVectorTarget(target, localsIn) || isSoaVectorTarget(target, localsIn);
  };
  const auto diagnosticTargetName = [&]() {
    if (expr.args().empty()) {
      return std::string("<none>");
    }
    if (!expr.args().front().name().empty()) {
      return expr.args().front().name();
    }
    return std::string("<expr>");
  };
  std::string publishedVectorHelperName;
  const std::string directHelperPath =
      resolveNativeTailCallPathWithoutFallbackProbes(expr);
  const auto isRemovedCollectionMetadataAlias = [&](std::string_view helperName) {
    if (expr.kind() != Expr::Kind::Call || expr.isMethodCall) {
      return false;
    }
    auto matchesCollectionRoot = [&](std::string_view collectionName) {
      const std::string unrooted =
          std::string(collectionName) + "/" + std::string(helperName);
      return directHelperPath == unrooted || directHelperPath == "/" + unrooted;
    };
    return matchesCollectionRoot("vector") ||
           matchesCollectionRoot("array") ||
           matchesCollectionRoot("soa");
  };
  const bool hasPublishedVectorMetadataPath =
      expr.kind() == Expr::Kind::Call && !expr.isMethodCall && expr.args().size() == 1 &&
      resolvePublishedNativeTailVectorHelperName(expr, publishedVectorHelperName) &&
      (isCanonicalPublishedNativeTailVectorHelperPath(directHelperPath) ||
       semanticDirectCallMatchesVectorHelperSurface(expr));
  const bool isPublishedVectorMetadataCall =
      hasHirPublishedFacts() && hasPublishedVectorMetadataPath;
  if (isPublishedVectorMetadataCall &&
      publishedVectorHelperName == "count") {
    if (isDiagnosticPublishedVectorMetadataTarget(expr.args().front())) {
      return UnsupportedNativeCallResult::NotHandled;
    }
    error = "count requires array, vector, map, or string target (target=" +
            diagnosticTargetName() + ")";
    return UnsupportedNativeCallResult::Error;
  }
  if (isPublishedVectorMetadataCall &&
      publishedVectorHelperName == "capacity") {
    if (isDiagnosticPublishedVectorMetadataTarget(expr.args().front())) {
      return UnsupportedNativeCallResult::NotHandled;
    }
    error = "capacity requires vector target";
    return UnsupportedNativeCallResult::Error;
  }
  if (hasPublishedVectorMetadataPath &&
      (publishedVectorHelperName == "count" ||
       publishedVectorHelperName == "capacity")) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (isRemovedCollectionMetadataAlias("count") ||
      isRemovedCollectionMetadataAlias("capacity")) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (isBareSimpleCountLikeCall("count") && !isDiagnosticVectorTarget(expr.args().front())) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (isBareSimpleCountLikeCall("capacity") && !isDiagnosticVectorTarget(expr.args().front())) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (!expr.isMethodCall &&
      count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "count") &&
      expr.args().size() == 1 && isDiagnosticVectorTarget(expr.args().front())) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (!expr.isMethodCall &&
      count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "count")) {
    if (expr.name() == "/count" && expr.namespacePrefix().empty() && expr.args().size() == 1 &&
        expr.args().front().kind() != Expr::Kind::Call &&
        !isDiagnosticVectorTarget(expr.args().front())) {
      return UnsupportedNativeCallResult::NotHandled;
    }
    error = "count requires array, vector, map, or string target (target=" +
            diagnosticTargetName() + ")";
    return UnsupportedNativeCallResult::Error;
  }
  if (!expr.isMethodCall &&
      count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "capacity") &&
      expr.args().size() == 1 && isDiagnosticVectorTarget(expr.args().front())) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (!expr.isMethodCall &&
      count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "capacity") &&
      expr.args().size() == 1 && expr.args().front().kind() == Expr::Kind::Call) {
    return UnsupportedNativeCallResult::NotHandled;
  }
  if (!expr.isMethodCall &&
      count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "capacity")) {
    error = "capacity requires vector target";
    return UnsupportedNativeCallResult::Error;
  }

  std::string printBuiltinName;
  if (tryGetPrintBuiltinName(expr, printBuiltinName)) {
    error = printBuiltinName + " is only supported as a statement in the native backend";
    return UnsupportedNativeCallResult::Error;
  }

  return UnsupportedNativeCallResult::NotHandled;
}

UnsupportedNativeCallResult emitUnsupportedNativeCallDiagnostic(
    const HirExprView &expr,
    const std::function<bool(const HirExprView &, std::string &)> &tryGetPrintBuiltinName,
    std::string &error) {
  static const LocalMap emptyLocals;
  return emitUnsupportedNativeCallDiagnostic(expr, emptyLocals, tryGetPrintBuiltinName, error);
}

UnsupportedNativeCallResult emitUnsupportedNativeCallDiagnostic(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, std::string &)> &tryGetPrintBuiltinName,
    std::string &error) {
  return ([&]() {
    return emitUnsupportedNativeCallDiagnosticImpl(expr, localsIn, tryGetPrintBuiltinName, error);
  })();
}

NativeCallTailDispatchResult
tryEmitNativeCallTailDispatchWithLocals(const HirExprView &expr,
                                        const LocalMap &localsIn,
                                        const NativeCallTailDispatchHooks &hooks,
                                        std::string &error) {
  const auto &tryGetMathBuiltinName = hooks.tryGetMathBuiltinName;
  const auto &isSupportedMathBuiltinName = hooks.isSupportedMathBuiltinName;
  const auto &isArrayCountCall = hooks.isArrayCountCall;
  const auto &isVectorCapacityCall = hooks.isVectorCapacityCall;
  const auto &isStringCountCall = hooks.isStringCountCall;
  const auto &isEntryArgsName = hooks.isEntryArgsName;
  const auto &resolveStringTableTarget = hooks.resolveStringTableTarget;
  const size_t stringTableCount = hooks.stringTableCount;
  const auto &emitExpr = hooks.emitExpr;
  const auto &resolveCallCollectionPairTypeInfo = hooks.resolveCallCollectionPairTypeInfo;
  const auto &resolveCallArrayVectorAccessTargetInfo = hooks.resolveCallArrayVectorAccessTargetInfo;
  const auto &tryGetPrintBuiltinName = hooks.tryGetPrintBuiltinName;
  const auto &inferExprKind = hooks.inferExprKind;
  const auto &allocTempLocal = hooks.allocTempLocal;
  const auto &emitStringIndexOutOfBounds = hooks.emitStringIndexOutOfBounds;
  const auto &emitMapKeyNotFound = hooks.emitMapKeyNotFound;
  const auto &emitArrayIndexOutOfBounds = hooks.emitArrayIndexOutOfBounds;
  const auto &instructionCount = hooks.instructionCount;
  const auto &emitInstruction = hooks.emitInstruction;
  const auto &patchInstructionImm = hooks.patchInstructionImm;
  (void)emitMapKeyNotFound;

  std::string mathName;
  if (tryGetMathBuiltinName(expr, mathName) && !isSupportedMathBuiltinName(mathName)) {
    error = "native backend does not support math builtin: " + mathName;
    return NativeCallTailDispatchResult::Error;
  }
  std::string directKeyValueReadHelperName;
  if (!expr.isMethodCall &&
      resolvePublishedNativeTailKeyValueHelperName(expr, directKeyValueReadHelperName) &&
      isKeyValueReadHelperName(directKeyValueReadHelperName)) {
    return NativeCallTailDispatchResult::NotHandled;
  }
  if (!isExplicitDirectVectorCountCall(expr) && !expr.isMethodCall &&
      count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "count") &&
      expr.args().size() == 1 && !isNamedArgumentVectorTemporary(expr.args().front())) {
    if (isVectorCountTarget(expr.args().front(), localsIn)) {
      return NativeCallTailDispatchResult::NotHandled;
    }
  }
  if (!expr.isMethodCall && expr.args().size() == 1) {
    const std::string directHelperPath =
        resolveNativeTailCallPathWithoutFallbackProbes(expr);
    const bool isExplicitVectorMetadataCall =
        directHelperPath == collection_helpers::kCanonicalVectorCount ||
        directHelperPath == "std/collections/vector/count" ||
        directHelperPath == collection_helpers::kCanonicalVectorCapacity ||
        directHelperPath == "std/collections/vector/capacity" ||
        directHelperPath == collection_helpers::kRootedVectorCount ||
        directHelperPath == "vector/count" ||
        directHelperPath == collection_helpers::kRootedVectorCapacity ||
        directHelperPath == "vector/capacity";
    if (isExplicitVectorMetadataCall &&
        (expr.args().front().kind() == Expr::Kind::Call ||
         ([&]() {
           return resolveCollectionPairTypeInfo(
               expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
         })()
             .isKeyValueTarget)) {
      return NativeCallTailDispatchResult::NotHandled;
    }
  }
  // TODO-7977: the HIR answer says a call result such as `make_vec()` is no vector target, so
  // `vectorCount<Noisy>(make_vec())` prints 0. The three classifiers below answer together (a mix of the HIR and the
  // AST answer fails `ir lowerer call helpers dispatch native call tail orchestration`), so all keep the AST path.
  const auto countAccessResult = tryEmitCountAccessCall(
      expr,
      localsIn,
      isArrayCountCall,
      isVectorCapacityCall,
      isStringCountCall,
      isEntryArgsName,
      [&](const HirExprView &targetExpr, const LocalMap &targetLocals) {
        if (withoutHirProduct([&]() {
              return resolveCollectionPairTypeInfo(
                  targetExpr, targetLocals, restoringHirProduct(resolveCallCollectionPairTypeInfo));
            }).isKeyValueTarget) {
          return true;
        }
        return withoutHirProduct([&]() {
                 return resolveArrayVectorAccessTargetInfo(
                     targetExpr,
                     targetLocals,
                     restoringHirProduct(resolveCallArrayVectorAccessTargetInfo));
               })
            .isArrayOrVectorTarget;
      },
      [&](const HirExprView &targetExpr, const LocalMap &targetLocals) {
        const auto targetInfo = withoutHirProduct([&]() {
          return resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              restoringHirProduct(resolveCallArrayVectorAccessTargetInfo));
        });
        return targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget;
      },
      [&](const HirExprView &targetExpr, const LocalMap &targetLocals) {
        const auto targetInfo = withoutHirProduct([&]() {
          return resolveArrayVectorAccessTargetInfo(
              targetExpr,
              targetLocals,
              restoringHirProduct(resolveCallArrayVectorAccessTargetInfo));
        });
        return targetInfo.isArrayOrVectorTarget && targetInfo.isVectorTarget;
      },
      inferExprKind,
      resolveStringTableTarget,
      emitExpr,
      emitInstruction,
      error);
  if (countAccessResult == CountAccessCallEmitResult::Emitted) {
    return NativeCallTailDispatchResult::Emitted;
  }
  if (countAccessResult == CountAccessCallEmitResult::Error) {
    return NativeCallTailDispatchResult::Error;
  }

  if (expr.isMethodCall && expr.args().size() == 1 &&
      (isSimpleCallName(expr, "count") || resolveNativeTailCallPathWithoutFallbackProbes(expr) ==
                                              collection_helpers::kRootedStringCount)) {
    const Expr &target = expr.args().front();
    if ((target.kind() == Expr::Kind::Name || target.kind() == Expr::Kind::StringLiteral) &&
        inferExprKind(target, localsIn) == LocalInfo::ValueKind::String) {
      if (!emitExpr(target, localsIn)) {
        return NativeCallTailDispatchResult::Error;
      }
      emitInstruction(IrOpcode::LoadStringLength, 0);
      return NativeCallTailDispatchResult::Emitted;
    }
  }

  if (expr.args().size() == 1 &&
      (count_access_detail::isUnqualifiedCollectionBuiltinName(expr, "count") ||
       isSimpleCallName(expr, "count") ||
       resolveNativeTailCallPathWithoutFallbackProbes(expr) ==
           collection_helpers::kRootedStringCount)) {
    const Expr &target = expr.args().front();
    std::string accessName;
    if (target.kind() == Expr::Kind::Call && target.sourceIsMethodCall &&
        target.args().size() == 2 && getBuiltinArrayAccessName(target, accessName) &&
        accessName == "at_unsafe") {
      return NativeCallTailDispatchResult::NotHandled;
    }
  }

  const auto unsupportedCallResult =
      emitUnsupportedNativeCallDiagnosticImpl(expr, localsIn, tryGetPrintBuiltinName, error);
  if (unsupportedCallResult == UnsupportedNativeCallResult::Error) {
    return NativeCallTailDispatchResult::Error;
  }

  std::string accessName;
  if (isExplicitDirectKeyValueCountContainsTryAtCall(expr) && !expr.args().empty() &&
      ([&]() {
        return resolveCollectionPairTypeInfo(
            expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
      })()
          .isKeyValueTarget) {
    return NativeCallTailDispatchResult::NotHandled;
  }
  const bool hasBuiltinArrayAccessName =
      getBuiltinArrayAccessName(expr, accessName);
  // TODO-5302 round 10: a bare `at`/`at_unsafe` call on a raw primitive
  // array/vector local (`LocalInfo::Kind::Array`/`Kind::Vector`, not a
  // struct-boxed collection value) this deep in native tail dispatch needs
  // either a semantic product (to resolve overrides, key-value vs.
  // array/vector receiver shape, and published helper surfaces - see the
  // `semanticProgram`-consulting helpers below) or a real
  // `resolveCallArrayVectorAccessTargetInfo` classifier corroborating the
  // raw local, or else even a well-formed access call cannot be told apart
  // from a malformed one purely from `LocalInfo`. Every real compiled
  // program supplies at least the semantic product:
  // `IrLowererLower.cpp` hard-errors before lowering when it is null. Both
  // are only ever null together when this function is invoked directly
  // through one of its narrower public overloads with defaulted
  // `nullptr`/empty arguments - which only this function's own unit tests
  // do for this exact raw-array/vector-local receiver shape (confirmed: no
  // production caller reaches those overloads). Scoping to a raw
  // Array/Vector receiver specifically (rather than every access call
  // reaching this point with no semantic program) leaves every other
  // receiver shape this function already resolves without semantics -
  // e.g. a struct-boxed experimental-vector local via a generated direct
  // helper path - untouched.
  if (hasBuiltinArrayAccessName && !hasHirPublishedFacts() &&
      !resolveCallArrayVectorAccessTargetInfo && !expr.args().empty() &&
      expr.args().front().kind() == Expr::Kind::Name) {
    const auto receiverIt = localsIn.find(expr.args().front().name());
    if (receiverIt != localsIn.end() &&
        (receiverIt->second.kind == LocalInfo::Kind::Array ||
         receiverIt->second.kind == LocalInfo::Kind::Vector)) {
      return NativeCallTailDispatchResult::NotHandled;
    }
  }
  std::string publishedVectorAccessName;
  const std::string directHelperPath =
      resolveNativeTailCallPathWithoutFallbackProbes(expr);
  const bool hasPublishedVectorAccessName =
      !expr.isMethodCall &&
      resolvePublishedNativeTailVectorHelperName(expr, publishedVectorAccessName) &&
      (publishedVectorAccessName == "at" || publishedVectorAccessName == "at_unsafe") &&
      (isCanonicalPublishedNativeTailVectorHelperPath(directHelperPath) ||
       semanticDirectCallMatchesVectorHelperSurface(expr));
  if (!hasBuiltinArrayAccessName && hasPublishedVectorAccessName) {
    accessName = publishedVectorAccessName;
  }
  if (hasBuiltinArrayAccessName || hasPublishedVectorAccessName) {
    const bool isCollectionPairAccessName =
        collection_helpers::isAtHelperName(accessName) ||
        collection_helpers::isAtUnsafeHelperName(accessName);
    if (expr.isMethodCall && isCollectionPairAccessName && !expr.args().empty() &&
        accessName != "at" && accessName != "at_unsafe" &&
        ([&]() {
          return resolveCollectionPairTypeInfo(
              expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
        })()
            .isKeyValueTarget) {
      return NativeCallTailDispatchResult::NotHandled;
    }
    const bool isMethodCallTempReceiver = expr.isMethodCall && !expr.args().empty() &&
                                          expr.args().front().kind() == Expr::Kind::Call &&
                                          (accessName == "at" || accessName == "at_unsafe");
    const bool isKeyValueMethodTempReceiver =
        isMethodCallTempReceiver &&
        ([&]() {
          return resolveCollectionPairTypeInfo(
              expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
        })()
            .isKeyValueTarget;
    if (isMethodCallTempReceiver && !isKeyValueMethodTempReceiver) {
      return NativeCallTailDispatchResult::NotHandled;
    }
    // TODO-7970: the HIR answer drops a copy of the element that the AST answer makes (hsk1_tutor `peekAt`); until the
    // output change is accepted this call keeps the AST path.
    const auto arrayVectorTargetInfo = !expr.args().empty() ? withoutHirProduct([&]() {
      return resolveArrayVectorAccessTargetInfo(
          expr.args().front(),
          localsIn,
          restoringHirProduct(resolveCallArrayVectorAccessTargetInfo));
    })
                                                            : ArrayVectorAccessTargetInfo{};
    std::string explicitHelperName;
    const bool isExplicitVectorAccessCall =
        !expr.isMethodCall &&
        resolvePublishedNativeTailVectorHelperName(expr, explicitHelperName) &&
        (isCanonicalPublishedNativeTailVectorHelperPath(directHelperPath) ||
         semanticDirectCallMatchesVectorHelperSurface(expr)) &&
        (explicitHelperName == "at" || explicitHelperName == "at_unsafe");
    const bool isPublishedVectorAtUnsafeImplementationCall =
        !expr.isMethodCall && explicitHelperName == "at_unsafe" &&
        !isCanonicalPublishedNativeTailVectorHelperPath(directHelperPath) &&
        !semanticDirectCallMatchesVectorHelperSurface(expr);
    const bool isDirectExperimentalVectorAtUnsafeImplementationCall =
        !expr.isMethodCall &&
        accessName == "at_unsafe" &&
        (directHelperPath.rfind(vectorBackingMemberRoot(), 0) == 0 ||
         directHelperPath.rfind(vectorBackingMemberRoot(false), 0) == 0);
    if (((isExplicitVectorAccessCall && explicitHelperName == "at_unsafe") ||
         isPublishedVectorAtUnsafeImplementationCall ||
         isDirectExperimentalVectorAtUnsafeImplementationCall) &&
        arrayVectorTargetInfo.isVectorTarget) {
      return NativeCallTailDispatchResult::NotHandled;
    }
    if ((isExplicitDirectSoaAccessCall(expr) ||
         (expr.isMethodCall &&
          (collection_helpers::isGetHelperName(accessName)))) &&
        arrayVectorTargetInfo.isSoaVector) {
      return NativeCallTailDispatchResult::NotHandled;
    }
    const bool isExplicitKeyValueAccessCall =
        !expr.isMethodCall &&
        resolvePublishedNativeTailKeyValueHelperName(expr, explicitHelperName) &&
        (collection_helpers::isAtHelperName(explicitHelperName) ||
         collection_helpers::isAtUnsafeHelperName(explicitHelperName));
    const bool isExplicitKeyValueAccessMethodCall =
        expr.isMethodCall &&
        resolvePublishedNativeTailKeyValueHelperName(expr, explicitHelperName) &&
        (collection_helpers::isAtHelperName(explicitHelperName) ||
         collection_helpers::isAtUnsafeHelperName(explicitHelperName));
    const std::string explicitKeyValueAccessMethodPath =
        isCanonicalPublishedNativeTailKeyValueHelperPath(directHelperPath)
            ? directHelperPath
            : nativeTailKeyValueHelperPath(explicitHelperName);
    if (isExplicitKeyValueAccessMethodCall &&
        !hirKeyValueAccessHelperKeepsBuiltinReturn(explicitKeyValueAccessMethodPath)) {
      return NativeCallTailDispatchResult::NotHandled;
    }
    const auto isKeyValueArgsPackAccessReceiver = [&](const HirExprView &receiver) {
      const auto isKeyValueArgsPackAccessReceiverImpl = [&](const HirExprView &candidate,
                                                            const auto &self) -> bool {
        if (candidate.kind() == Expr::Kind::Call && isSimpleCallName(candidate, "dereference") &&
            candidate.args().size() == 1) {
          return self(candidate.args().front(), self);
        }
        const auto accessTargetInfo = ([&]() {
          return resolveArrayVectorAccessTargetInfo(
              candidate, localsIn, resolveCallArrayVectorAccessTargetInfo);
        })();
        return accessTargetInfo.isArgsPackTarget &&
               (accessTargetInfo.isKeyValueTarget ||
                accessTargetInfo.isWrappedKeyValueTarget);
      };
      return isKeyValueArgsPackAccessReceiverImpl(receiver,
                                                  isKeyValueArgsPackAccessReceiverImpl);
    };
    if (isExplicitKeyValueAccessCall && !expr.args().empty() &&
        expr.args().front().kind() == Expr::Kind::Call) {
      const auto keyValueTargetInfo = ([&]() {
        return resolveCollectionPairTypeInfo(
            expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
      })();
      if (!keyValueTargetInfo.isKeyValueTarget ||
          !isKeyValueArgsPackAccessReceiver(expr.args().front())) {
        return NativeCallTailDispatchResult::NotHandled;
      }
    }
    if (isExplicitKeyValueAccessCall && !expr.args().empty()) {
      const auto keyValueTargetInfo = ([&]() {
        return resolveCollectionPairTypeInfo(
            expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
      })();
      if (keyValueTargetInfo.isKeyValueTarget &&
          (expr.args().front().kind() != Expr::Kind::Call ||
           !isKeyValueArgsPackAccessReceiver(expr.args().front()))) {
        return NativeCallTailDispatchResult::NotHandled;
      }
    }
    if (expr.args().size() != 2) {
      error = accessName + " requires exactly two arguments";
      return NativeCallTailDispatchResult::Error;
    }
    if (!expr.isMethodCall && expr.namespacePrefix().empty() &&
        (expr.name() == "at" || expr.name() == "at_unsafe") && !isExplicitKeyValueAccessCall &&
        !hasSemanticKeyValueAccessHelperDefinition(accessName)) {
      const auto keyValueTargetInfo = ([&]() {
        return resolveCollectionPairTypeInfo(
            expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
      })();
      if (keyValueTargetInfo.isKeyValueTarget && hasSemanticRootDefinition("/" + expr.name())) {
        // The program's own root `at` / `at_unsafe` takes the map: an ordinary call.
        return NativeCallTailDispatchResult::NotHandled;
      }
      if (keyValueTargetInfo.isKeyValueTarget) {
        const std::string helperPath = nativeTailKeyValueHelperPath(accessName);
        error = "unknown call target: " + helperPath;
        return NativeCallTailDispatchResult::Error;
      }
    }
    if (!expr.isMethodCall && !expr.args().empty()) {
      const auto keyValueTargetInfo = ([&]() {
        return resolveCollectionPairTypeInfo(
            expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
      })();
      if (keyValueTargetInfo.isKeyValueTarget &&
          (isStringReturningKeyValueAccessAlias(expr) ||
           (expr.name().find('/') == std::string::npos &&
            !hasExplicitStdKeyValueSourceSpelling(expr) &&
            !hirKeyValueAccessHelperKeepsBuiltinReturn(
                nativeTailKeyValueHelperPath(accessName))))) {
        return NativeCallTailDispatchResult::NotHandled;
      }
    }
    if ((accessName == "at" || accessName == "at_unsafe") && expr.args().size() == 2) {
      const auto keyValueTargetInfo = ([&]() {
        return resolveCollectionPairTypeInfo(
            expr.args().front(), localsIn, resolveCallCollectionPairTypeInfo);
      })();
      if (keyValueTargetInfo.isKeyValueTarget) {
        if (keyValueTargetInfo.structTypeName.empty() ||
            isKeyValueStorageStructPath(keyValueTargetInfo.structTypeName)) {
          return NativeCallTailDispatchResult::NotHandled;
        }
        if (!emitKeyValueLookupAccess(accessName,
                                      keyValueTargetInfo.keyValueKeyKind,
                                      keyValueTargetInfo.structTypeName,
                                      expr.args().front(),
                                      expr.args()[1],
                                      localsIn,
                                      allocTempLocal,
                                      emitExpr,
                                      resolveStringTableTarget,
                                      inferExprKind,
                                      emitMapKeyNotFound,
                                      instructionCount,
                                      emitInstruction,
                                      patchInstructionImm,
                                      error)) {
          return NativeCallTailDispatchResult::Error;
        }
        return NativeCallTailDispatchResult::Emitted;
      }
    }
    if (expr.isMethodCall &&
        (accessName == "at" || accessName == "at_unsafe") &&
        arrayVectorTargetInfo.isVectorTarget &&
        !arrayVectorTargetInfo.isSoaVector &&
        !arrayVectorTargetInfo.isKeyValueTarget) {
      // A record-boxed receiver (a struct `Value` local, not a raw
      // primitive `Kind::Vector` local) can never be lowered through the
      // primitive builtin array-access pattern below - that pattern reads
      // `ptrLocal`/`indexLocal` off a raw vector-pointer local, which a
      // struct value simply does not have. Defer unconditionally so the
      // real method-call/inlining path handles it, regardless of whether
      // semantic product information is available to name an explicit
      // override target (see TODO-4628's resolution note on the
      // wrong-element-value bug this exact mix-up produced previously).
      if (arrayVectorTargetInfo.isStructBoxedRecordTarget) {
        return NativeCallTailDispatchResult::NotHandled;
      }
      const std::string methodResolvedPath = findHirMethodCallTarget(expr);
      if (!methodResolvedPath.empty() &&
          !hirKeyValueAccessHelperKeepsBuiltinReturn(methodResolvedPath)) {
        return NativeCallTailDispatchResult::NotHandled;
      }
    }
    // A same-path user definition overriding the canonical
    // /std/collections/vector/at(_unsafe) direct-call helper must win over
    // the builtin raw array/vector access below, exactly like the
    // method-call form just above - otherwise a struct-returning
    // override's call sites get the builtin scalar-element access pattern
    // instead of the user's own body, corrupting the IR for any
    // subsequent struct handling (see TODO-4804).
    if (!expr.isMethodCall &&
        (accessName == "at" || accessName == "at_unsafe") &&
        arrayVectorTargetInfo.isVectorTarget &&
        !arrayVectorTargetInfo.isSoaVector &&
        !arrayVectorTargetInfo.isKeyValueTarget) {
      const std::string directResolvedPath = findHirDirectCallTarget(expr);
      if (!directResolvedPath.empty() &&
          !hirKeyValueAccessHelperKeepsBuiltinReturn(directResolvedPath)) {
        return NativeCallTailDispatchResult::NotHandled;
      }
    }
    // The direct-call spelling of a record-boxed stdlib Vector receiver (`at(v, i)`, `v[i]`) goes to the real
    // `at` like the method-call form above: the builtin access below loads one slot as the element, which is
    // not the element of a struct.
    if (!expr.isMethodCall && arrayVectorTargetInfo.isStructBoxedRecordTarget &&
        (accessName == "at" || accessName == "at_unsafe") && arrayVectorTargetInfo.isVectorTarget &&
        !arrayVectorTargetInfo.isSoaVector && !arrayVectorTargetInfo.isKeyValueTarget &&
        findHirDirectCallTarget(expr) ==
            std::string(accessName == "at" ? collection_helpers::kCanonicalVectorAt
                                           : collection_helpers::kCanonicalVectorAtUnsafe)) {
      return NativeCallTailDispatchResult::NotHandled;
    }
    if (!emitBuiltinArrayAccess(accessName,
                                expr.args()[0],
                                expr.args()[1],
                                localsIn,
                                resolveStringTableTarget,
                                stringTableCount,
                                resolveCallArrayVectorAccessTargetInfo,
                                inferExprKind,
                                isEntryArgsName,
                                allocTempLocal,
                                emitExpr,
                                emitStringIndexOutOfBounds,
                                emitArrayIndexOutOfBounds,
                                instructionCount,
                                emitInstruction,
                                patchInstructionImm,
                                error)) {
      return NativeCallTailDispatchResult::Error;
    }
    return NativeCallTailDispatchResult::Emitted;
  }

  return NativeCallTailDispatchResult::NotHandled;
}

} // namespace primec::ir_lowerer
