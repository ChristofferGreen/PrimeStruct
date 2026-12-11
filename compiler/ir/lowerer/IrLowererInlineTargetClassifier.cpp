#include "IrLowererInlineTargetClassifier.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "IrLowererHelpers.h"
#include "IrLowererInlineNativeCallDispatchFileLocal.h"
#include "IrLowererSemanticProductTargetAdapters.h"
#include "IrLowererSemanticTypeRef.h"
#include "IrLowererSetupTypeCollectionHelpers.h"
#include "IrLowererSetupTypeHelpers.h"
#include "IrLowererTemplateTypeParseHelpers.h"
#include "primec/ast/AstCallPathHelpers.h"
#include "primec/ir/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/StdlibSurfaceRegistry.h"

namespace primec::ir_lowerer {
using namespace inline_native_call_dispatch_file_local;

bool isPublicOrCompatibilitySoaToAosCall(const Expr &expr) {
  return isCanonicalCollectionHelperCall(expr, "std/collections/soa", "to_aos", 1) ||
         isCanonicalCollectionHelperCall(expr, "std/collections/soa", "to_aos", 1);
}

bool isVectorTarget(const Expr &expr, const LocalMap &localsIn) {
  if (expr.kind() == Expr::Kind::Name) {
    auto it = localsIn.find(expr.name());
    return it != localsIn.end() && !it->second.isSoaVector &&
           (it->second.kind == LocalInfo::Kind::Vector ||
            ((it->second.kind == LocalInfo::Kind::Value ||
              it->second.kind == LocalInfo::Kind::Reference ||
              it->second.kind == LocalInfo::Kind::Pointer) &&
             isCollectionVectorRecordPath(it->second.structTypeName)));
  }
  if (expr.kind() == Expr::Kind::Call) {
    std::string collection;
    if (getBuiltinCollectionName(expr, collection) && collection == "vector") {
      return !hasNamedArguments(expr.argNames());
    }
    if (isPublicOrCompatibilitySoaToAosCall(expr)) {
      return isSoaVectorTarget(expr.args().front(), localsIn);
    }
  }
  return false;
}

bool isInternalSoaMetadataTarget(const Expr &expr, const LocalMap &localsIn) {
  if (expr.kind() != Expr::Kind::Name) {
    return false;
  }
  auto it = localsIn.find(expr.name());
  if (it == localsIn.end()) {
    return false;
  }
  auto trimTypeText = [](std::string text) {
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.front()))) {
      text.erase(text.begin());
    }
    while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) {
      text.pop_back();
    }
    return text;
  };
  std::string structPath = trimTypeText(it->second.structTypeName);
  for (std::string_view wrapper : {"Reference<", "Pointer<"}) {
    if (structPath.rfind(wrapper, 0) == 0 && structPath.size() > wrapper.size() &&
        structPath.back() == '>') {
      structPath =
          trimTypeText(structPath.substr(wrapper.size(), structPath.size() - wrapper.size() - 1));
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
  return structPath == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                                    collection_paths::kSoaColumnTypeName) ||
         structPath == collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                                    "SoaFieldView");
}

bool isInternalSoaMetadataHelperPath(std::string_view path) {
  if (path.rfind(collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder,
                                              collection_paths::kSoaColumnTypeName),
                 0) != 0 &&
      path.rfind(
          collection_paths::memberPath(collection_paths::kInternalSoaStorageFolder, "SoaFieldView"),
          0) != 0) {
    return false;
  }
  std::string leaf(path.substr(
      path.find_last_of('/') == std::string_view::npos ? 0 : path.find_last_of('/') + 1));
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  return leaf == "field_count" || leaf == "field_capacity";
}

bool isCollectionVectorTarget(const Expr &expr, const LocalMap &localsIn) {
  if (expr.kind() != Expr::Kind::Name) {
    return false;
  }
  auto it = localsIn.find(expr.name());
  return it != localsIn.end() &&
         (it->second.kind == LocalInfo::Kind::Value ||
          it->second.kind == LocalInfo::Kind::Reference ||
          it->second.kind == LocalInfo::Kind::Pointer) &&
         isCollectionVectorRecordPath(it->second.structTypeName);
}

bool isSoaVectorTarget(const Expr &expr, const LocalMap &localsIn) {
  auto isWrappedSoaVectorLocal = [&](const Expr &candidate, bool fromArgsPack) {
    if (candidate.kind() != Expr::Kind::Name) {
      return false;
    }
    auto it = localsIn.find(candidate.name());
    if (it == localsIn.end() || !it->second.isSoaVector) {
      return false;
    }
    const LocalInfo::Kind kind = fromArgsPack ? it->second.argsPackElementKind : it->second.kind;
    return (kind == LocalInfo::Kind::Reference && it->second.referenceToVector) ||
           (kind == LocalInfo::Kind::Pointer && it->second.pointerToVector);
  };
  if (expr.kind() == Expr::Kind::Name) {
    auto it = localsIn.find(expr.name());
    return it != localsIn.end() && it->second.isSoaVector;
  }
  if (expr.kind() == Expr::Kind::Call) {
    std::string collection;
    if (getBuiltinCollectionName(expr, collection) && collection == "soa") {
      return true;
    }
    if (!expr.isMethodCall && isSimpleCallName(expr, "to_soa") && expr.args().size() == 1) {
      return isVectorTarget(expr.args().front(), localsIn);
    }
    if (isSimpleCallName(expr, "dereference") && expr.args().size() == 1) {
      const Expr &derefTarget = expr.args().front();
      if (isWrappedSoaVectorLocal(derefTarget, false)) {
        return true;
      }
      std::string accessName;
      if (getBuiltinArrayAccessName(derefTarget, accessName) && derefTarget.args().size() == 2 &&
          isWrappedSoaVectorLocal(derefTarget.args().front(), true)) {
        return true;
      }
    }
  }
  return false;
}

std::string InlineTargetClassifier::resolveInlineSemanticTypeText(SymbolId typeTextId,
                                                                  const std::string &typeText) {
  if (semanticProgram != nullptr && typeTextId != InvalidSymbolId) {
    const std::string resolvedText =
        std::string(semanticProgramResolveCallTargetString(*semanticProgram, typeTextId));
    if (!resolvedText.empty()) {
      return trimTemplateTypeText(resolvedText);
    }
  }
  return trimTemplateTypeText(typeText);
}

bool InlineTargetClassifier::isInlineExperimentalVectorTypeName(std::string typeName) {
  typeName = trimTemplateTypeText(typeName);
  const std::string vectorTypePath = vectorBackingTypePath(false);
  const std::string slashVectorTypePath = vectorBackingTypePath();
  return typeName == "Vector" || typeName == "/Vector" || typeName == vectorTypePath ||
         typeName == slashVectorTypePath ||
         matchesGeneratedSpecializedPath(typeName, vectorTypePath) ||
         matchesGeneratedSpecializedPath(typeName, slashVectorTypePath);
}

bool InlineTargetClassifier::isInlineVectorTypeText(const std::string &typeText, TypeId typeId) {
  std::string base;
  std::string argText;
  const std::string trimmedText = trimTemplateTypeText(typeText);
  if (splitSemanticTypeRef(semanticProgram, typeId, trimmedText, base, argText)) {
    const std::string normalizedBase = trimTemplateTypeText(base);
    if (normalizedBase == "Reference" || normalizedBase == "/Reference" ||
        normalizedBase == "Pointer" || normalizedBase == "/Pointer") {
      return isInlineVectorTypeText(argText, semanticTypeRefArgId(semanticProgram, typeId, trimmedText, 0));
    }
    return matchesCollectionTypeText(normalizedBase, "vector") ||
           isInlineExperimentalVectorTypeName(normalizedBase);
  }
  const std::string normalizedTypeText = trimTemplateTypeText(typeText);
  return matchesCollectionTypeText(normalizedTypeText, "vector") ||
         isInlineExperimentalVectorTypeName(normalizedTypeText);
}

InlineVectorTargetFact
InlineTargetClassifier::classifyInlineVectorTypeText(SymbolId typeTextId,
                                                     const std::string &typeText,
                                                     TypeId typeId) {
  return isInlineVectorTypeText(resolveInlineSemanticTypeText(typeTextId, typeText), typeId)
             ? InlineVectorTargetFact::Vector
             : InlineVectorTargetFact::NonVector;
}

InlineVectorTargetFact
InlineTargetClassifier::combineInlineVectorTargetFacts(InlineVectorTargetFact lhs,
                                                       InlineVectorTargetFact rhs) {
  if (lhs == InlineVectorTargetFact::Vector || rhs == InlineVectorTargetFact::Vector) {
    return InlineVectorTargetFact::Vector;
  }
  if (lhs == InlineVectorTargetFact::NonVector || rhs == InlineVectorTargetFact::NonVector) {
    return InlineVectorTargetFact::NonVector;
  }
  return InlineVectorTargetFact::Unknown;
}

InlineVectorTargetFact
InlineTargetClassifier::classifyInlineVectorTargetFromSemanticFacts(const Expr &targetExpr) {
  if (semanticProgram == nullptr || semanticIndexPtr == nullptr || targetExpr.semanticNodeId == 0) {
    return InlineVectorTargetFact::Unknown;
  }
  if (const auto *collectionFact =
          findSemanticProductCollectionSpecialization(*semanticIndexPtr, targetExpr);
      collectionFact != nullptr) {
    const std::string collectionFamily = resolveInlineSemanticTypeText(
        collectionFact->collectionFamilyId, collectionFact->collectionFamily);
    return matchesCollectionTypeText(collectionFamily, "vector")
               ? InlineVectorTargetFact::Vector
               : InlineVectorTargetFact::NonVector;
  }
  if (const auto *queryFact =
          findSemanticProductQueryFact(semanticProgram, *semanticIndexPtr, targetExpr);
      queryFact != nullptr) {
    InlineVectorTargetFact fact =
        classifyInlineVectorTypeText(queryFact->bindingTypeTextId, queryFact->bindingTypeText, queryFact->bindingTypeId);
    fact = combineInlineVectorTargetFacts(
        fact, classifyInlineVectorTypeText(queryFact->queryTypeTextId, queryFact->queryTypeText, queryFact->queryTypeId));
    return combineInlineVectorTargetFacts(
        fact,
        classifyInlineVectorTypeText(queryFact->receiverBindingTypeTextId,
                                     queryFact->receiverBindingTypeText,
                                     queryFact->receiverBindingTypeId));
  }
  if (const auto *bindingFact = findSemanticProductBindingFact(*semanticIndexPtr, targetExpr);
      bindingFact != nullptr) {
    return classifyInlineVectorTypeText(bindingFact->bindingTypeTextId,
                                        bindingFact->bindingTypeText,
                                        bindingFact->bindingTypeId);
  }
  if (const auto *localAutoFact =
          findSemanticProductLocalAutoFact(semanticProgram, *semanticIndexPtr, targetExpr);
      localAutoFact != nullptr) {
    return classifyInlineVectorTypeText(localAutoFact->bindingTypeTextId,
                                        localAutoFact->bindingTypeText,
                                        localAutoFact->bindingTypeId);
  }
  return InlineVectorTargetFact::Unknown;
}

bool InlineTargetClassifier::isSemanticOrLegacyVectorTarget(const Expr &targetExpr) {
  const InlineVectorTargetFact semanticFact =
      classifyInlineVectorTargetFromSemanticFacts(targetExpr);
  if (semanticFact == InlineVectorTargetFact::Vector) {
    return true;
  }
  if (semanticFact == InlineVectorTargetFact::NonVector) {
    return false;
  }
  return isVectorTarget(targetExpr, localsIn);
}

bool InlineTargetClassifier::isSemanticOrLegacyExperimentalVectorTarget(const Expr &targetExpr) {
  const InlineVectorTargetFact semanticFact =
      classifyInlineVectorTargetFromSemanticFacts(targetExpr);
  if (semanticFact == InlineVectorTargetFact::Vector) {
    return true;
  }
  if (semanticFact == InlineVectorTargetFact::NonVector) {
    return false;
  }
  return isCollectionVectorTarget(targetExpr, localsIn);
}

bool InlineTargetClassifier::isInlineRawBuiltinSoaVectorTypeText(SymbolId typeTextId,
                                                                 const std::string &typeText) {
  const std::string normalizedTypeText =
      trimTemplateTypeText(resolveInlineSemanticTypeText(typeTextId, typeText));
  std::string base;
  std::string argText;
  if (splitTemplateTypeName(normalizedTypeText, base, argText)) {
    const std::string normalizedBase = trimTemplateTypeText(base);
    if (normalizedBase == "Reference" || normalizedBase == "/Reference" ||
        normalizedBase == "Pointer" || normalizedBase == "/Pointer") {
      const std::string normalizedArg = trimTemplateTypeText(argText);
      return normalizedArg == "soa" ||
             collection_helpers::isCollectionFamilyRoot(
                 normalizedArg, collection_helpers::CollectionFamily::Soa) ||
             normalizedArg == "std/collections/soa" ||
             normalizedArg == collection_helpers::kCanonicalSoa;
    }
    return normalizedBase == "soa" ||
           collection_helpers::isCollectionFamilyRoot(normalizedBase,
                                                      collection_helpers::CollectionFamily::Soa) ||
           normalizedBase == "std/collections/soa" ||
           normalizedBase == collection_helpers::kCanonicalSoa;
  }
  return normalizedTypeText == "soa" ||
         collection_helpers::isCollectionFamilyRoot(normalizedTypeText,
                                                    collection_helpers::CollectionFamily::Soa) ||
         normalizedTypeText == "std/collections/soa" ||
         normalizedTypeText == collection_helpers::kCanonicalSoa;
}

bool InlineTargetClassifier::isRawBuiltinSoaVectorTarget(const Expr &targetExpr) {
  if (semanticProgram != nullptr && semanticIndexPtr != nullptr && targetExpr.semanticNodeId != 0) {
    if (const auto *collectionFact =
            findSemanticProductCollectionSpecialization(*semanticIndexPtr, targetExpr);
        collectionFact != nullptr &&
        isInlineRawBuiltinSoaVectorTypeText(collectionFact->collectionFamilyId,
                                            collectionFact->collectionFamily)) {
      return true;
    }
    if (const auto *queryFact =
            findSemanticProductQueryFact(semanticProgram, *semanticIndexPtr, targetExpr);
        queryFact != nullptr) {
      return isInlineRawBuiltinSoaVectorTypeText(queryFact->bindingTypeTextId,
                                                 queryFact->bindingTypeText) ||
             isInlineRawBuiltinSoaVectorTypeText(queryFact->queryTypeTextId,
                                                 queryFact->queryTypeText) ||
             isInlineRawBuiltinSoaVectorTypeText(queryFact->receiverBindingTypeTextId,
                                                 queryFact->receiverBindingTypeText);
    }
    if (const auto *bindingFact = findSemanticProductBindingFact(*semanticIndexPtr, targetExpr);
        bindingFact != nullptr &&
        isInlineRawBuiltinSoaVectorTypeText(bindingFact->bindingTypeTextId,
                                            bindingFact->bindingTypeText)) {
      return true;
    }
    if (const auto *localAutoFact =
            findSemanticProductLocalAutoFact(semanticProgram, *semanticIndexPtr, targetExpr);
        localAutoFact != nullptr &&
        isInlineRawBuiltinSoaVectorTypeText(localAutoFact->bindingTypeTextId,
                                            localAutoFact->bindingTypeText)) {
      return true;
    }
  }
  if (targetExpr.kind() == Expr::Kind::Name) {
    const auto localIt = localsIn.find(targetExpr.name());
    return localIt != localsIn.end() && localIt->second.isSoaVector &&
           localIt->second.usesBuiltinCollectionLayout;
  }
  if (targetExpr.kind() == Expr::Kind::Call) {
    std::string collection;
    if (getBuiltinCollectionName(targetExpr, collection) && collection == "soa") {
      return true;
    }
    if ((isSimpleCallName(targetExpr, "location") || isSimpleCallName(targetExpr, "dereference")) &&
        targetExpr.args().size() == 1) {
      return isRawBuiltinSoaVectorTarget(targetExpr.args().front());
    }
  }
  return false;
}

bool InlineTargetClassifier::isInlineCollectionAccessTypeText(const std::string &typeText, TypeId typeId) {
  std::string base;
  std::string argText;
  const std::string trimmedText = trimTemplateTypeText(typeText);
  if (splitSemanticTypeRef(semanticProgram, typeId, trimmedText, base, argText)) {
    const std::string normalizedBase = trimTemplateTypeText(base);
    if (normalizedBase == "Reference" || normalizedBase == "/Reference" ||
        normalizedBase == "Pointer" || normalizedBase == "/Pointer") {
      return isInlineCollectionAccessTypeText(
          argText, semanticTypeRefArgId(semanticProgram, typeId, trimmedText, 0));
    }
    return normalizedBase == "array" ||
           collection_helpers::isCollectionFamilyRoot(
               normalizedBase, collection_helpers::CollectionFamily::Array) ||
           normalizedBase == "vector" ||
           collection_helpers::isCollectionFamilyRoot(
               normalizedBase, collection_helpers::CollectionFamily::Vector) ||
           normalizedBase == "Array" || normalizedBase == "/Array" ||
           matchesCollectionTypeText(normalizedBase, "vector") ||
           isInlineExperimentalVectorTypeName(normalizedBase);
  }
  const std::string normalizedTypeText = trimTemplateTypeText(typeText);
  return normalizedTypeText == "string" ||
         collection_helpers::isCollectionFamilyRoot(normalizedTypeText,
                                                    collection_helpers::CollectionFamily::String) ||
         normalizedTypeText == "String" || normalizedTypeText == "/String" ||
         normalizedTypeText == "array" ||
         collection_helpers::isCollectionFamilyRoot(normalizedTypeText,
                                                    collection_helpers::CollectionFamily::Array) ||
         normalizedTypeText == "vector" ||
         collection_helpers::isCollectionFamilyRoot(normalizedTypeText,
                                                    collection_helpers::CollectionFamily::Vector) ||
         normalizedTypeText == "Array" || normalizedTypeText == "/Array" ||
         matchesCollectionTypeText(normalizedTypeText, "vector") ||
         isInlineExperimentalVectorTypeName(normalizedTypeText);
}

InlineCollectionAccessTargetFact
InlineTargetClassifier::classifyInlineCollectionAccessTypeText(SymbolId typeTextId,
                                                               const std::string &typeText,
                                                               TypeId typeId) {
  return isInlineCollectionAccessTypeText(resolveInlineSemanticTypeText(typeTextId, typeText), typeId)
             ? InlineCollectionAccessTargetFact::CollectionAccess
             : InlineCollectionAccessTargetFact::NonCollectionAccess;
}

InlineCollectionAccessTargetFact InlineTargetClassifier::combineInlineCollectionAccessTargetFacts(
    InlineCollectionAccessTargetFact lhs, InlineCollectionAccessTargetFact rhs) {
  if (lhs == InlineCollectionAccessTargetFact::CollectionAccess ||
      rhs == InlineCollectionAccessTargetFact::CollectionAccess) {
    return InlineCollectionAccessTargetFact::CollectionAccess;
  }
  if (lhs == InlineCollectionAccessTargetFact::NonCollectionAccess ||
      rhs == InlineCollectionAccessTargetFact::NonCollectionAccess) {
    return InlineCollectionAccessTargetFact::NonCollectionAccess;
  }
  return InlineCollectionAccessTargetFact::Unknown;
}

InlineCollectionAccessTargetFact
InlineTargetClassifier::classifyInlineCollectionAccessTargetFromSemanticFacts(
    const Expr &targetExpr) {
  if (semanticProgram == nullptr || semanticIndexPtr == nullptr || targetExpr.semanticNodeId == 0) {
    return InlineCollectionAccessTargetFact::Unknown;
  }
  if (const auto *collectionFact =
          findSemanticProductCollectionSpecialization(*semanticIndexPtr, targetExpr);
      collectionFact != nullptr) {
    const std::string collectionFamily = resolveInlineSemanticTypeText(
        collectionFact->collectionFamilyId, collectionFact->collectionFamily);
    return collectionFamily == "array" ||
                   collection_helpers::isCollectionFamilyRoot(
                       collectionFamily, collection_helpers::CollectionFamily::Array) ||
                   collectionFamily == "vector" ||
                   collection_helpers::isCollectionFamilyRoot(
                       collectionFamily, collection_helpers::CollectionFamily::Vector) ||
                   collectionFamily == "string" ||
                   collection_helpers::isCollectionFamilyRoot(
                       collectionFamily, collection_helpers::CollectionFamily::String) ||
                   matchesCollectionTypeText(collectionFamily, "vector") ||
                   isInlineExperimentalVectorTypeName(collectionFamily)
               ? InlineCollectionAccessTargetFact::CollectionAccess
               : InlineCollectionAccessTargetFact::NonCollectionAccess;
  }
  if (const auto *queryFact =
          findSemanticProductQueryFact(semanticProgram, *semanticIndexPtr, targetExpr);
      queryFact != nullptr) {
    InlineCollectionAccessTargetFact fact = classifyInlineCollectionAccessTypeText(
        queryFact->bindingTypeTextId, queryFact->bindingTypeText, queryFact->bindingTypeId);
    fact = combineInlineCollectionAccessTargetFacts(
        fact,
        classifyInlineCollectionAccessTypeText(queryFact->queryTypeTextId,
                                               queryFact->queryTypeText,
                                               queryFact->queryTypeId));
    return combineInlineCollectionAccessTargetFacts(
        fact,
        classifyInlineCollectionAccessTypeText(queryFact->receiverBindingTypeTextId,
                                               queryFact->receiverBindingTypeText,
                                               queryFact->receiverBindingTypeId));
  }
  if (const auto *bindingFact = findSemanticProductBindingFact(*semanticIndexPtr, targetExpr);
      bindingFact != nullptr) {
    return classifyInlineCollectionAccessTypeText(bindingFact->bindingTypeTextId,
                                                  bindingFact->bindingTypeText,
                                                  bindingFact->bindingTypeId);
  }
  if (const auto *localAutoFact =
          findSemanticProductLocalAutoFact(semanticProgram, *semanticIndexPtr, targetExpr);
      localAutoFact != nullptr) {
    return classifyInlineCollectionAccessTypeText(localAutoFact->bindingTypeTextId,
                                                  localAutoFact->bindingTypeText,
                                                  localAutoFact->bindingTypeId);
  }
  return InlineCollectionAccessTargetFact::Unknown;
}

} // namespace primec::ir_lowerer
