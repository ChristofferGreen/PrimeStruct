#pragma once

// Helpers of the semantic-product coverage checks of IrLowererSemanticProductCoverage.cpp.
#include "core/IrLowererSemanticTypeRef.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "SemanticProductCoverage.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererHelpers.h"
#include "SemanticProductFacts.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace semantic_product_coverage_helpers {

inline bool
resolveSpecializedExperimentalSoaVectorStructPathFromTypeText(const std::string &typeText,
                                                              std::string &structPathOut) {
  structPathOut.clear();

  std::string normalized = trimTemplateTypeText(typeText);
  if (!normalized.empty() && normalized.front() != '/') {
    normalized.insert(normalized.begin(), '/');
  }
  if (soa_paths::isExperimentalColumnarVectorSpecializedTypePath(normalized)) {
    structPathOut = normalized;
    return true;
  }
  std::string base;
  std::string argList;
  if (!splitTemplateTypeName(normalized, base, argList)) {
    return false;
  }

  const std::string normalizedBase =
      normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
  if (normalizedBase != "soa" || argList.empty()) {
    return false;
  }

  std::vector<std::string> templateArgs;
  if (!splitTemplateArgs(argList, templateArgs) || templateArgs.size() != 1) {
    return false;
  }

  std::string normalizedArg = trimTemplateTypeText(templateArgs.front());
  if (!normalizedArg.empty() && normalizedArg.front() == '/') {
    normalizedArg.erase(normalizedArg.begin());
  }

  structPathOut = specializedExperimentalSoaVectorStructPathForElementType(normalizedArg);
  return true;
}

inline std::string describeBindingSite(const std::string &scopePath,
                                const std::string &siteKind,
                                const Expr &expr) {
  const std::string displayName = expr.name().empty() ? "<unnamed>" : expr.name();
  return scopePath + " -> " + siteKind + " " + displayName;
}

inline bool requiresSemanticBindingFact(const SemanticProgram *semanticProgram,
                                 const Expr &expr) {
  return semanticProgram != nullptr && expr.semanticNodeId != 0;
}



inline std::string resolveSemanticBindingFactTypeText(
    const SemanticProgram *semanticProgram,
    const SemanticProgramBindingFact &bindingFact) {
  return resolveSemanticProductTypeText(
      semanticProgram, bindingFact.bindingTypeText, bindingFact.bindingTypeTextId);
}

inline std::string resolveSemanticCollectionSpecializationText(
    const SemanticProgram *semanticProgram, const std::string &text, SymbolId textId) {
  return resolveSemanticProductTypeText(semanticProgram, text, textId);
}

// The validation reads the syntax tree it checks the product against, so this reads the transforms of the `Expr`
// itself: the first one that spells a type (as `extractFirstBindingTypeTransform` finds it).
inline bool isLocalAutoBindingCandidate(const Expr &expr) {
  for (const auto &transform : expr.transforms()) {
    if (transform.name == "effects" || transform.name == "capabilities" ||
        isBindingQualifierName(transform.name) || !transform.arguments.empty()) {
      continue;
    }
    return trimTemplateTypeText(transform.name) == "auto";
  }
  return true;
}

inline std::string compactTypeTextForComparison(const std::string &typeText) {
  std::string compact;
  for (unsigned char ch : trimTemplateTypeText(typeText)) {
    if (std::isspace(ch) == 0) {
      compact.push_back(static_cast<char>(ch));
    }
  }
  return compact;
}

inline bool semanticTypeTextsMatchForLocalAuto(const std::string &localAutoTypeText,
                                        const std::string &bindingTypeText) {
  const std::string localAutoType = compactTypeTextForComparison(localAutoTypeText);
  const std::string bindingType = compactTypeTextForComparison(bindingTypeText);
  if (localAutoType == bindingType) {
    return true;
  }
  const LocalInfo::ValueKind localAutoKind = valueKindFromTypeName(localAutoType);
  const LocalInfo::ValueKind bindingKind = valueKindFromTypeName(bindingType);
  return localAutoKind != LocalInfo::ValueKind::Unknown &&
         bindingKind != LocalInfo::ValueKind::Unknown &&
         localAutoKind == bindingKind;
}

inline std::string_view stripResolvedPathSpecializationSuffix(std::string_view path) {
  const std::size_t lastSlash = path.rfind('/');
  if (lastSlash == std::string_view::npos) {
    return path;
  }
  std::size_t marker = path.size();
  while (marker > lastSlash) {
    const std::size_t specializationMarker = path.rfind("__t", marker - 1);
    const std::size_t overloadMarker = path.rfind("__ov", marker - 1);
    const bool specializationInLeaf =
        specializationMarker != std::string_view::npos && specializationMarker > lastSlash;
    const bool overloadInLeaf =
        overloadMarker != std::string_view::npos && overloadMarker > lastSlash;
    if (!specializationInLeaf && !overloadInLeaf) {
      break;
    }
    if (specializationInLeaf && (!overloadInLeaf || specializationMarker > overloadMarker)) {
      marker = specializationMarker;
      continue;
    }
    marker = overloadMarker;
  }
  return marker == path.size() ? path : path.substr(0, marker);
}

struct ExpectedCollectionSpecialization {
  std::string family;
  std::vector<std::string> templateArgs;
};

struct ExpectedArrayExtent {
  std::string elementTypeText;
  bool isReference = false;
};

inline std::string normalizeExpectedCollectionTemplateArg(std::string arg) {
  arg = trimTemplateTypeText(arg);
  std::string base;
  std::string templateArgText;
  if (splitTemplateTypeName(arg, base, templateArgText)) {
    return arg;
  }
  arg = normalizeCollectionBindingTypeName(arg);
  if (arg == "i8" || arg == "i16" || arg == "u16" || arg == "u32") {
    // The semantic product keeps the narrow name; the slot kind these share with `i32` and `i64` would rename it.
    return arg;
  }
  const LocalInfo::ValueKind valueKind = valueKindFromTypeName(arg);
  const std::string normalizedValueType = typeNameForValueKind(valueKind);
  return normalizedValueType.empty() ? arg : normalizedValueType;
}

inline bool extractExpectedArrayExtent(std::string typeText,
                                       ExpectedArrayExtent &out,
                                       bool isReference = false,
                                       const SemanticProgram *semanticProgram = nullptr,
                                       TypeId typeId = InvalidTypeId) {
  typeText = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(typeText));
  if (typeText.empty()) {
    return false;
  }

  std::string base;
  std::string argText;
  if (!splitSemanticTypeRef(typeId, typeText, base, argText)) {
    return false;
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  argText = trimTemplateTypeText(argText);
  if (base == "Reference") {
    return extractExpectedArrayExtent(
        argText, out, true, semanticProgram, semanticTypeRefArgId(typeId, typeText, 0));
  }
  if (base != "array") {
    return false;
  }

  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args) || args.size() != 1) {
    return false;
  }
  out.elementTypeText = normalizeExpectedCollectionTemplateArg(args.front());
  out.isReference = isReference;
  return true;
}

inline bool extractExpectedCollectionSpecialization(std::string typeText,
                                             ExpectedCollectionSpecialization &out) {
  typeText = unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(typeText));
  if (typeText.empty()) {
    return false;
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(typeText, base, argText)) {
    return false;
  }

  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  argText = trimTemplateTypeText(argText);
  if (base == "Reference" || base == "Pointer") {
    return extractExpectedCollectionSpecialization(argText, out);
  }
  if (base != "vector" && base != "map" && base != "soa") {
    return false;
  }

  std::vector<std::string> args;
  if (!argText.empty()) {
    if (!splitTemplateArgs(argText, args)) {
      args = {argText};
    }
    for (auto &arg : args) {
      arg = normalizeExpectedCollectionTemplateArg(arg);
    }
  }
  out = ExpectedCollectionSpecialization{base, std::move(args)};
  return true;
}

inline bool collectionSpecializationMatchesExpected(
    const SemanticProgramCollectionSpecialization &entry,
    const ExpectedCollectionSpecialization &expected) {
  if (entry.collectionFamily != expected.family) {
    return false;
  }
  if ((expected.family == "vector" || expected.family == "soa") &&
      !expected.templateArgs.empty()) {
    return entry.elementTypeText == expected.templateArgs.front();
  }
  if (expected.family == "map" && expected.templateArgs.size() == 2) {
    return entry.keyTypeText == expected.templateArgs[0] &&
           entry.valueTypeText == expected.templateArgs[1];
  }
  return true;
}

inline std::string resolveSemanticTextOrFallback(const SemanticProgram &semanticProgram,
                                          SymbolId textId,
                                          const std::string &fallback) {
  if (textId != InvalidSymbolId) {
    const std::string_view resolved =
        semanticProgramResolveCallTargetString(semanticProgram, textId);
    if (!resolved.empty()) {
      return std::string(resolved);
    }
  }
  return fallback;
}

inline bool arrayExtentBindingSiteRequiresFact(std::string_view siteKind,
                                        bool isReference) {
  if (siteKind == "local") {
    return !isReference;
  }
  return siteKind == "parameter" && isReference;
}

inline std::string expectedArrayExtentSiteKind(std::string_view bindingSiteKind,
                                        bool isReference) {
  if (bindingSiteKind == "local") {
    return isReference ? "local-reference" : "local-value";
  }
  if (bindingSiteKind == "parameter") {
    return isReference ? "parameter-reference" : "parameter-value";
  }
  return std::string(bindingSiteKind);
}

inline std::string describeArrayExtentSite(const std::string &scopePath,
                                    std::string_view siteKind,
                                    std::string_view targetName) {
  const std::string displayName =
      targetName.empty() ? std::string("<unnamed>") : std::string(targetName);
  return scopePath + " -> " + std::string(siteKind) + " " + displayName;
}

inline std::string arrayExtentBindingResolvedPath(std::string_view scopePath,
                                           std::string_view bindingName) {
  if (scopePath.empty() || bindingName.empty()) {
    return {};
  }
  if (bindingName.front() == '/') {
    return std::string(bindingName);
  }
  std::string normalizedScope(scopePath);
  if (!normalizedScope.empty() && normalizedScope.front() != '/') {
    normalizedScope.insert(normalizedScope.begin(), '/');
  }
  if (!normalizedScope.empty() && normalizedScope.back() != '/') {
    normalizedScope.push_back('/');
  }
  normalizedScope.append(bindingName);
  return normalizedScope;
}

inline std::optional<int64_t> arrayExtentSignedLiteralValue(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Literal || expr.isUnsigned) {
    return std::nullopt;
  }
  if (expr.intWidth == 64) {
    return static_cast<int64_t>(expr.literalValue());
  }
  return static_cast<int32_t>(expr.literalValue());
}

inline std::string arrayExtentOperandText(const Expr &expr) {
  if (expr.kind() == Expr::Kind::Name) {
    return expr.name();
  }
  if (const auto literal = arrayExtentSignedLiteralValue(expr)) {
    return std::to_string(*literal);
  }
  return "?";
}

inline void collectArrayExtentExpressionsForBindings(
    const std::string &scopePath,
    const std::vector<Expr> &exprs,
    std::unordered_map<std::string, std::string> &extentExpressionsByResolvedPath) {
  for (const Expr &expr : exprs) {
    collectArrayExtentExpressionsForBindings(
        scopePath, expr.args(), extentExpressionsByResolvedPath);
    collectArrayExtentExpressionsForBindings(
        scopePath, expr.bodyArguments(), extentExpressionsByResolvedPath);
  }
}

inline bool validateInternedSemanticTextMetadata(const SemanticProgram &semanticProgram,
                                          SymbolId textId,
                                          std::string_view expectedText,
                                          std::string_view factLabel,
                                          std::string_view fieldLabel,
                                          const std::string &siteDescription,
                                          std::string &error,
                                          bool allowEmptyExpectedText = true) {
  if (textId == InvalidSymbolId) {
    return true;
  }
  const std::string_view resolvedText =
      semanticProgramResolveCallTargetString(semanticProgram, textId);
  if (resolvedText.empty()) {
    error = "missing semantic-product " + std::string(factLabel) + " " +
            std::string(fieldLabel) +
            " id: " + siteDescription;
    return false;
  }
  if ((expectedText.empty() && !allowEmptyExpectedText) ||
      (!expectedText.empty() && resolvedText != expectedText)) {
    error = "stale semantic-product " + std::string(factLabel) + " " +
            std::string(fieldLabel) +
            " metadata: " + siteDescription;
    return false;
  }
  return true;
}

} // namespace semantic_product_coverage_helpers
} // namespace primec::ir_lowerer
