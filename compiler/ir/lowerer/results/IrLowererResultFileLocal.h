#pragma once

// Helpers shared by the IrLowererResultHelpers*.cpp units (split out of
// IrLowererResultHelpers.cpp without changes, ticket).
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "results/IrLowererResultInternal.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "inference/IrLowererLowerInferenceBaseKindHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/StdlibSurfaceRegistry.h"
#include <algorithm>
#include <optional>
#include <string_view>
#include <vector>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace result_helpers_file_local {

inline bool isResultBuiltinCall(const HirExprView &expr, const std::string &name, size_t argCount) {
  return expr.kind() == HirExprKind::Call && expr.name() == name &&
         expr.args().size() == argCount && !expr.args().empty() &&
         expr.args().front().kind() == HirExprKind::Name && expr.args().front().name() == "Result";
}

inline void assignSemanticResultError(std::string *errorOut, const std::string &message) {
  if (errorOut != nullptr && errorOut->empty()) {
    *errorOut = message;
  }
}

inline std::string describeSemanticResultCall(const HirExprView &expr) {
  return expr.name().empty() ? "<call>" : expr.name();
}

inline std::string resolveScopedExprPath(const HirExprView &expr) {
  if (expr.name().empty()) {
    return {};
  }
  if (!expr.namespacePrefix().empty()) {
    return expr.namespacePrefix() + "/" + expr.name();
  }
  return expr.name();
}

inline bool isSemanticFileHandleTypeText(const std::string &typeText) {
  std::string base;
  std::string args;
  return splitTemplateTypeName(trimTemplateTypeText(typeText), base, args) &&
         normalizeCollectionBindingTypeName(base) == "File";
}

inline bool applySemanticResultValueTypeText(const std::string &valueTypeText, ResultExprInfo &out) {
  const std::string trimmedValueType = trimTemplateTypeText(valueTypeText);
  if (trimmedValueType.empty()) {
    return false;
  }
  out.valueCollectionKind = LocalInfo::Kind::Value;
  out.valueKind = LocalInfo::ValueKind::Unknown;
  out.valueMapKeyKind = LocalInfo::ValueKind::Unknown;
  out.valueIsFileHandle = false;
  out.valueStructType.clear();
  if (resolveSupportedResultCollectionType(
          trimmedValueType, out.valueCollectionKind, out.valueKind, &out.valueMapKeyKind)) {
    return true;
  }
  if (isSemanticFileHandleTypeText(trimmedValueType)) {
    out.valueKind = LocalInfo::ValueKind::Int64;
    out.valueIsFileHandle = true;
    return true;
  }
  const auto *containerErrorMetadata =
      findStdlibSurfaceMetadata(StdlibSurfaceId::CollectionsContainerErrorHelpers);
  if (containerErrorMetadata != nullptr &&
      stdlibSurfaceMatchesSpelling(*containerErrorMetadata, trimmedValueType)) {
    out.valueStructType = std::string(containerErrorMetadata->canonicalPath);
    return true;
  }
  if (trimmedValueType == "ImageError" ||
      trimmedValueType == "/std/image/ImageError") {
    out.valueStructType = "/std/image/ImageError";
    return true;
  }
  if (trimmedValueType == "GfxError" ||
      trimmedValueType == "/std/gfx/GfxError" ||
      trimmedValueType == "/std/gfx/experimental/GfxError") {
    out.valueStructType = trimmedValueType == "/std/gfx/experimental/GfxError"
                              ? "/std/gfx/experimental/GfxError"
                              : "/std/gfx/GfxError";
    return true;
  }
  out.valueKind = valueKindFromTypeName(trimmedValueType);
  if (out.valueKind != LocalInfo::ValueKind::Unknown) {
    return true;
  }
  out.valueStructType = trimmedValueType;
  if (!out.valueStructType.empty() && out.valueStructType.front() != '/') {
    out.valueStructType.insert(out.valueStructType.begin(), '/');
  }
  return true;
}

inline bool applySemanticPublishedResultSumTypeText(const std::string &typeText,
                                                    ResultExprInfo &out) {
  if (!hasHirPublishedFacts()) {
    return false;
  }
  std::string normalizedType = trimTemplateTypeText(typeText);
  if (!normalizedType.empty() && normalizedType.front() != '/') {
    normalizedType.insert(normalizedType.begin(), '/');
  }
  if (normalizedType.rfind("/std/result/Result__", 0) != 0) {
    return false;
  }

  const SemanticProgramSumVariantMetadata *okVariant = nullptr;
  const SemanticProgramSumVariantMetadata *errorVariant = nullptr;
  for (const auto &variant : hirSumVariantMetadata()) {
    if (variant.sumPath != normalizedType) {
      continue;
    }
    if (variant.variantName == "ok") {
      okVariant = &variant;
    } else if (variant.variantName == "error") {
      errorVariant = &variant;
    }
  }
  if (errorVariant == nullptr || !errorVariant->hasPayload) {
    return false;
  }

  out = ResultExprInfo{};
  out.isResult = true;
  out.hasValue = okVariant != nullptr && okVariant->hasPayload;
  out.errorType = trimTemplateTypeText(errorVariant->payloadTypeText);
  if (!out.hasValue) {
    return true;
  }
  return applySemanticResultValueTypeText(okVariant->payloadTypeText, out);
}

inline bool applySemanticResultTypeText(const std::string &typeText,
                                 ResultExprInfo &out,
                                 bool allowPointerLikeResultTarget = false) {
  const std::string trimmedType = trimTemplateTypeText(typeText);
  bool resultHasValue = false;
  LocalInfo::ValueKind resultValueKind = LocalInfo::ValueKind::Unknown;
  std::string resultErrorType;
  if (!parseResultTypeName(trimmedType, resultHasValue, resultValueKind, resultErrorType)) {
    if (applySemanticPublishedResultSumTypeText(trimmedType, out)) {
      return true;
    }
    if (!allowPointerLikeResultTarget) {
      return false;
    }
    std::string pointerBase;
    std::string pointerArgText;
    if (!splitTemplateTypeName(trimmedType, pointerBase, pointerArgText)) {
      return false;
    }
    pointerBase = trimTemplateTypeText(pointerBase);
    if (pointerBase != "Reference" && pointerBase != "/Reference" &&
        pointerBase != "Pointer" && pointerBase != "/Pointer") {
      return false;
    }
    return applySemanticResultTypeText(pointerArgText, out, false);
  }
  out = ResultExprInfo{};
  out.isResult = true;
  out.hasValue = resultHasValue;
  out.valueKind = resultValueKind;
  out.errorType = resultErrorType;
  if (!resultHasValue || resultValueKind != LocalInfo::ValueKind::Unknown) {
    return true;
  }

  std::string base;
  std::string argText;
  std::vector<std::string> resultArgs;
  if (!splitTemplateTypeName(trimmedType, base, argText) ||
      !splitTemplateArgs(argText, resultArgs) || resultArgs.size() != 2) {
    return true;
  }
  return applySemanticResultValueTypeText(resultArgs.front(), out);
}

inline std::string resolveSemanticResultFactText(const std::string &text, SymbolId textId) {
  if (textId != InvalidSymbolId) {
    std::string resolvedText = std::string(hirString(textId));
    if (!resolvedText.empty()) {
      return trimTemplateTypeText(resolvedText);
    }
  }
  return trimTemplateTypeText(text);
}

inline std::string resolveSemanticQueryResultValueTypeText(
    const SemanticProgramQueryFact &queryFact) {
  return resolveSemanticResultFactText(
      queryFact.resultValueType,
      queryFact.resultValueTypeId);
}

inline bool applySemanticQueryFactResultInfo(const HirExprView &expr,
                                             std::string *errorOut,
                                             ResultExprInfo &out) {
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || expr.semanticNodeId == 0) {
    return false;
  }
  const auto *queryFact = findHirQueryFact(expr);
  if (queryFact == nullptr) {
    assignSemanticResultError(
        errorOut, "missing semantic-product query fact: " + describeSemanticResultCall(expr));
    return false;
  }
  if (!queryFact->hasResultType) {
    assignSemanticResultError(
        errorOut, "incomplete semantic-product query fact: " + describeSemanticResultCall(expr));
    return false;
  }
  out.isResult = true;
  out.hasValue = queryFact->resultTypeHasValue;
  out.errorType = resolveSemanticQueryResultErrorTypeText(*queryFact);
  if (!out.hasValue) {
    return true;
  }
  if (!applySemanticResultValueTypeText(resolveSemanticQueryResultValueTypeText(*queryFact), out)) {
    assignSemanticResultError(
        errorOut, "incomplete semantic-product query fact: " + describeSemanticResultCall(expr));
    return false;
  }
  return true;
}

inline bool resolveSemanticQueryResultInfoWithPresence(const HirExprView &expr,
                                                       std::string *errorOut,
                                                       ResultExprInfo &out,
                                                       bool &hasSemanticQueryOut,
                                                       bool allowPointerLikeResultTarget = false) {
  hasSemanticQueryOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || expr.semanticNodeId == 0) {
    return false;
  }
  const auto *queryFact = findHirQueryFact(expr);
  if (queryFact == nullptr) {
    hasSemanticQueryOut = true;
    assignSemanticResultError(
        errorOut, "missing semantic-product query fact: " + describeSemanticResultCall(expr));
    return false;
  }
  hasSemanticQueryOut = true;
  if (!queryFact->hasResultType) {
    if (allowPointerLikeResultTarget) {
      const std::string bindingTypeText =
          resolveSemanticResultFactText(queryFact->bindingTypeText, queryFact->bindingTypeTextId);
      if (!bindingTypeText.empty() && applySemanticResultTypeText(bindingTypeText, out, true)) {
        return true;
      }
      const std::string queryTypeText =
          resolveSemanticResultFactText(queryFact->queryTypeText, queryFact->queryTypeTextId);
      if (!queryTypeText.empty() && applySemanticResultTypeText(queryTypeText, out, true)) {
        return true;
      }
    }
    return false;
  }
  out.isResult = true;
  out.hasValue = queryFact->resultTypeHasValue;
  out.errorType = resolveSemanticQueryResultErrorTypeText(*queryFact);
  if (!out.hasValue) {
    return true;
  }
  if (!applySemanticResultValueTypeText(resolveSemanticQueryResultValueTypeText(*queryFact), out)) {
    assignSemanticResultError(
        errorOut, "incomplete semantic-product query fact: " + describeSemanticResultCall(expr));
    return false;
  }
  return true;
}

inline bool
resolveSemanticBindingResultInfoWithPresence(const HirExprView &expr,
                                             ResultExprInfo &out,
                                             bool &hasSemanticBindingOut,
                                             bool allowPointerLikeResultTarget = false) {
  hasSemanticBindingOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || expr.semanticNodeId == 0) {
    return false;
  }
  if (std::string factTypeText; findHirBindingFactTypeText(expr, factTypeText) ||
                                findHirLocalAutoTypeText(expr, factTypeText)) {
    hasSemanticBindingOut = true;
    return applySemanticResultTypeText(factTypeText, out, allowPointerLikeResultTarget);
  }
  return false;
}

inline bool needsSemanticQueryResultValueMetadata(const HirExprView &expr,
                                                  const ResultExprInfo &out) {
  return hasHirPublishedFacts() && hasHirPublishedFacts() && expr.semanticNodeId != 0 &&
         out.valueKind == LocalInfo::ValueKind::Unknown &&
         out.valueCollectionKind == LocalInfo::Kind::Value &&
         out.valueMapKeyKind == LocalInfo::ValueKind::Unknown && out.valueStructType.empty() &&
         !out.valueIsFileHandle;
}

inline bool validateInternedSemanticTextMetadata(SymbolId textId,
                                                 std::string_view expectedText,
                                                 std::string_view factLabel,
                                                 std::string_view fieldLabel,
                                                 const std::string &displayName,
                                                 std::string &error) {
  if (textId == InvalidSymbolId) {
    return true;
  }
  const std::string_view resolvedText = hirString(textId);
  if (resolvedText.empty()) {
    error = "missing semantic-product " + std::string(factLabel) + " " +
            std::string(fieldLabel) + " id: " + displayName;
    return false;
  }
  if (!expectedText.empty() && resolvedText != expectedText) {
    error = "stale semantic-product " + std::string(factLabel) + " " +
            std::string(fieldLabel) + " metadata: " + displayName;
    return false;
  }
  return true;
}

inline bool isRootBuiltinCountQueryPath(std::string_view path) {
  return path == "count" || path == "/count";
}

inline bool isCoreBuiltinCountTargetPath(std::string_view path) {
  return path == collection_helpers::kRootedArrayCount || path == collection_helpers::kRootedStringCount;
}

inline bool isQueryOwnedBuiltinCountTargetMatch(std::string_view queryCallName,
                                         std::string_view queryResolvedPath,
                                         std::string_view publishedTargetPath) {
  return queryCallName == "count" &&
         ((isRootBuiltinCountQueryPath(queryResolvedPath) &&
           isCoreBuiltinCountTargetPath(publishedTargetPath)) ||
          (isCoreBuiltinCountTargetPath(queryResolvedPath) &&
           isRootBuiltinCountQueryPath(publishedTargetPath)));
}

inline bool isInternalSoaStorageQueryTargetMatch(std::string_view queryCallName,
                                          std::string_view queryResolvedPath,
                                          std::string_view publishedTargetPath) {
  const std::string internalSoaStoragePrefix =
      collection_paths::modulePrefix(collection_paths::kInternalSoaStorageFolder);
  return (queryCallName == "storage" || queryCallName == "field_count" ||
          queryCallName == "field_capacity" || queryCallName == "set_field_count" ||
          queryCallName == "set_field_capacity") &&
         queryResolvedPath.rfind(internalSoaStoragePrefix, 0) == 0 &&
         publishedTargetPath.rfind(internalSoaStoragePrefix, 0) == 0;
}

} // namespace result_helpers_file_local
} // namespace primec::ir_lowerer
