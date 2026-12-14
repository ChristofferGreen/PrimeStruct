#include "bindings/IrLowererUninitializedTypeHelpers.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <unordered_set>

#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirScope.h"
#include "inference/IrLowererHirStructPath.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

bool isSpecializedExperimentalKeyValueStructPath(const std::string &typeText) {
  std::string normalized = trimTemplateTypeText(typeText);
  if (!normalized.empty() && normalized.front() != '/') {
    normalized.insert(normalized.begin(), '/');
  }
  return isExperimentalCollectionTypeName(normalized, "map", "Map") &&
         normalized.find("__") != std::string::npos;
}

const StdlibSurfaceMetadata *keyValueHelperSurfaceMetadataForUninitializedStructs() {
  return keyValueHelperSurfaceMetadata();
}

const StdlibSurfaceMetadata *
keyValueConstructorSurfaceMetadataForUninitializedStructs() {
  return keyValueConstructorSurfaceMetadata();
}

std::string forwardedEmptyKeyValueConstructorMemberName() {
  const StdlibSurfaceMetadata *metadata =
      keyValueConstructorSurfaceMetadataForUninitializedStructs();
  if (metadata != nullptr) {
    const std::string_view memberName =
        resolveStdlibSurfaceMemberName(*metadata, metadata->canonicalPath);
    if (!memberName.empty()) {
      return std::string(memberName) + "New";
    }
  }
  return std::string("map") + std::string("New");
}

// `semanticProgram` and `typeId` name the published type of `typeText` when the text comes from a semantic-product fact.
std::string
resolveSpecializedExperimentalVectorStructPath(std::string typeText,
                                               const SemanticProgram *semanticProgram = nullptr,
                                               TypeId typeId = InvalidTypeId) {
  typeText = trimTemplateTypeText(typeText);
  while (!typeText.empty()) {
    std::string base;
    std::string argText;
    if (!splitSemanticTypeRef(semanticProgram, typeId, typeText, base, argText)) {
      break;
    }
    base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    std::vector<std::string> args;
    if ((base != "Reference" && base != "Pointer") ||
        !splitTemplateArgs(argText, args) || args.size() != 1) {
      break;
    }
    typeId = semanticTypeRefArgId(semanticProgram, typeId, typeText, 0);
    typeText = trimTemplateTypeText(args.front());
  }

  std::string base;
  std::string argText;
  if (!splitSemanticTypeRef(semanticProgram, typeId, typeText, base, argText)) {
    return "";
  }
  base = normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
  if (base != "vector") {
    return "";
  }

  std::vector<std::string> args;
  if (!splitTemplateArgs(argText, args) || args.size() != 1) {
    return "";
  }

  std::string normalizedArg = trimTemplateTypeText(args.front());
  if (!normalizedArg.empty() && normalizedArg.front() == '/') {
    normalizedArg.erase(normalizedArg.begin());
  }
  return specializedCollectionVectorRecordPathForElementType(normalizedArg);
}

const Expr *findForwardedReturnValueExpr(const Definition &definition) {
  if (definition.returnExpr.has_value()) {
    return &*definition.returnExpr;
  }
  const Expr *valueExpr = nullptr;
  for (const auto &stmt : definition.statements) {
    if (stmt.isBinding) {
      continue;
    }
    valueExpr = &stmt;
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      return &stmt.args().front();
    }
  }
  return valueExpr;
}

bool resolveForwardedReturnParameterName(const Definition &definition,
                                         std::string &parameterNameOut) {
  parameterNameOut.clear();
  const Expr *valueExpr = findForwardedReturnValueExpr(definition);
  if (valueExpr == nullptr) {
    return false;
  }
  if (isReturnCall(*valueExpr) && valueExpr->args().size() == 1) {
    valueExpr = &valueExpr->args().front();
  }
  if (valueExpr->kind() != Expr::Kind::Name) {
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

const Expr *resolveCallArgumentForParameter(const Expr &callExpr,
                                            const Definition &callee,
                                            const std::string &parameterName) {
  for (size_t index = 0; index < callExpr.args().size(); ++index) {
    if (index < callExpr.argNames().size() && callExpr.argNames()[index].has_value() &&
        *callExpr.argNames()[index] == parameterName) {
      return &callExpr.args()[index];
    }
  }
  for (size_t index = 0; index < callee.parameters.size(); ++index) {
    if (callee.parameters[index].name() != parameterName) {
      continue;
    }
    return index < callExpr.args().size() ? &callExpr.args()[index] : nullptr;
  }
  return nullptr;
}

bool isForwardedKeyValueNewConstructor(const Expr &expr) {
  std::string constructorName;
  const StdlibSurfaceMetadata *metadata =
      keyValueConstructorSurfaceMetadataForUninitializedStructs();
  if (metadata == nullptr) {
    return false;
  }
  return resolvePublishedStdlibSurfaceConstructorExprMemberName(
             expr, metadata->id, constructorName) &&
         constructorName == forwardedEmptyKeyValueConstructorMemberName();
}

std::string normalizeUninitializedVectorStructPath(const std::string &typeName) {
  if (typeName == "Vector") {
    return vectorBackingTypePath();
  }
  if (isExperimentalCollectionTypeName(typeName, "vector", "Vector")) {
    return normalizeExperimentalCollectionTypePath(typeName, "vector", "Vector");
  }
  return typeName;
}

// `semanticProgram` and `typeId` name the published type of `typeText` when the text comes from a semantic-product fact.
std::string
resolveSpecializedExperimentalSoaVectorStructPath(const std::string &typeText,
                                                  const SemanticProgram *semanticProgram = nullptr,
                                                  TypeId typeId = InvalidTypeId) {
  std::string normalized = trimTemplateTypeText(typeText);
  while (true) {
    // The text is read with a leading slash below; the published type is spelled without it.
    const std::string published = normalized;
    const bool addedSlash = !normalized.empty() && normalized.front() != '/';
    if (addedSlash) {
      normalized.insert(normalized.begin(), '/');
    }
    if (soa_paths::isExperimentalColumnarVectorSpecializedTypePath(normalized)) {
      return normalized;
    }

    std::string base;
    std::string argList;
    const bool splitFromReference = !addedSlash || published.front() != '<';
    if (splitFromReference) {
      if (!splitSemanticTypeRef(semanticProgram, typeId, published, base, argList)) {
        return "";
      }
      if (addedSlash) {
        base.insert(base.begin(), '/');
      }
    } else if (!splitTemplateTypeName(normalized, base, argList)) {
      return "";
    }

    const std::string normalizedBase =
        normalizeCollectionBindingTypeName(trimTemplateTypeText(base));
    if ((normalizedBase == "Reference" || normalizedBase == "Pointer") &&
        !argList.empty()) {
      std::string unwrappedType;
      std::vector<std::string> wrappedArgs;
      TypeId wrappedTypeId = InvalidTypeId;
      if (splitTemplateArgs(argList, wrappedArgs) && wrappedArgs.size() == 1) {
        wrappedTypeId = semanticTypeRefArgId(semanticProgram, typeId, published, 0);
        normalized = trimTemplateTypeText(wrappedArgs.front());
      } else {
        normalized = trimTemplateTypeText(argList);
      }
      if (extractTopLevelUninitializedTypeText(normalized, unwrappedType)) {
        normalized = std::move(unwrappedType);
      }
      typeId = wrappedTypeId;
      continue;
    }

    if (normalizedBase != "soa" || argList.empty()) {
      return "";
    }

    std::vector<std::string> templateArgs;
    if (!splitTemplateArgs(argList, templateArgs) || templateArgs.size() != 1) {
      return "";
    }

    std::string normalizedArg = trimTemplateTypeText(templateArgs.front());
    if (!normalizedArg.empty() && normalizedArg.front() == '/') {
      normalizedArg.erase(normalizedArg.begin());
    }
    return specializedExperimentalSoaVectorStructPathForElementType(
        normalizedArg);
  }
}

std::string inferExperimentalSoaElementStructPathFromReceiverStruct(
    const std::string &receiverStructPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName) {
  std::string normalizedReceiverStruct = trimTemplateTypeText(receiverStructPath);
  if (!normalizedReceiverStruct.empty() &&
      normalizedReceiverStruct.front() != '/') {
    normalizedReceiverStruct.insert(normalizedReceiverStruct.begin(), '/');
  }
  if (!soa_paths::isExperimentalColumnarVectorSpecializedTypePath(normalizedReceiverStruct)) {
    return "";
  }

  auto defIt = defMap.find(normalizedReceiverStruct);
  if (defIt == defMap.end() || defIt->second == nullptr) {
    return "";
  }

  LayoutFieldBinding storageBinding;
  bool foundStorageBinding = false;
  for (const auto &stmt : defIt->second->statements) {
    if (!stmt.isBinding || stmt.name() != "storage") {
      continue;
    }
    if (!extractExplicitLayoutFieldBinding(stmt, storageBinding)) {
      return "";
    }
    foundStorageBinding = true;
    break;
  }
  if (!foundStorageBinding) {
    return "";
  }

  std::string columnStructPath = trimTemplateTypeText(storageBinding.typeName);
  if (!columnStructPath.empty() && columnStructPath.front() != '/') {
    columnStructPath.insert(columnStructPath.begin(), '/');
  }
  if (columnStructPath.rfind(
          collection_paths::specializedTypePrefix(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName), 0) != 0) {
    return "";
  }

  auto columnIt = defMap.find(columnStructPath);
  if (columnIt == defMap.end() || columnIt->second == nullptr) {
    return "";
  }

  LayoutFieldBinding dataBinding;
  bool foundDataBinding = false;
  for (const auto &stmt : columnIt->second->statements) {
    if (!stmt.isBinding || stmt.name() != "data") {
      continue;
    }
    if (!extractExplicitLayoutFieldBinding(stmt, dataBinding)) {
      return "";
    }
    foundDataBinding = true;
    break;
  }
  if (!foundDataBinding || dataBinding.typeTemplateArg.empty()) {
    return "";
  }

  std::string pointeeType = trimTemplateTypeText(dataBinding.typeTemplateArg);
  std::string pointeeBase;
  std::string pointeeArgs;
  if (!splitTemplateTypeName(pointeeType, pointeeBase, pointeeArgs) ||
      normalizeCollectionBindingTypeName(pointeeBase) != "uninitialized") {
    return "";
  }

  std::string resolvedStructPath;
  if (resolveStructTypeName(pointeeArgs, std::string{}, resolvedStructPath)) {
    return resolvedStructPath;
  }
  return "";
}

// `semanticProgram` and `typeId` name the published type of `typeText` when the text comes from a semantic-product fact.
std::string inferUninitializedTargetStructPath(const std::string &typeText,
                                               const std::string &namespacePrefix,
                                               const ResolveStructTypeNameFn &resolveStructTypeName,
                                               const SemanticProgram *semanticProgram = nullptr,
                                               TypeId typeId = InvalidTypeId) {
  std::string normalized = trimTemplateTypeText(typeText);
  if (normalized.empty()) {
    return "";
  }

  const std::string specializedSoaStruct =
      resolveSpecializedExperimentalSoaVectorStructPath(normalized, semanticProgram, typeId);
  if (!specializedSoaStruct.empty()) {
    return specializedSoaStruct;
  }

  const std::string specializedVectorStruct =
      resolveSpecializedExperimentalVectorStructPath(normalized, semanticProgram, typeId);
  if (!specializedVectorStruct.empty()) {
    return specializedVectorStruct;
  }

  if (isSpecializedExperimentalKeyValueStructPath(normalized)) {
    if (normalized.front() != '/') {
      normalized.insert(normalized.begin(), '/');
    }
    return normalized;
  }

  std::string resolvedStructPath;
  if (resolveStructTypeName(normalized, namespacePrefix, resolvedStructPath)) {
    return resolvedStructPath;
  }

  std::string base;
  std::string argList;
  if (!splitSemanticTypeRef(semanticProgram, typeId, normalized, base, argList)) {
    return "";
  }

  const std::string normalizedBase = normalizeCollectionBindingTypeName(base);
  if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
    std::vector<std::string> wrappedArgs;
    if (!splitTemplateArgs(argList, wrappedArgs) || wrappedArgs.size() != 1) {
      return "";
    }
    // TODO-5322: unwrap `uninitialized<X>` under Reference/Pointer, as
    // TODO-4802 does for args-pack element metadata. Otherwise a
    // `Reference<uninitialized<Pair>>` binding fact resolves to "" while
    // still counting as a semantic fact, which suppresses the local-info
    // fallback and fails struct-parameter matching at helper calls.
    return inferUninitializedTargetStructPath(
        unwrapTopLevelUninitializedTypeText(trimTemplateTypeText(wrappedArgs.front())),
        namespacePrefix,
        resolveStructTypeName,
        semanticProgram,
        semanticTypeRefArgId(semanticProgram, typeId, normalized, 0));
  }
  if (normalizedBase == "vector") {
    return normalizeUninitializedVectorStructPath(base);
  }
  return "";
}

std::string resolveSemanticUninitializedFactText(const SemanticProgram &semanticProgram,
                                                 const std::string &text,
                                                 SymbolId textId) {
  if (textId != InvalidSymbolId) {
    std::string resolvedText =
        std::string(semanticProgramResolveCallTargetString(semanticProgram, textId));
    if (!resolvedText.empty()) {
      return trimTemplateTypeText(resolvedText);
    }
  }
  return trimTemplateTypeText(text);
}

std::string resolveSemanticTryValueStructPath(const Expr &expr,
                                              const SemanticProgram *semanticProgram,
                                              const SemanticProductIndex *semanticIndex,
                                              const ResolveStructTypeNameFn &resolveStructTypeName,
                                              bool &hasSemanticTryFactOut) {
  hasSemanticTryFactOut = false;
  if (semanticProgram == nullptr || semanticIndex == nullptr || expr.semanticNodeId == 0 ||
      expr.kind() != Expr::Kind::Call || !isSimpleCallName(expr, "try")) {
    return "";
  }
  const auto *tryFact = findSemanticProductTryFactBySemanticId(*semanticIndex, expr);
  if (tryFact == nullptr) {
    return "";
  }
  hasSemanticTryFactOut = true;
  const std::string valueTypeText =
      resolveSemanticUninitializedFactText(*semanticProgram, tryFact->valueType, tryFact->valueTypeId);
  if (valueTypeText.empty()) {
    return "";
  }
  return inferUninitializedTargetStructPath(valueTypeText,
                                            expr.namespacePrefix(),
                                            resolveStructTypeName,
                                            semanticProgram,
                                            tryFact->valueTypeIdTyped);
}

std::string resolveSemanticExprStructPath(const Expr &expr,
                                          const SemanticProgram *semanticProgram,
                                          const SemanticProductIndex *semanticIndex,
                                          const ResolveStructTypeNameFn &resolveStructTypeName,
                                          bool &hasSemanticTypeFactOut) {
  hasSemanticTypeFactOut = false;
  if (semanticProgram == nullptr || semanticIndex == nullptr || expr.semanticNodeId == 0) {
    return "";
  }

  if (const auto *collectionFact =
          findSemanticProductCollectionSpecialization(*semanticIndex, expr)) {
    hasSemanticTypeFactOut = true;
    std::string structPath = collectionFact->structPath;
    if (collectionFact->structPathId != InvalidSymbolId) {
      structPath = std::string(
          semanticProgramResolveCallTargetString(*semanticProgram,
                                                 collectionFact->structPathId));
    }
    structPath = trimTemplateTypeText(structPath);
    if (!structPath.empty()) {
      return structPath;
    }
  }

  std::string typeText;
  TypeId typeId = InvalidTypeId;
  if (const auto *bindingFact = findSemanticProductBindingFact(*semanticIndex, expr)) {
    hasSemanticTypeFactOut = true;
    typeText = resolveSemanticUninitializedFactText(
        *semanticProgram, bindingFact->bindingTypeText, bindingFact->bindingTypeTextId);
    typeId = bindingFact->bindingTypeId;
  } else if (const auto *localAutoFact = findSemanticProductLocalAutoFactBySemanticId(
                 *semanticIndex, expr)) {
    hasSemanticTypeFactOut = true;
    typeText = resolveSemanticUninitializedFactText(
        *semanticProgram, localAutoFact->bindingTypeText, localAutoFact->bindingTypeTextId);
    typeId = localAutoFact->bindingTypeId;
  } else if (const auto *queryFact = findSemanticProductQueryFactBySemanticId(
                 *semanticIndex, expr)) {
    hasSemanticTypeFactOut = true;
    typeText = resolveSemanticUninitializedFactText(
        *semanticProgram, queryFact->bindingTypeText, queryFact->bindingTypeTextId);
    typeId = queryFact->bindingTypeId;
    if (typeText.empty()) {
      typeText = resolveSemanticUninitializedFactText(
          *semanticProgram, queryFact->queryTypeText, queryFact->queryTypeTextId);
      typeId = queryFact->queryTypeId;
    }
  }
  if (!hasSemanticTypeFactOut || typeText.empty()) {
    return "";
  }
  // The only read of a task handle is its wait (a name in a multi-wait tuple), whose value is the task's result.
  constexpr std::string_view TaskPrefix = "Task<";
  if (expr.kind() == Expr::Kind::Name && typeText.size() > TaskPrefix.size() &&
      typeText.compare(0, TaskPrefix.size(), TaskPrefix) == 0 && typeText.back() == '>') {
    typeText = typeText.substr(TaskPrefix.size(), typeText.size() - TaskPrefix.size() - 1);
    typeId = InvalidTypeId;
  }
  return inferUninitializedTargetStructPath(
      typeText, expr.namespacePrefix(), resolveStructTypeName, semanticProgram, typeId);
}

// The struct path of the type of the expression's HIR node (the local of a binding), "" for a type that is no struct;
// `hasHirTypeOut` is false when the HIR in scope has no typed node for `expr` and for a construction (a call spelled as
// a struct or builtin collection), which the semantic facts and the call-target chain still answer.
std::string resolveHirExprStructPath(const Expr &expr,
                                     const ResolveStructTypeNameFn &resolveStructTypeName,
                                     bool &hasHirTypeOut) {
  hasHirTypeOut = false;
  const HirIndex *index = currentHirIndex();
  if (index == nullptr || expr.semanticNodeId == 0) {
    return "";
  }
  TypeId typeId = InvalidTypeId;
  bool isConstruction = false;
  if (expr.kind() == Expr::Kind::Call && !expr.isMethodCall && !expr.isBinding) {
    // A call spelled as the name of a struct or of a builtin collection constructs a value.
    std::string constructed;
    const std::string callName = expr.name();
    isConstruction = resolveStructTypeName(callName, expr.namespacePrefix(), constructed) ||
                     (!expr.templateArgs().empty() &&
                      (callName == "map" || callName == "soa" || callName == "vector"));
  }
  if (expr.isBinding) {
    const HirLocalDecl *local = index->findLocal(expr.semanticNodeId);
    if (local == nullptr) {
      return "";
    }
    typeId = local->typeId;
  } else {
    const HirExpr *node = index->findExpr(expr.semanticNodeId);
    if (node == nullptr) {
      return "";
    }
    typeId = node->typeId;
    isConstruction = isConstruction || std::holds_alternative<HirConstructExpr>(node->payload);
  }
  if (typeId == InvalidTypeId) {
    return "";
  }
  if (isConstruction) {
    return "";
  }
  hasHirTypeOut = true;
  return structPathOfHirTypeText(std::string(index->module().typeText(typeId)),
                                 expr.namespacePrefix(),
                                 resolveStructTypeName,
                                 expr.kind() == Expr::Kind::Name);
}

} // namespace

std::string inferStructPathFromCallTargetWithFieldBindingIndex(
    const Expr &expr,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const InferDefinitionStructReturnPathFn &inferDefinitionStructReturnPath) {
  return inferStructPathFromCallTarget(
      expr,
      resolveExprPath,
      [&](const std::string &resolvedPath) {
        return hasUninitializedFieldBindingsForStructPath(fieldIndex, resolvedPath);
      },
      inferDefinitionStructReturnPath);
}

std::string inferStructPathFromCallTargetWithFieldBindingIndexAndVisited(
    const Expr &expr,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const InferDefinitionStructReturnPathWithVisitedFn &inferDefinitionStructReturnPath,
    std::unordered_set<std::string> &visitedDefs) {
  return inferStructPathFromCallTargetWithFieldBindingIndex(
      expr,
      resolveExprPath,
      fieldIndex,
      [&](const std::string &resolvedPath) {
        return inferDefinitionStructReturnPath(resolvedPath, visitedDefs);
      });
}

std::string inferStructReturnPathFromDefinitionMapWithVisited(
    const std::string &defPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const InferStructReturnExprWithVisitedFn &inferStructReturnExprPath,
    std::unordered_set<std::string> &visitedDefs) {
  if (defPath.empty()) {
    return "";
  }
  if (!visitedDefs.insert(defPath).second) {
    return "";
  }
  const Definition *resolvedDef = resolveDefinitionByPath(defMap, defPath);
  if (resolvedDef == nullptr) {
    return "";
  }
  return inferStructReturnPathFromDefinition(
      *resolvedDef,
      resolveStructTypeName,
      [&](const Expr &expr) { return inferStructReturnExprPath(expr, visitedDefs); });
}

std::string inferStructReturnPathFromDefinitionMap(
    const std::string &defPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const InferStructReturnExprWithVisitedFn &inferStructReturnExprPath) {
  std::unordered_set<std::string> visitedDefs;
  return inferStructReturnPathFromDefinitionMapWithVisited(
      defPath, defMap, resolveStructTypeName, inferStructReturnExprPath, visitedDefs);
}

std::string inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndexWithVisited(
    const std::string &defPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    std::unordered_set<std::string> &visitedDefs) {
  return inferStructReturnPathFromDefinitionMapWithVisited(
      defPath,
      defMap,
      resolveStructTypeName,
      [&](const Expr &expr, std::unordered_set<std::string> &visitedIn) {
        return inferStructPathFromCallTargetWithFieldBindingIndexAndVisited(
            expr,
            resolveExprPath,
            fieldIndex,
            [&](const std::string &nestedDefPath, std::unordered_set<std::string> &nestedVisited) {
              return inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndexWithVisited(
                  nestedDefPath, defMap, resolveStructTypeName, resolveExprPath, fieldIndex, nestedVisited);
            },
            visitedIn);
      },
      visitedDefs);
}

std::string inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndex(
    const std::string &defPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex) {
  std::unordered_set<std::string> visitedDefs;
  return inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndexWithVisited(
      defPath, defMap, resolveStructTypeName, resolveExprPath, fieldIndex, visitedDefs);
}

std::string inferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
    const Expr &expr,
    const LocalMap &localsIn,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot) {
  return inferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
      expr,
      localsIn,
      defMap,
      resolveStructTypeName,
      resolveExprPath,
      fieldIndex,
      resolveStructFieldSlot,
      nullptr,
      nullptr);
}

std::string inferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
    const Expr &expr,
    const LocalMap &localsIn,
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    const SemanticProgram *semanticProgram,
    const SemanticProductIndex *semanticIndex) {
  std::function<std::string(const Expr &, const LocalMap &)> inferStructExprPath;
  std::unordered_set<std::string> visitedDefs;
  inferStructExprPath = [&](const Expr &exprIn, const LocalMap &localsInExpr) -> std::string {
    bool hasSemanticTypeFact = false;
    std::string semanticStructPath =
        resolveHirExprStructPath(exprIn, resolveStructTypeName, hasSemanticTypeFact);
    if (!hasSemanticTypeFact) {
      semanticStructPath = resolveSemanticExprStructPath(
          exprIn, semanticProgram, semanticIndex, resolveStructTypeName, hasSemanticTypeFact);
    }
    if (!semanticStructPath.empty() || hasSemanticTypeFact) {
      return semanticStructPath;
    }

    const std::string nameStructPath = inferStructPathFromNameExpr(exprIn, localsInExpr);
    if (!nameStructPath.empty()) {
      return nameStructPath;
    }
    if (exprIn.kind() == Expr::Kind::Name) {
      std::string resolvedTypePath;
      if (resolveStructTypeName(exprIn.name(), exprIn.namespacePrefix(), resolvedTypePath)) {
        return resolvedTypePath;
      }
      return "";
    }
    if (exprIn.kind() == Expr::Kind::Call) {
      const std::string scopedCallPath = resolveScopedCallPath(exprIn);
      const auto isBareOrInternalSoaHelper = [&](std::string_view helperName) {
        const std::string helperText(helperName);
        if (isSimpleCallName(exprIn, helperText.c_str())) {
          return true;
        }
        return scopedCallPath == "/" + helperText ||
               scopedCallPath == collection_paths::modulePrefix(collection_paths::kInternalSoaStorageFolder) + helperText;
      };
      if (!exprIn.isMethodCall && !exprIn.isFieldAccess && isSimpleCallName(exprIn, "pick") &&
          exprIn.args().size() == 1 &&
          (exprIn.hasBodyArguments || !exprIn.bodyArguments().empty())) {
        const std::string sumStructPath = inferStructExprPath(exprIn.args().front(), localsInExpr);
        auto sumIt = defMap.find(sumStructPath);
        if (sumIt == defMap.end() || sumIt->second == nullptr ||
            !definitionHasTransform(*sumIt->second, "sum")) {
          return "";
        }
        const Definition &sumDef = *sumIt->second;
        auto findSumVariantByName = [&](const std::string &variantName) -> const SumVariant * {
          for (const SumVariant &candidate : sumDef.sumVariants) {
            if (candidate.name == variantName) {
              return &candidate;
            }
          }
          return nullptr;
        };
        auto isPayloadArm = [](const Expr &arm) {
          const bool hasNamedArgs =
              std::any_of(arm.argNames().begin(), arm.argNames().end(), [](const auto &argName) {
                return argName.has_value();
              });
          return arm.kind() == Expr::Kind::Call && !arm.isBinding && !arm.isMethodCall &&
                 !arm.isFieldAccess && arm.hasBodyArguments && arm.templateArgs().empty() &&
                 !hasNamedArgs && arm.args().size() == 1 &&
                 arm.args().front().kind() == Expr::Kind::Name;
        };
        auto isUnitCallArm = [](const Expr &arm) {
          const bool hasNamedArgs =
              std::any_of(arm.argNames().begin(), arm.argNames().end(), [](const auto &argName) {
                return argName.has_value();
              });
          return arm.kind() == Expr::Kind::Call && !arm.isBinding && !arm.isMethodCall &&
                 !arm.isFieldAccess && arm.hasBodyArguments && arm.templateArgs().empty() &&
                 !hasNamedArgs && arm.args().empty();
        };
        auto isUnitBindingArm = [](const Expr &arm) {
          return arm.kind() == Expr::Kind::Call && arm.isBinding && !arm.isMethodCall &&
                 !arm.isFieldAccess && !arm.name().empty() && arm.transforms().empty() &&
                 arm.templateArgs().empty() && !arm.hasBodyArguments &&
                 arm.bodyArguments().empty() && arm.args().size() == 1 &&
                 arm.argNames().size() == 1 && !arm.argNames().front().has_value();
        };
        auto armBodyExprs = [&](const Expr &arm) {
          std::vector<const Expr *> out;
          if (isPayloadArm(arm) || isUnitCallArm(arm)) {
            out.reserve(arm.bodyArguments().size());
            for (const Expr &bodyExpr : arm.bodyArguments()) {
              out.push_back(&bodyExpr);
            }
            return out;
          }
          if (!isUnitBindingArm(arm)) {
            return out;
          }
          const Expr &initializer = arm.args().front();
          if (initializer.kind() == Expr::Kind::Call && initializer.name() == "block" &&
              initializer.hasBodyArguments && initializer.args().empty()) {
            out.reserve(initializer.bodyArguments().size());
            for (const Expr &bodyExpr : initializer.bodyArguments()) {
              out.push_back(&bodyExpr);
            }
            return out;
          }
          out.push_back(&initializer);
          return out;
        };
        std::string resultStructPath;
        bool sawAggregateResult = false;
        for (const Expr &arm : exprIn.bodyArguments()) {
          const bool payloadArm = isPayloadArm(arm);
          const bool unitArm = isUnitCallArm(arm) || isUnitBindingArm(arm);
          if (!payloadArm && !unitArm) {
            return "";
          }
          const SumVariant *variant = findSumVariantByName(arm.name());
          if (variant == nullptr || variant->hasPayload != payloadArm) {
            return "";
          }
          LocalMap branchLocals = localsInExpr;
          if (payloadArm) {
            std::string payloadType = !variant->payloadTypeText.empty()
                                          ? trimTemplateTypeText(variant->payloadTypeText)
                                          : trimTemplateTypeText(variant->payloadType);
            if (variant->payloadTypeText.empty() && !variant->payloadTemplateArgs.empty()) {
              payloadType += "<" + joinTemplateArgsText(variant->payloadTemplateArgs) + ">";
            }
            std::string payloadStructPath;
            resolveStructTypeName(payloadType, sumDef.namespacePrefix, payloadStructPath);
            LocalInfo payloadInfo;
            payloadInfo.kind = LocalInfo::Kind::Value;
            payloadInfo.valueKind =
                payloadStructPath.empty() ? LocalInfo::ValueKind::Unknown : LocalInfo::ValueKind::Int64;
            payloadInfo.structTypeName = payloadStructPath;
            branchLocals.emplace(arm.args().front().name(), payloadInfo);
          }
          const Expr *valueExpr = nullptr;
          bool sawReturn = false;
          for (const Expr *bodyExprPtr : armBodyExprs(arm)) {
            const Expr &bodyExpr = *bodyExprPtr;
            if (bodyExpr.isBinding) {
              continue;
            }
            if (isSimpleCallName(bodyExpr, "return")) {
              if (bodyExpr.args().size() != 1) {
                return "";
              }
              valueExpr = &bodyExpr.args().front();
              sawReturn = true;
              continue;
            }
            if (!sawReturn) {
              valueExpr = &bodyExpr;
            }
          }
          if (valueExpr == nullptr) {
            return "";
          }
          const std::string branchStructPath = inferStructExprPath(*valueExpr, branchLocals);
          if (branchStructPath.empty()) {
            return "";
          }
          if (!sawAggregateResult) {
            resultStructPath = branchStructPath;
            sawAggregateResult = true;
            continue;
          }
          if (branchStructPath != resultStructPath) {
            return "";
          }
        }
        return sawAggregateResult ? resultStructPath : std::string{};
      }
      if (!exprIn.isMethodCall && exprIn.args().empty() && exprIn.templateArgs().empty() &&
          exprIn.bodyArguments().empty()) {
        Expr syntheticNameExpr;
        syntheticNameExpr.setKind(Expr::Kind::Name);
        syntheticNameExpr.setName(exprIn.name());
        syntheticNameExpr.setNamespacePrefix(exprIn.namespacePrefix());
        const std::string localStructPath = inferStructPathFromNameExpr(syntheticNameExpr, localsInExpr);
        if (!localStructPath.empty()) {
          return localStructPath;
        }
      }
      if (!exprIn.isMethodCall && exprIn.name() == "uninitialized" && exprIn.args().empty() &&
          exprIn.templateArgs().size() == 1) {
        return inferUninitializedTargetStructPath(
            exprIn.templateArgs().front(), exprIn.namespacePrefix(), resolveStructTypeName);
      }
      if (!exprIn.isMethodCall && !exprIn.isFieldAccess && exprIn.isBraceConstructor &&
          !exprIn.name().empty()) {
        std::string constructorType = trimTemplateTypeText(exprIn.name());
        if (!exprIn.templateArgs().empty()) {
          constructorType += "<" + joinTemplateArgsText(exprIn.templateArgs()) + ">";
        }
        const std::string constructorStruct = inferUninitializedTargetStructPath(
            constructorType, exprIn.namespacePrefix(), resolveStructTypeName);
        if (!constructorStruct.empty()) {
          return constructorStruct;
        }
      }
      if (!exprIn.isMethodCall && isBareOrInternalSoaHelper("location") &&
          exprIn.args().size() == 1) {
        return inferStructExprPath(exprIn.args().front(), localsInExpr);
      }
      if (!exprIn.isMethodCall && isBareOrInternalSoaHelper("dereference") &&
          exprIn.args().size() == 1) {
        return inferStructExprPath(exprIn.args().front(), localsInExpr);
      }
      if (!exprIn.isMethodCall && isSimpleCallName(exprIn, "try") && exprIn.args().size() == 1) {
        bool hasSemanticTryFact = false;
        const std::string semanticTryStruct = resolveSemanticTryValueStructPath(
            exprIn, semanticProgram, semanticIndex, resolveStructTypeName, hasSemanticTryFact);
        if (!semanticTryStruct.empty() || hasSemanticTryFact) {
          return semanticTryStruct;
        }
        const Expr &resultExpr = exprIn.args().front();
        if (resultExpr.kind() == Expr::Kind::Name) {
          auto localIt = localsInExpr.find(resultExpr.name());
          if (localIt != localsInExpr.end() && !localIt->second.resultValueStructType.empty()) {
            return localIt->second.resultValueStructType;
          }
        }
        if (resultExpr.kind() == Expr::Kind::Call && resultExpr.isMethodCall &&
            resultExpr.args().size() == 2 && resultExpr.args().front().kind() == Expr::Kind::Name &&
            resultExpr.args().front().name() == "Result" && resultExpr.name() == "ok") {
          return inferStructExprPath(resultExpr.args()[1], localsInExpr);
        }
      }
      if (!exprIn.isMethodCall && exprIn.templateArgs().size() == 2) {
        std::string collectionName;
        if (getBuiltinCollectionName(exprIn, collectionName) && collectionName == "map") {
          const std::string keyValueType =
              "map<" + trimTemplateTypeText(exprIn.templateArgs().front()) + ", " +
              trimTemplateTypeText(exprIn.templateArgs().back()) + ">";
          const std::string inferredKeyValueStruct = inferUninitializedTargetStructPath(
              keyValueType, exprIn.namespacePrefix(), resolveStructTypeName);
          if (!inferredKeyValueStruct.empty()) {
            return inferredKeyValueStruct;
          }
        }
      }
      const std::string canonicalSoaGetPath =
          soa_paths::canonicalizeLegacySoaGetHelperPath(scopedCallPath);
      const std::string canonicalSoaRefPath =
          soa_paths::canonicalizeLegacySoaRefHelperPath(scopedCallPath);
      const bool isSoaGetLikeHelper =
          soa_paths::isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, "get") ||
          soa_paths::isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, collection_helpers::kGetRef);
      const bool isSoaRefLikeHelper =
          soa_paths::isLegacyOrCanonicalSoaHelperPath(canonicalSoaRefPath, "ref") ||
          soa_paths::isLegacyOrCanonicalSoaHelperPath(canonicalSoaRefPath, collection_helpers::kRefRef);
      if ((isBareOrInternalSoaHelper("get") || isBareOrInternalSoaHelper("ref") ||
           isSoaGetLikeHelper || isSoaRefLikeHelper) &&
          exprIn.args().size() == 2) {
        const std::string receiverStruct = inferStructExprPath(exprIn.args().front(), localsInExpr);
        const std::string elementStruct =
            inferExperimentalSoaElementStructPathFromReceiverStruct(
                receiverStruct, defMap, resolveStructTypeName);
        if (!elementStruct.empty()) {
          return elementStruct;
        }
      }
      if (exprIn.isFieldAccess && exprIn.args().size() == 1) {
        const std::string receiverStruct = inferStructExprPath(exprIn.args().front(), localsInExpr);
        if (!receiverStruct.empty()) {
          auto fieldIt = fieldIndex.find(receiverStruct);
          if (fieldIt != fieldIndex.end()) {
            for (const auto &field : fieldIt->second) {
              if (!field.isStatic || field.name != exprIn.name()) {
                continue;
              }
              std::string staticFieldStruct;
              if (resolveStructTypeName(
                      field.typeName, exprIn.namespacePrefix(), staticFieldStruct)) {
                return staticFieldStruct;
              }
              return "";
            }
          }
        }
      }
      std::string accessName;
      std::string publishedKeyValueHelperName;
      const StdlibSurfaceMetadata *keyValueHelperMetadata =
          keyValueHelperSurfaceMetadataForUninitializedStructs();
      const bool isExplicitKeyValueArgsPackAt =
          !exprIn.isMethodCall && keyValueHelperMetadata != nullptr &&
          resolvePublishedStdlibSurfaceExprMemberName(
              exprIn, keyValueHelperMetadata->id, publishedKeyValueHelperName) &&
          publishedKeyValueHelperName == "at" && exprIn.args().size() == 2;
      if ((getBuiltinArrayAccessName(exprIn, accessName) && exprIn.args().size() == 2) ||
          isExplicitKeyValueArgsPackAt) {
        const Expr &accessReceiver = exprIn.args().front();
        if (accessReceiver.kind() == Expr::Kind::Name) {
          auto receiverIt = localsInExpr.find(accessReceiver.name());
          if (receiverIt != localsInExpr.end() && receiverIt->second.isArgsPack &&
              !receiverIt->second.isFileHandle &&
              !receiverIt->second.structTypeName.empty()) {
            return receiverIt->second.structTypeName;
          }
        }
      }
      const std::string fieldAccessStruct = inferStructPathFromFieldAccessCall(
          exprIn, localsInExpr, inferStructExprPath, resolveStructFieldSlot);
      if (!fieldAccessStruct.empty() || exprIn.isFieldAccess) {
        return fieldAccessStruct;
      }
      if (!exprIn.isMethodCall) {
        const std::string resolvedPath = resolveExprPath(exprIn);
        const std::string rawCallPath = resolveScopedCallPath(exprIn);
        const std::string slashPrefixedRawCallPath =
            (!rawCallPath.empty() && rawCallPath.front() != '/') ? "/" + rawCallPath : rawCallPath;
        auto inferPublishedKeyValueConstructorStruct = [&](const std::string &candidatePath) {
          const std::string publishedKeyValueStruct =
              inferPublishedKeyValueStorageStructPathFromConstructorPath(candidatePath);
          if (!publishedKeyValueStruct.empty()) {
            return publishedKeyValueStruct;
          }
          return std::string{};
        };
        if (exprIn.templateArgs().size() == 2 && [&]() {
              const StdlibSurfaceMetadata *metadata =
                  keyValueConstructorSurfaceMetadataForUninitializedStructs();
              return metadata != nullptr &&
                     isPublishedStdlibSurfaceConstructorExpr(exprIn,
                                                             metadata->id);
            }()) {
          const std::string keyValueType =
              "map<" + trimTemplateTypeText(exprIn.templateArgs().front()) + ", " +
              trimTemplateTypeText(exprIn.templateArgs().back()) + ">";
          const std::string templateStruct = inferUninitializedTargetStructPath(
              keyValueType, exprIn.namespacePrefix(), resolveStructTypeName);
          if (!templateStruct.empty()) {
            return templateStruct;
          }
        }
        if (const std::string publishedStruct = inferPublishedKeyValueConstructorStruct(resolvedPath);
            !publishedStruct.empty()) {
          return publishedStruct;
        }
        if (rawCallPath != resolvedPath) {
          if (const std::string publishedStruct = inferPublishedKeyValueConstructorStruct(rawCallPath);
              !publishedStruct.empty()) {
            return publishedStruct;
          }
        }
        if (slashPrefixedRawCallPath != resolvedPath &&
            slashPrefixedRawCallPath != rawCallPath) {
          if (const std::string publishedStruct =
                  inferPublishedKeyValueConstructorStruct(slashPrefixedRawCallPath);
              !publishedStruct.empty()) {
            return publishedStruct;
          }
        }
        auto defIt = defMap.find(resolvedPath);
        if (defIt == defMap.end() && rawCallPath != resolvedPath) {
          defIt = defMap.find(rawCallPath);
        }
        if (defIt == defMap.end() && slashPrefixedRawCallPath != resolvedPath &&
            slashPrefixedRawCallPath != rawCallPath) {
          defIt = defMap.find(slashPrefixedRawCallPath);
        }
        if (defIt != defMap.end() && defIt->second != nullptr) {
          const std::string definitionPath = defIt->second->fullPath;
          if (isStructDefinition(*defIt->second)) {
            return definitionPath;
          }
          auto inferExplicitStructReturnPath = [&](const Definition &def) -> std::string {
            for (const auto &transform : def.transforms) {
              if (transform.name != "return" || transform.templateArgs.size() != 1) {
                continue;
              }
              std::string candidateType = transform.templateArgs.front();
              std::string base;
              std::string argText;
              if (splitTemplateTypeName(candidateType, base, argText) &&
                  (base == "Reference" || base == "Pointer")) {
                std::vector<std::string> args;
                if (splitTemplateArgs(argText, args) && args.size() == 1) {
                  candidateType = args.front();
                } else {
                  candidateType = argText;
                }
              }
              if (candidateType.empty()) {
                continue;
              }
              std::string inferredReturnStruct = inferUninitializedTargetStructPath(
                  candidateType, exprIn.namespacePrefix(), resolveStructTypeName);
              if (!inferredReturnStruct.empty()) {
                return inferredReturnStruct;
              }
              if (candidateType.front() == '/') {
                return candidateType;
              }
            }
            return "";
          };
          const std::string explicitReturnStruct =
              inferExplicitStructReturnPath(*defIt->second);
          if (!explicitReturnStruct.empty()) {
            return explicitReturnStruct;
          }
          auto inferForwardedCallArgStruct = [&](const Definition &def) -> std::string {
            std::string forwardedParamName;
            if (!resolveForwardedReturnParameterName(def, forwardedParamName)) {
              return "";
            }
            const Expr *forwardedArg =
                resolveCallArgumentForParameter(exprIn, def, forwardedParamName);
            if (forwardedArg == nullptr ||
                isForwardedKeyValueNewConstructor(*forwardedArg)) {
              return "";
            }
            return inferStructExprPath(*forwardedArg, localsInExpr);
          };
          if (const std::string forwardedStruct =
                  inferForwardedCallArgStruct(*defIt->second);
              !forwardedStruct.empty()) {
            return forwardedStruct;
          }
          const std::string indexedStruct = inferStructPathFromCallTargetWithFieldBindingIndex(
              exprIn,
              resolveExprPath,
              fieldIndex,
              [&](const std::string &defPath) {
                return inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndex(
                    defPath, defMap, resolveStructTypeName, resolveExprPath, fieldIndex);
              });
          if (!indexedStruct.empty()) {
            return indexedStruct;
          }
          if (visitedDefs.insert(definitionPath).second) {
            const Definition &nestedDef = *defIt->second;
            std::string returnedStruct = inferStructReturnPathFromDefinition(
                nestedDef,
                resolveStructTypeName,
                [&](const Expr &nestedExpr) { return inferStructExprPath(nestedExpr, localsInExpr); });
            visitedDefs.erase(definitionPath);
            if (!returnedStruct.empty()) {
              return returnedStruct;
            }
          }
        }
      }
      if (exprIn.isMethodCall && !exprIn.args().empty()) {
        const std::string receiverStruct = inferStructExprPath(exprIn.args().front(), localsInExpr);
        if (!receiverStruct.empty()) {
          const std::string methodPath = receiverStruct + "/" + exprIn.name();
          if (defMap.count(methodPath) > 0) {
            const std::string methodStruct = inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndex(
                methodPath, defMap, resolveStructTypeName, resolveExprPath, fieldIndex);
            if (!methodStruct.empty()) {
              return methodStruct;
            }
          }
        }
      }
      return inferStructPathFromCallTargetWithFieldBindingIndex(
          exprIn,
          resolveExprPath,
          fieldIndex,
          [&](const std::string &defPath) {
            return inferStructReturnPathFromDefinitionMapByCallTargetWithFieldIndex(
                defPath, defMap, resolveStructTypeName, resolveExprPath, fieldIndex);
          });
    }
    return "";
  };
  return inferStructExprPath(expr, localsIn);
}

InferStructExprWithLocalsFn makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot) {
  return makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
      defMap,
      resolveStructTypeName,
      resolveExprPath,
      fieldIndex,
      resolveStructFieldSlot,
      nullptr);
}

InferStructExprWithLocalsFn makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
    const std::unordered_map<std::string, const Definition *> &defMap,
    const ResolveStructTypeNameFn &resolveStructTypeName,
    const ExprStringFn &resolveExprPath,
    const UninitializedFieldBindingIndex &fieldIndex,
    const ResolveStructFieldSlotFn &resolveStructFieldSlot,
    const SemanticProgram *semanticProgram) {
  SemanticProductIndex semanticIndex = buildSemanticProductIndex(semanticProgram);
  return [defMap,
          resolveStructTypeName,
          resolveExprPath,
          fieldIndex,
          resolveStructFieldSlot,
          semanticProgram,
          semanticIndex](const Expr &expr, const LocalMap &localsIn) {
    return inferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
        expr,
        localsIn,
        defMap,
        resolveStructTypeName,
        resolveExprPath,
        fieldIndex,
        resolveStructFieldSlot,
        semanticProgram,
        &semanticIndex);
  };
}

} // namespace primec::ir_lowerer
