#pragma once

// Helpers shared by the IrLowererAccessTargetResolution*.cpp units (split out of
// IrLowererAccessTargetResolution.cpp without changes, ticket).
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirBindingTypes.h"
#include "calls/IrLowererCallHelpers.h"
#include <string_view>
#include <utility>
#include <vector>
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace access_target_internal {

inline std::string inferExperimentalSoaVectorStructPathFromTypeName(
    const std::string &typeName) {
  const size_t first = typeName.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return "";
  }
  const size_t last = typeName.find_last_not_of(" \t\r\n");
  std::string normalizedArg = typeName.substr(first, last - first + 1);
  if (normalizedArg.empty()) {
    return "";
  }
  if (!normalizedArg.empty() && normalizedArg.front() == '/') {
    normalizedArg.erase(normalizedArg.begin());
  }
  return specializedExperimentalSoaVectorStructPathForElementType(normalizedArg);
}

inline std::string inferExperimentalVectorStructPathFromTypeName(
    const std::string &typeName) {
  const size_t first = typeName.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return "";
  }
  const size_t last = typeName.find_last_not_of(" \t\r\n");
  std::string normalizedArg = typeName.substr(first, last - first + 1);
  if (normalizedArg.empty()) {
    return "";
  }
  if (!normalizedArg.empty() && normalizedArg.front() == '/') {
    normalizedArg.erase(normalizedArg.begin());
  }
  return specializedCollectionVectorRecordPathForElementType(normalizedArg);
}

inline bool hasInferredTypedWrappedKeyValue(const LocalInfo &localInfo, LocalInfo::Kind kind) {
  return (kind == LocalInfo::Kind::Reference || kind == LocalInfo::Kind::Pointer) &&
         localInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         localInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown;
}

inline bool hasInferredTypedKeyValue(const LocalInfo &localInfo) {
  return localInfo.keyValueKeyKind != LocalInfo::ValueKind::Unknown &&
         localInfo.keyValueValueKind != LocalInfo::ValueKind::Unknown;
}

inline const StdlibSurfaceMetadata *keyValueHelperSurfaceMetadataForAccessTargets() {
  return keyValueHelperSurfaceMetadata();
}

inline const StdlibSurfaceMetadata *keyValueConstructorSurfaceMetadataForAccessTargets() {
  return keyValueConstructorSurfaceMetadata();
}

inline bool isKeyValueAccessHelperName(std::string_view helperName) {
  return collection_helpers::isAtHelperName(helperName) ||
         collection_helpers::isAtUnsafeHelperName(helperName);
}

inline bool resolveKeyValueAccessHelperPathMemberName(std::string_view path,
                                          std::string &helperNameOut) {
  helperNameOut.clear();
  const auto *metadata = keyValueHelperSurfaceMetadataForAccessTargets();
  if (metadata == nullptr) {
    return false;
  }
  const std::string_view helperName =
      resolveStdlibSurfaceMemberName(*metadata, path);
  if (helperName.empty()) {
    return false;
  }
  helperNameOut.assign(helperName);
  return true;
}

inline bool isExplicitKeyValueAccessHelperPath(std::string_view path) {
  std::string helperName;
  return resolveKeyValueAccessHelperPathMemberName(path, helperName) &&
         isKeyValueAccessHelperName(helperName);
}

inline bool resolveKeyValueConstructorExprMemberName(const HirExprView &expr,
                                                     std::string &constructorNameOut) {
  constructorNameOut.clear();
  const auto *metadata = keyValueConstructorSurfaceMetadataForAccessTargets();
  return metadata != nullptr &&
         resolvePublishedStdlibSurfaceConstructorExprMemberName(
             expr, metadata->id, constructorNameOut);
}

inline bool resolveKeyValueConstructorPathMemberName(std::string_view path,
                                              std::string &constructorNameOut) {
  constructorNameOut.clear();
  const auto *metadata = keyValueConstructorSurfaceMetadataForAccessTargets();
  return metadata != nullptr &&
         resolvePublishedStdlibSurfaceConstructorMemberName(
             path, metadata->id, constructorNameOut);
}

inline bool isPublishedKeyValueConstructorExpr(const HirExprView &expr) {
  std::string constructorName;
  return resolveKeyValueConstructorExprMemberName(expr, constructorName);
}

inline std::string forwardedEmptyKeyValueConstructorMemberName() {
  const auto *metadata = keyValueConstructorSurfaceMetadataForAccessTargets();
  if (metadata != nullptr) {
    const std::string_view memberName =
        resolveStdlibSurfaceMemberName(*metadata, metadata->canonicalPath);
    if (!memberName.empty()) {
      return std::string(memberName) + "New";
    }
  }
  return std::string("map") + std::string("New");
}

inline std::string resolveAccessSemanticTypeText(const std::string &typeText, SymbolId typeTextId) {
  if (hasHirPublishedFacts() && typeTextId != InvalidSymbolId) {
    const std::string resolvedTypeText = std::string(hirString(typeTextId));
    if (!resolvedTypeText.empty()) {
      return trimTemplateTypeText(resolvedTypeText);
    }
  }
  return trimTemplateTypeText(typeText);
}

inline std::string normalizeAccessCollectionFamily(std::string family) {
  family = normalizeCollectionBindingTypeName(trimTemplateTypeText(family));
  if (!family.empty() && family.front() == '/') {
    family.erase(family.begin());
  }
  return family;
}

// The element type text of a stdlib vector instance, read from the published type of
// its `data` field (`Pointer<uninitialized<T>>`); empty when the instance or the field is not published.
inline std::string hirStdlibVectorElementTypeText(const std::string &structPath) {
  for (const SemanticProgramStructFieldMetadata *field : hirStructFieldMetadataView(structPath)) {
    if (field->fieldName != "data") {
      continue;
    }
    std::string base;
    std::string arg;
    std::string text = trimTemplateTypeText(field->bindingTypeText);
    for (const char *wrapper : {"Pointer", "uninitialized"}) {
      if (!splitTemplateTypeName(text, base, arg) || base != wrapper) {
        return {};
      }
      text = trimTemplateTypeText(arg);
    }
    return text;
  }
  return {};
}

inline bool isPointerBuiltinCall(const HirExprView &expr) {
  std::string pointerName;
  return getBuiltinPointerName(expr, pointerName);
}

inline bool classifySemanticArrayVectorAccessTypeText(const std::string &typeText,
                                               ArrayVectorAccessTargetInfo &targetInfoOut) {
  std::string normalizedDirectType = trimTemplateTypeText(typeText);
  if (isCollectionVectorTypeText(normalizedDirectType)) {
    targetInfoOut = {};
    targetInfoOut.isArrayOrVectorTarget = true;
    targetInfoOut.isVectorTarget = true;
    targetInfoOut.structTypeName = normalizedDirectType;
    return true;
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(trimTemplateTypeText(typeText), base, argText)) {
    return false;
  }
  base = normalizeAccessCollectionFamily(base);
  std::string elementText = trimTemplateTypeText(argText);
  if (base == "Reference" || base == "Pointer") {
    std::vector<std::string> wrappedArgs;
    if (!splitTemplateArgs(argText, wrappedArgs) || wrappedArgs.size() != 1) {
      return false;
    }
    if (!splitTemplateTypeName(trimTemplateTypeText(wrappedArgs.front()), base, elementText)) {
      return false;
    }
    base = normalizeAccessCollectionFamily(base);
  }

  if (base != "array" && base != "vector" && base != "Buffer" && base != "soa") {
    return false;
  }
  std::vector<std::string> elementArgs;
  if (!splitTemplateArgs(elementText, elementArgs) || elementArgs.empty()) {
    elementArgs = {elementText};
  }
  if (elementArgs.size() != 1) {
    return false;
  }

  targetInfoOut = {};
  targetInfoOut.isArrayOrVectorTarget = true;
  targetInfoOut.isVectorTarget = (base == "vector");
  targetInfoOut.isSoaVector = (base == "soa");
  targetInfoOut.elemKind = valueKindFromTypeName(trimTemplateTypeText(elementArgs.front()));
  targetInfoOut.elementTypeText = trimTemplateTypeText(elementArgs.front());
  if (targetInfoOut.isSoaVector) {
    targetInfoOut.structTypeName =
        inferExperimentalSoaVectorStructPathFromTypeName(elementArgs.front());
  } else if (base == "vector" &&
             targetInfoOut.elemKind == LocalInfo::ValueKind::Unknown) {
    targetInfoOut.structTypeName =
        inferExperimentalVectorStructPathFromTypeName(elementArgs.front());
  }
  return true;
}

inline bool classifySemanticKeyValueAccessTypeText(const std::string &typeText,
                                                   CollectionPairTypeInfo &targetInfoOut,
                                                   TypeId typeId = InvalidTypeId) {
  std::string base;
  std::string argText;
  const std::string trimmedText = trimTemplateTypeText(typeText);
  if (!splitSemanticTypeRef(typeId, trimmedText, base, argText)) {
    return false;
  }
  base = normalizeAccessCollectionFamily(base);
  bool isWrappedKeyValue = false;
  if (base == "Reference" || base == "Pointer") {
    std::vector<std::string> wrappedArgs;
    if (!splitTemplateArgs(argText, wrappedArgs) || wrappedArgs.size() != 1) {
      return false;
    }
    const std::string wrappedText = trimTemplateTypeText(wrappedArgs.front());
    if (!splitSemanticTypeRef(
            semanticTypeRefArgId(typeId, trimmedText, 0), wrappedText, base, argText)) {
      return false;
    }
    base = normalizeAccessCollectionFamily(base);
    isWrappedKeyValue = true;
  }
  if (base != "map") {
    return false;
  }

  std::vector<std::string> keyValueArgs;
  if (!splitTemplateArgs(argText, keyValueArgs) || keyValueArgs.size() != 2) {
    return false;
  }

  targetInfoOut = {};
  targetInfoOut.isKeyValueTarget = true;
  targetInfoOut.keyValueKeyKind = valueKindFromTypeName(trimTemplateTypeText(keyValueArgs.front()));
  targetInfoOut.keyValueValueKind = valueKindFromTypeName(trimTemplateTypeText(keyValueArgs.back()));
  targetInfoOut.isWrappedKeyValueTarget = isWrappedKeyValue;
  return true;
}

inline bool resolveSemanticArrayVectorAccessTargetInfo(const HirExprView &targetExpr,
                                                       ArrayVectorAccessTargetInfo &targetInfoOut,
                                                       bool &hasSemanticFactOut) {
  hasSemanticFactOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || targetExpr.semanticNodeId == 0) {
    return false;
  }

  auto tryClassifyType = [&](const std::string &typeText, SymbolId typeTextId) {
    const std::string resolvedTypeText = resolveAccessSemanticTypeText(typeText, typeTextId);
    return classifySemanticArrayVectorAccessTypeText(resolvedTypeText, targetInfoOut);
  };

  if (const auto *collectionFact = findHirCollectionSpecialization(targetExpr);
      collectionFact != nullptr) {
    hasSemanticFactOut = true;
    const std::string rawFamily = resolveAccessSemanticTypeText(
        collectionFact->collectionFamily,
        collectionFact->collectionFamilyId);
    const std::string family = normalizeAccessCollectionFamily(rawFamily);
    if (family != "array" && family != "vector" && family != "Buffer" &&
        family != "soa") {
      return false;
    }
    targetInfoOut = {};
    targetInfoOut.isArrayOrVectorTarget = true;
    targetInfoOut.isVectorTarget = (family == "vector");
    targetInfoOut.isSoaVector = (family == "soa");
    const std::string elementTypeText = resolveAccessSemanticTypeText(
        collectionFact->elementTypeText, collectionFact->elementTypeTextId);
    targetInfoOut.elemKind = valueKindFromTypeName(elementTypeText);
    targetInfoOut.elementTypeText = elementTypeText;
    if (targetInfoOut.isSoaVector) {
      targetInfoOut.structTypeName =
          inferExperimentalSoaVectorStructPathFromTypeName(elementTypeText);
    } else if (family == "vector" &&
               targetInfoOut.elemKind == LocalInfo::ValueKind::Unknown) {
      targetInfoOut.structTypeName =
          elementTypeText.empty() && isCollectionVectorTypeText(rawFamily)
              ? rawFamily
              : inferExperimentalVectorStructPathFromTypeName(elementTypeText);
    }
    if (targetInfoOut.elemKind == LocalInfo::ValueKind::Unknown &&
        targetInfoOut.structTypeName.empty()) {
      return false;
    }
    return true;
  }
  if (const auto *queryFact = findHirQueryFact(targetExpr); queryFact != nullptr) {
    hasSemanticFactOut = true;
    const bool classified =
        tryClassifyType(queryFact->queryTypeText, queryFact->queryTypeTextId) ||
        tryClassifyType(queryFact->bindingTypeText, queryFact->bindingTypeTextId) ||
        tryClassifyType(queryFact->receiverBindingTypeText, queryFact->receiverBindingTypeTextId);
    // The value a function call returns (not a place such as `dereference(x)`, a field or a method result) and that
    // is the stdlib vector struct is a record of its own, not the builtin vector the count dispatch reads in place.
    if (classified && targetExpr.kind() == HirExprKind::Call && !targetExpr.isFieldAccess &&
        !targetExpr.isMethodCall && !isPointerBuiltinCall(targetExpr) &&
        !findHirDirectCallTarget(targetExpr).empty() && targetInfoOut.isVectorTarget &&
        isCollectionVectorTypeText(targetInfoOut.structTypeName)) {
      targetInfoOut = {};
      return false;
    }
    return classified;
  }
  if (std::string factTypeText; findHirBindingFactTypeText(targetExpr, factTypeText) ||
                                findHirLocalAutoTypeText(targetExpr, factTypeText)) {
    hasSemanticFactOut = true;
    return tryClassifyType(factTypeText, InvalidSymbolId);
  }
  return false;
}

inline bool resolveSemanticCollectionPairTypeInfo(const HirExprView &targetExpr,
                                                  CollectionPairTypeInfo &targetInfoOut,
                                                  bool &hasSemanticFactOut) {
  hasSemanticFactOut = false;
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || targetExpr.semanticNodeId == 0) {
    return false;
  }

  auto tryClassifyType = [&](const std::string &typeText, SymbolId typeTextId, TypeId typeId) {
    const std::string resolvedTypeText = resolveAccessSemanticTypeText(typeText, typeTextId);
    return classifySemanticKeyValueAccessTypeText(resolvedTypeText, targetInfoOut, typeId);
  };

  if (const auto *collectionFact = findHirCollectionSpecialization(targetExpr);
      collectionFact != nullptr) {
    hasSemanticFactOut = true;
    const std::string family = normalizeAccessCollectionFamily(
        resolveAccessSemanticTypeText(
            collectionFact->collectionFamily,
            collectionFact->collectionFamilyId));
    if (family != "map") {
      return false;
    }
    targetInfoOut = {};
    targetInfoOut.isKeyValueTarget = true;
    targetInfoOut.keyValueKeyKind = valueKindFromTypeName(
        resolveAccessSemanticTypeText(collectionFact->keyTypeText, collectionFact->keyTypeTextId));
    targetInfoOut.keyValueValueKind = valueKindFromTypeName(resolveAccessSemanticTypeText(
        collectionFact->valueTypeText, collectionFact->valueTypeTextId));
    targetInfoOut.isWrappedKeyValueTarget = collectionFact->isReference || collectionFact->isPointer;
    targetInfoOut.structTypeName =
        resolveAccessSemanticTypeText(collectionFact->structPath, collectionFact->structPathId);
    return true;
  }
  if (const auto *queryFact = findHirQueryFact(targetExpr); queryFact != nullptr) {
    hasSemanticFactOut = true;
    return tryClassifyType(
               queryFact->queryTypeText, queryFact->queryTypeTextId, queryFact->queryTypeId) ||
           tryClassifyType(queryFact->bindingTypeText,
                           queryFact->bindingTypeTextId,
                           queryFact->bindingTypeId) ||
           tryClassifyType(queryFact->receiverBindingTypeText,
                           queryFact->receiverBindingTypeTextId,
                           queryFact->receiverBindingTypeId);
  }
  if (std::string factTypeText; findHirBindingFactTypeText(targetExpr, factTypeText) ||
                                findHirLocalAutoTypeText(targetExpr, factTypeText)) {
    hasSemanticFactOut = true;
    return tryClassifyType(factTypeText, InvalidSymbolId, InvalidTypeId);
  }
  return false;
}

inline LocalInfo::ValueKind resolveAccessIndexSemanticKind(const HirExprView &indexExpr) {
  if (!hasHirPublishedFacts() || !hasHirPublishedFacts() || indexExpr.semanticNodeId == 0) {
    return LocalInfo::ValueKind::Unknown;
  }
  if (const auto *queryFact = findHirQueryFact(indexExpr); queryFact != nullptr) {
    LocalInfo::ValueKind kind = valueKindFromTypeName(
        resolveAccessSemanticTypeText(queryFact->queryTypeText, queryFact->queryTypeTextId));
    if (kind != LocalInfo::ValueKind::Unknown) {
      return kind;
    }
    kind = valueKindFromTypeName(
        resolveAccessSemanticTypeText(queryFact->bindingTypeText, queryFact->bindingTypeTextId));
    if (kind != LocalInfo::ValueKind::Unknown) {
      return kind;
    }
  }
  if (std::string factTypeText; findHirBindingFactTypeText(indexExpr, factTypeText)) {
    const LocalInfo::ValueKind kind = valueKindFromTypeName(factTypeText);
    if (kind != LocalInfo::ValueKind::Unknown) {
      return kind;
    }
  }
  if (std::string factTypeText; findHirLocalAutoTypeText(indexExpr, factTypeText)) {
    const LocalInfo::ValueKind kind = valueKindFromTypeName(factTypeText);
    if (kind != LocalInfo::ValueKind::Unknown) {
      return kind;
    }
  }
  return LocalInfo::ValueKind::Unknown;
}

inline HirExprPtr findForwardedReturnValueExpr(const HirDefinitionView &definition) {
  if (definition.returnExpr.has_value()) {
    return definition.returnExpr;
  }
  HirExprPtr valueExpr = nullptr;
  for (const auto &stmt : definition.statements) {
    if (stmt.isBinding) {
      continue;
    }
    valueExpr = HirExprPtr(stmt);
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      return HirExprPtr(stmt.args().front());
    }
  }
  return valueExpr;
}

inline bool resolveForwardedReturnParameterName(const HirDefinitionView &definition,
                                                std::string &parameterNameOut) {
  parameterNameOut.clear();
  HirExprPtr valueExpr = findForwardedReturnValueExpr(definition);
  if (valueExpr == nullptr) {
    return false;
  }
  if (isReturnCall(*valueExpr) && valueExpr->args().size() == 1) {
    valueExpr = HirExprPtr(valueExpr->args().front());
  }
  if (valueExpr->kind() != HirExprKind::Name) {
    return false;
  }
  for (const auto &parameter : definition.parameters) {
    if (parameter.name() == valueExpr->name()) {
      parameterNameOut = valueExpr->name();
      return true;
    }
  }
  return false;
}

inline HirExprPtr resolveCallArgumentForParameter(const HirExprView &target,
                                                  const HirDefinitionView &callee,
                                                  const std::string &parameterName) {
  for (size_t index = 0; index < target.args().size(); ++index) {
    if (index < target.argNames().size() && target.argNames()[index].has_value() &&
        *target.argNames()[index] == parameterName) {
      return HirExprPtr(target.args()[index]);
    }
  }
  for (size_t index = 0; index < callee.parameters.size(); ++index) {
    if (callee.parameters[index].name() != parameterName) {
      continue;
    }
    return index < target.args().size() ? HirExprPtr(target.args()[index]) : nullptr;
  }
  return nullptr;
}

inline bool isForwardedKeyValueNewConstructor(const HirExprView &expr) {
  std::string constructorName;
  return resolveKeyValueConstructorExprMemberName(expr, constructorName) &&
         constructorName == forwardedEmptyKeyValueConstructorMemberName();
}

inline bool inferDirectKeyValueConstructorTargetInfo(const HirExprView &target,
                                                     CollectionPairTypeInfo &info) {
  info = {};
  if (target.kind() != HirExprKind::Call || target.isBinding || target.isMethodCall) {
    return false;
  }

  std::string normalizedName = target.name();
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  auto isDirectKeyValueConstructor = [&]() {
    std::string constructorName;
    return resolveKeyValueConstructorPathMemberName(normalizedName, constructorName) ||
           isPublishedKeyValueConstructorExpr(target);
  };
  auto inferLiteralKind = [&](const HirExprView &valueExpr, LocalInfo::ValueKind &kindOut) {
    kindOut = LocalInfo::ValueKind::Unknown;
    if (valueExpr.kind() == HirExprKind::Literal) {
      kindOut = integerLiteralValueKind(valueExpr);
      return true;
    }
    if (valueExpr.kind() == HirExprKind::BoolLiteral) {
      kindOut = LocalInfo::ValueKind::Bool;
      return true;
    }
    if (valueExpr.kind() == HirExprKind::FloatLiteral) {
      kindOut = valueExpr.floatWidth == 64 ? LocalInfo::ValueKind::Float64 : LocalInfo::ValueKind::Float32;
      return true;
    }
    if (valueExpr.kind() == HirExprKind::StringLiteral) {
      kindOut = LocalInfo::ValueKind::String;
      return true;
    }
    return false;
  };

  if (!isDirectKeyValueConstructor()) {
    return false;
  }

  if (target.templateArgs().size() == 2) {
    info.isKeyValueTarget = true;
    info.keyValueKeyKind = valueKindFromTypeName(target.templateArgs()[0]);
    info.keyValueValueKind = valueKindFromTypeName(target.templateArgs()[1]);
    return true;
  }

  if (target.args().empty() || (target.args().size() % 2) != 0) {
    return false;
  }

  info.isKeyValueTarget = true;
  LocalInfo::ValueKind keyKind = LocalInfo::ValueKind::Unknown;
  LocalInfo::ValueKind valueKind = LocalInfo::ValueKind::Unknown;
  for (size_t i = 0; i < target.args().size(); i += 2) {
    LocalInfo::ValueKind currentKeyKind = LocalInfo::ValueKind::Unknown;
    LocalInfo::ValueKind currentValueKind = LocalInfo::ValueKind::Unknown;
    if (!inferLiteralKind(target.args()[i], currentKeyKind) ||
        !inferLiteralKind(target.args()[i + 1], currentValueKind)) {
      return true;
    }
    if (keyKind == LocalInfo::ValueKind::Unknown) {
      keyKind = currentKeyKind;
    } else if (keyKind != currentKeyKind) {
      return false;
    }
    if (valueKind == LocalInfo::ValueKind::Unknown) {
      valueKind = currentValueKind;
    } else if (valueKind != currentValueKind) {
      return false;
    }
  }

  info.keyValueKeyKind = keyKind;
  info.keyValueValueKind = valueKind;
  return true;
}

} // namespace access_target_internal
} // namespace primec::ir_lowerer
