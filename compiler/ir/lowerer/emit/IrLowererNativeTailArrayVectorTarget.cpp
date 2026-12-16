#include "emit/IrLowererNativeTailArrayVectorTarget.h"
#include "collections/IrLowererCollectionTypeNames.h"

#include <functional>

#include "primec/support/StdlibCollectionPaths.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelperTypes.h"
#include "calls/IrLowererCallHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "structs/IrLowererStructInitializerCallee.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

bool resolveNativeTailArrayVectorTarget(const Expr &targetCallExpr,
                                        const LocalMap &localsIn,
                                        const NativeTailArrayVectorServices &services,
                                        ArrayVectorAccessTargetInfo &targetInfoOut) {
  TailDispatchContext &tailDispatchHelpers = services.helpers;
  const SemanticProgram *const semanticProgram = services.semanticProgram;
  const SemanticProductIndex *const tailDispatchSemanticIndexPtr = services.semanticIndex;
  const auto &resolveDefinitionCall = services.resolveDefinitionCall;
  const auto &resolveStructTypeName = services.resolveStructTypeName;
  const auto &resolveStructSlotLayout = services.resolveStructSlotLayout;
  const auto &resolveStructFieldSlot = services.resolveStructFieldSlot;
  const auto &inferStructExprPath = services.inferStructExprPath;
  const auto matchesGeneratedSpecializedType = &matchesGeneratedSpecializedCollectionType;
  targetInfoOut = {};
  auto resolveSpecializedVectorElementKind = [&](const std::string &typeText,
                                                 ir_lowerer::LocalInfo::ValueKind &elemKindOut) {
    elemKindOut = ir_lowerer::LocalInfo::ValueKind::Unknown;
    std::string normalized = ir_lowerer::trimTemplateTypeText(typeText);
    if (!normalized.empty() && normalized.front() != '/') {
      normalized.insert(normalized.begin(), '/');
    }
    if (!matchesGeneratedSpecializedType(normalized, "vector", "Vector")) {
      return false;
    }
    Expr syntheticExpr;
    syntheticExpr.setKind(Expr::Kind::Call);
    syntheticExpr.setName(normalized);
    const Definition *structDef = resolveDefinitionCall(syntheticExpr);
    if (structDef == nullptr || !ir_lowerer::isStructDefinition(*structDef)) {
      return false;
    }
    for (const auto &fieldExpr : structDef->statements) {
      if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
        continue;
      }
      std::string typeName;
      std::vector<std::string> templateArgs;
      if (!ir_lowerer::extractFirstBindingTypeTransform(fieldExpr, typeName, templateArgs) ||
          ir_lowerer::normalizeCollectionBindingTypeName(typeName) != "Pointer" ||
          templateArgs.size() != 1) {
        continue;
      }
      std::string elementType = ir_lowerer::trimTemplateTypeText(templateArgs.front());
      if (!ir_lowerer::extractTopLevelUninitializedTypeText(elementType, elementType)) {
        continue;
      }
      elemKindOut = ir_lowerer::valueKindFromTypeName(elementType);
      return elemKindOut != ir_lowerer::LocalInfo::ValueKind::Unknown;
    }
    return false;
  };
  auto populateNativeTailArrayVectorTargetFromElementType =
      [&](const std::string &collectionName,
          const std::string &elementTypeText,
          ir_lowerer::ArrayVectorAccessTargetInfo &targetInfo) {
        const std::string normalizedElementType = ir_lowerer::trimTemplateTypeText(elementTypeText);
        if (normalizedElementType.empty()) {
          return false;
        }
        ir_lowerer::ArrayVectorAccessTargetInfo candidate;
        candidate.isArrayOrVectorTarget = true;
        candidate.isVectorTarget = (collectionName == "vector");
        candidate.isSoaVector = (collectionName == "soa");
        candidate.elemKind = ir_lowerer::valueKindFromTypeName(normalizedElementType);
        if (candidate.elemKind == ir_lowerer::LocalInfo::ValueKind::Unknown &&
            !candidate.isSoaVector) {
          // An array of structs keeps each element's slots inline after the count.
          candidate.elemSlotCount =
              collectionName == "array"
                  ? ir_lowerer::arrayStructElementSlots(normalizedElementType,
                                                        targetCallExpr.namespacePrefix(),
                                                        resolveStructTypeName,
                                                        resolveStructSlotLayout)
                  : 0;
          if (candidate.elemSlotCount <= 0) {
            return false;
          }
        }
        if (candidate.isVectorTarget) {
          candidate.structTypeName =
              specializedCollectionVectorRecordPathForElementType(normalizedElementType);
        } else if (candidate.isSoaVector) {
          candidate.structTypeName =
              specializedExperimentalSoaVectorStructPathForElementType(normalizedElementType);
        }
        targetInfo = candidate;
        return true;
      };
  std::function<bool(const std::string &, TypeId, ir_lowerer::ArrayVectorAccessTargetInfo &)>
      inferNativeTailArrayVectorTargetFromTypeText;
  inferNativeTailArrayVectorTargetFromTypeText =
      [&](const std::string &typeText,
          TypeId typeId,
          ir_lowerer::ArrayVectorAccessTargetInfo &targetInfo) {
        const std::string normalized = ir_lowerer::trimTemplateTypeText(typeText);
        if (normalized.empty()) {
          return false;
        }
        std::string normalizedPath = normalized;
        if (!normalizedPath.empty() && normalizedPath.front() != '/') {
          normalizedPath.insert(normalizedPath.begin(), '/');
        }
        if (matchesGeneratedSpecializedType(normalizedPath, "vector", "Vector")) {
          ir_lowerer::LocalInfo::ValueKind elemKind;
          if (!resolveSpecializedVectorElementKind(normalizedPath, elemKind)) {
            return false;
          }
          ir_lowerer::ArrayVectorAccessTargetInfo candidate;
          candidate.isArrayOrVectorTarget = true;
          candidate.isVectorTarget = true;
          candidate.elemKind = elemKind;
          candidate.structTypeName = normalizedPath;
          targetInfo = candidate;
          return true;
        }
        if (normalizedPath.rfind(
                collection_paths::specializedTypePrefix(collection_paths::kSoaFolder,
                                                        collection_paths::kSoaVectorTypeName),
                0) == 0) {
          ir_lowerer::ArrayVectorAccessTargetInfo candidate;
          candidate.isArrayOrVectorTarget = true;
          candidate.isVectorTarget = false;
          candidate.isSoaVector = true;
          candidate.structTypeName = normalizedPath;
          targetInfo = candidate;
          return true;
        }
        std::string base;
        std::string argText;
        if (!ir_lowerer::splitSemanticTypeRef(semanticProgram, typeId, normalized, base, argText)) {
          return false;
        }
        const std::string normalizedBase = ir_lowerer::trimTemplateTypeText(base);
        if (normalizedBase == "Reference" || normalizedBase == "/Reference" ||
            normalizedBase == "Pointer" || normalizedBase == "/Pointer") {
          std::vector<std::string> wrappedArgs;
          if (!splitTemplateArgs(argText, wrappedArgs) || wrappedArgs.size() != 1) {
            return false;
          }
          return inferNativeTailArrayVectorTargetFromTypeText(
              wrappedArgs.front(),
              ir_lowerer::semanticTypeRefArgId(semanticProgram, typeId, normalized, 0),
              targetInfo);
        }
        const std::string collectionName =
            normalizedBase == primec::collection_helpers::kRootedArray
                ? "array"
                : ir_lowerer::normalizeCollectionBindingTypeName(normalizedBase);
        if (collectionName != "array" && collectionName != "vector" && collectionName != "soa") {
          return false;
        }
        std::vector<std::string> args;
        if (!splitTemplateArgs(argText, args) || args.size() != 1) {
          return false;
        }
        return populateNativeTailArrayVectorTargetFromElementType(
            collectionName, args.front(), targetInfo);
      };
  auto tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText =
      [&](const std::string &typeText,
          SymbolId typeTextId,
          TypeId typeId,
          ir_lowerer::ArrayVectorAccessTargetInfo &targetInfo) {
        return inferNativeTailArrayVectorTargetFromTypeText(
            tailDispatchHelpers.resolveSemanticReceiverTypeText(typeText, typeTextId),
            typeId,
            targetInfo);
      };
  auto tryPopulateNativeTailArrayVectorTargetFromSemanticCollection =
      [&](const SemanticProductIndex &semanticIndex) {
        const auto *collectionFact =
            ir_lowerer::findSemanticProductCollectionSpecialization(semanticIndex, targetCallExpr);
        if (collectionFact == nullptr) {
          return false;
        }
        const std::string collectionFamily = tailDispatchHelpers.resolveSemanticReceiverTypeText(
            collectionFact->collectionFamily, collectionFact->collectionFamilyId);
        const std::string collectionName =
            collectionFamily == primec::collection_helpers::kRootedArray
                ? "array"
                : ir_lowerer::normalizeCollectionBindingTypeName(collectionFamily);
        if (collectionName != "array" && collectionName != "vector" && collectionName != "soa") {
          return false;
        }
        std::string elementTypeText = tailDispatchHelpers.resolveSemanticReceiverTypeText(
            collectionFact->elementTypeText, collectionFact->elementTypeTextId);
        if (elementTypeText.empty()) {
          elementTypeText = tailDispatchHelpers.resolveSemanticReceiverTypeText(
              collectionFact->valueTypeText, collectionFact->valueTypeTextId);
        }
        return populateNativeTailArrayVectorTargetFromElementType(
            collectionName, elementTypeText, targetInfoOut);
      };
  auto tryPopulateArrayVectorFromSemanticReceiverFacts = [&]() {
    if (semanticProgram == nullptr || tailDispatchSemanticIndexPtr == nullptr) {
      return false;
    }
    const SemanticProductIndex &semanticIndex = *tailDispatchSemanticIndexPtr;
    if (tryPopulateNativeTailArrayVectorTargetFromSemanticCollection(semanticIndex)) {
      return true;
    }
    const auto *queryFact =
        ir_lowerer::findSemanticProductQueryFact(semanticProgram, semanticIndex, targetCallExpr);
    if (queryFact != nullptr) {
      if (tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(queryFact->bindingTypeText,
                                                                     queryFact->bindingTypeTextId,
                                                                     queryFact->bindingTypeId,
                                                                     targetInfoOut) ||
          tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(queryFact->queryTypeText,
                                                                     queryFact->queryTypeTextId,
                                                                     queryFact->queryTypeId,
                                                                     targetInfoOut) ||
          tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
              queryFact->receiverBindingTypeText,
              queryFact->receiverBindingTypeTextId,
              queryFact->receiverBindingTypeId,
              targetInfoOut)) {
        return true;
      }
      const std::string bindingType =
          tailDispatchHelpers.resolveSemanticQueryFactTypeText(*queryFact);
      if (tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(
              bindingType, InvalidSymbolId, InvalidTypeId, targetInfoOut)) {
        return true;
      }
    }
    if (const auto *bindingFact =
            ir_lowerer::findSemanticProductBindingFact(semanticIndex, targetCallExpr);
        bindingFact != nullptr &&
        tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(bindingFact->bindingTypeText,
                                                                   bindingFact->bindingTypeTextId,
                                                                   bindingFact->bindingTypeId,
                                                                   targetInfoOut)) {
      return true;
    }
    if (const auto *localAutoFact = ir_lowerer::findSemanticProductLocalAutoFact(
            semanticProgram, semanticIndex, targetCallExpr);
        localAutoFact != nullptr &&
        tryPopulateNativeTailArrayVectorTargetFromSemanticTypeText(localAutoFact->bindingTypeText,
                                                                   localAutoFact->bindingTypeTextId,
                                                                   localAutoFact->bindingTypeId,
                                                                   targetInfoOut)) {
      return true;
    }
    return false;
  };
  if (tryPopulateArrayVectorFromSemanticReceiverFacts()) {
    return true;
  }
  if (targetCallExpr.isFieldAccess && targetCallExpr.args().size() == 1) {
    const std::string receiverStruct = inferStructExprPath(targetCallExpr.args().front(), localsIn);
    if (!receiverStruct.empty()) {
      StructSlotFieldInfo fieldInfo;
      // An `array<T>` field holds a pointer to its own array value (count, elements inline).
      if (resolveStructFieldSlot(receiverStruct, targetCallExpr.name(), fieldInfo) &&
          ir_lowerer::isOwnedArrayField(fieldInfo)) {
        targetInfoOut.isArrayOrVectorTarget = true;
        targetInfoOut.isVectorTarget = false;
        targetInfoOut.elemKind = fieldInfo.arrayElementKind;
        targetInfoOut.elemSlotCount =
            fieldInfo.arrayElementKind == ir_lowerer::LocalInfo::ValueKind::Unknown
                ? fieldInfo.arrayElementSlotCount
                : 0;
        return true;
      }
      if (resolveStructFieldSlot(receiverStruct, targetCallExpr.name(), fieldInfo) &&
          tailDispatchHelpers.isVectorStructPath(fieldInfo.structPath)) {
        targetInfoOut.isArrayOrVectorTarget = true;
        targetInfoOut.isVectorTarget = true;
        targetInfoOut.elemKind = fieldInfo.valueKind;
        targetInfoOut.structTypeName = fieldInfo.structPath;
        // A field spelled `Vector<Item>` holds the stdlib record and has no collection fact to
        // size a struct element with (a scalar element was classified above): the builtin
        // access would load one slot as the element, so `at` goes to the real helper, as for a
        // local of that type. A `vector<Item>` field keeps the builtin access.
        targetInfoOut.isStructBoxedRecordTarget =
            ir_lowerer::isCollectionVectorRecordPath(fieldInfo.structPath);
        return true;
      }
    }
  }
  const std::string inferredReceiverStruct = inferStructExprPath(targetCallExpr, localsIn);
  if (matchesGeneratedSpecializedType(inferredReceiverStruct, "vector", "Vector")) {
    ir_lowerer::LocalInfo::ValueKind elemKind;
    const bool scalarElement =
        resolveSpecializedVectorElementKind(inferredReceiverStruct, elemKind);
    // The record behind `dereference(r)` of a `Reference<Vector<T>>` with a struct element is
    // read by the real `at`, as a local of that type is.
    const bool dereferencedRecord =
        !scalarElement && isSimpleCallName(targetCallExpr, "dereference") &&
        ir_lowerer::isCollectionVectorRecordPath(inferredReceiverStruct);
    if (!scalarElement && !dereferencedRecord) {
      return false;
    }
    targetInfoOut.isArrayOrVectorTarget = true;
    targetInfoOut.isVectorTarget = true;
    targetInfoOut.elemKind = scalarElement ? elemKind : ir_lowerer::LocalInfo::ValueKind::Unknown;
    targetInfoOut.isStructBoxedRecordTarget = dereferencedRecord;
    targetInfoOut.structTypeName = inferredReceiverStruct;
    return true;
  }
  if (inferredReceiverStruct.rfind(
          collection_paths::specializedTypePrefix(collection_paths::kSoaFolder,
                                                  collection_paths::kSoaVectorTypeName),
          0) == 0 ||
      normalizeCollectionBindingTypeName(inferredReceiverStruct) == "soa") {
    targetInfoOut.isArrayOrVectorTarget = true;
    targetInfoOut.isVectorTarget = false;
    targetInfoOut.isSoaVector = true;
    targetInfoOut.structTypeName = inferredReceiverStruct;
    return true;
  }
  const Definition *callee =
      tailDispatchHelpers.resolveTailDispatchDirectHelperDefinition(targetCallExpr);
  if (callee == nullptr) {
    return false;
  }
  std::string collectionName;
  std::vector<std::string> collectionArgs;
  if (!ir_lowerer::inferDeclaredReturnCollection(*callee, collectionName, collectionArgs)) {
    return false;
  }
  if ((collectionName != "array" && collectionName != "vector" && collectionName != "soa") ||
      collectionArgs.size() != 1) {
    return false;
  }
  targetInfoOut.isArrayOrVectorTarget = true;
  targetInfoOut.isVectorTarget = (collectionName == "vector");
  targetInfoOut.isSoaVector = (collectionName == "soa");
  targetInfoOut.elemKind = ir_lowerer::valueKindFromTypeName(collectionArgs.front());
  if (collectionName == "array" &&
      targetInfoOut.elemKind == ir_lowerer::LocalInfo::ValueKind::Unknown) {
    // An array of structs keeps each element's slots inline after the count.
    targetInfoOut.elemSlotCount = ir_lowerer::arrayStructElementSlots(collectionArgs.front(),
                                                                      callee->namespacePrefix,
                                                                      resolveStructTypeName,
                                                                      resolveStructSlotLayout);
  }
  if (targetInfoOut.isSoaVector) {
    std::string elementTypeName = trimTemplateTypeText(collectionArgs.front());
    if (!elementTypeName.empty() && elementTypeName.front() == '/') {
      elementTypeName.erase(elementTypeName.begin());
    }
    targetInfoOut.structTypeName =
        specializedExperimentalSoaVectorStructPathForElementType(elementTypeName);
  }
  return true;
}

} // namespace primec::ir_lowerer
