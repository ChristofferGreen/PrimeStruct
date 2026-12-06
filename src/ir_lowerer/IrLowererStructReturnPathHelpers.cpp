#include "primec/ir_lowerer/IrLowererStructReturnPathHelpers.h"

#include "IrLowererRecursionAnalysis.h"

#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStructFieldBindingHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <string_view>
#include "primec/support/CollectionSpellingClassifier.h"

namespace primec::ir_lowerer {

namespace {

bool isCollectionVectorConstructorPath(std::string path) {
  if (!path.empty() && path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  const std::string prefix = vectorBackingMemberRoot();
  const std::string_view Prefix(prefix.data(), prefix.size());
  if (path.rfind(Prefix, 0) != 0) {
    return false;
  }
  std::string leaf = path.substr(Prefix.size());
  const size_t generatedSuffix = leaf.find("__");
  if (generatedSuffix != std::string::npos) {
    leaf.erase(generatedSuffix);
  }
  return leaf == "vector" || leaf == collectionWrapperAlias("vector", "New") ||
         leaf == collectionWrapperAlias("vector", "Single") ||
         leaf == collectionWrapperAlias("vector", "Pair") ||
         leaf == collectionWrapperAlias("vector", "Triple") ||
         leaf == collectionWrapperAlias("vector", "Quad") ||
         leaf == collectionWrapperAlias("vector", "Quint") ||
         leaf == collectionWrapperAlias("vector", "Sext") ||
         leaf == collectionWrapperAlias("vector", "Sept") ||
         leaf == collectionWrapperAlias("vector", "Oct");
}

std::string resolveSpecializedExperimentalVectorReturnPath(
    std::string typeText) {
  typeText = trimTemplateTypeText(typeText);
  while (!typeText.empty()) {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(typeText, base, argText)) {
      break;
    }
    base = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
    std::vector<std::string> args;
    if ((base != "Reference" && base != "Pointer") ||
        !splitTemplateArgs(argText, args) || args.size() != 1) {
      break;
    }
    typeText = trimTemplateTypeText(args.front());
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(typeText, base, argText)) {
    return "";
  }
  base = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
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

std::string resolveSpecializedExperimentalSoaVectorReturnPath(
    std::string typeText) {
  typeText = trimTemplateTypeText(typeText);
  while (!typeText.empty()) {
    std::string base;
    std::string argText;
    if (!splitTemplateTypeName(typeText, base, argText)) {
      break;
    }
    base = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
    std::vector<std::string> args;
    if ((base != "Reference" && base != "Pointer") ||
        !splitTemplateArgs(argText, args) || args.size() != 1) {
      break;
    }
    typeText = trimTemplateTypeText(args.front());
  }

  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(typeText, base, argText)) {
    return "";
  }
  base = normalizeDeclaredCollectionTypeBase(trimTemplateTypeText(base));
  if (base != "soa") {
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
  return specializedExperimentalSoaVectorStructPathForElementType(
      normalizedArg);
}

std::string resolveUniqueStructByLeafName(const std::string &typeName,
                                          const std::unordered_set<std::string> &structNames) {
  if (typeName.empty() || typeName.front() == '/') {
    return "";
  }
  const std::string suffix = "/" + typeName;
  std::string uniqueMatch;
  for (const auto &path : structNames) {
    if (path.size() < suffix.size() ||
        path.compare(path.size() - suffix.size(), suffix.size(), suffix) != 0) {
      continue;
    }
    if (!uniqueMatch.empty() && uniqueMatch != path) {
      return "";
    }
    uniqueMatch = path;
  }
  return uniqueMatch;
}

std::string normalizeCollectionMethodName(std::string methodName) {
  if (!methodName.empty() && methodName.front() == '/') {
    methodName.erase(methodName.begin());
  }
  const std::string vectorPrefix =
      vectorBuiltinStructNormalizedPath().substr(1) + "/";
  const std::string arrayPrefix = "array/";
  const std::string stdVectorPrefix =
      collectionMemberRoot("vector", false);
  const std::string mapPrefix =
      keyValueCollectionAliasRoot(false) + "/";
  const std::string stdMapPrefix =
      collectionMemberRoot("map", false);
  if (methodName.rfind(vectorPrefix, 0) == 0) {
    return methodName.substr(vectorPrefix.size());
  }
  if (methodName.rfind(arrayPrefix, 0) == 0) {
    return methodName.substr(arrayPrefix.size());
  }
  if (methodName.rfind(stdVectorPrefix, 0) == 0) {
    return methodName.substr(stdVectorPrefix.size());
  }
  if (methodName.rfind(mapPrefix, 0) == 0) {
    return methodName.substr(mapPrefix.size());
  }
  if (methodName.rfind(stdMapPrefix, 0) == 0) {
    return methodName.substr(stdMapPrefix.size());
  }
  return methodName;
}

std::string inferBuiltinCollectionReceiverPath(
    const Expr &expr,
    const std::unordered_map<std::string, LayoutFieldBinding> &knownFields) {
  auto normalizeBuiltinCollectionName = [](const std::string &typeName) -> std::string {
    if (typeName == "vector" || typeName == "array" || typeName == "map" || typeName == "string") {
      return "/" + typeName;
    }
    if (typeName.rfind("vector<", 0) == 0) {
      return collection_helpers::kRootedVector;
    }
    if (typeName.rfind("array<", 0) == 0) {
      return collection_helpers::kRootedArray;
    }
    if (typeName.rfind("map<", 0) == 0) {
      return collection_helpers::kRootedMap;
    }
    return "";
  };

  if (expr.kind() == Expr::Kind::Name) {
    auto fieldIt = knownFields.find(expr.name());
    if (fieldIt == knownFields.end()) {
      return "";
    }
    std::string fieldType = fieldIt->second.typeName;
    if ((fieldType == "Reference" || fieldType == "Pointer") && !fieldIt->second.typeTemplateArg.empty()) {
      fieldType = fieldIt->second.typeTemplateArg;
    }
    return normalizeBuiltinCollectionName(fieldType);
  }

  if (expr.kind() == Expr::Kind::Call) {
    std::string collectionName;
    if (getBuiltinCollectionName(expr, collectionName)) {
      return normalizeBuiltinCollectionName(collectionName);
    }
  }

  return "";
}

std::vector<std::string> collectionMethodPathCandidates(const std::string &receiverStruct,
                                                        const std::string &methodName,
                                                        const std::string &rawMethodName) {
  if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Vector)) {
    std::vector<std::string> candidates = {
        stdlibSurfaceCanonicalHelperPath(StdlibSurfaceId::CollectionsManifestSurface0, methodName)};
    if (classifierArrayVectorCompatibilitySuffixAllowed(methodName)) {
      candidates.push_back(collection_helpers::kRootedArrayPrefix + methodName);
    }
    return candidates;
  }
  if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Array)) {
    std::vector<std::string> candidates = {
        collection_helpers::kRootedArrayPrefix + methodName,
    };
    if (classifierArrayVectorCompatibilitySuffixAllowed(methodName)) {
      candidates.push_back(
          stdlibSurfaceCanonicalHelperPath(StdlibSurfaceId::CollectionsManifestSurface0, methodName));
    }
    return candidates;
  }
  if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Map)) {
    std::string normalizedRawMethodName = rawMethodName;
    if (!normalizedRawMethodName.empty() && normalizedRawMethodName.front() == '/') {
      normalizedRawMethodName.erase(normalizedRawMethodName.begin());
    }
    const std::string mapPrefix =
        keyValueCollectionAliasRoot(false) + "/";
    const std::string stdMapPrefix =
        collectionMemberRoot("map", false);
    if (normalizedRawMethodName.rfind(mapPrefix, 0) == 0) {
      return {keyValueCollectionAliasRoot() + "/" + methodName};
    }
    if (normalizedRawMethodName.rfind(stdMapPrefix, 0) == 0) {
      return {canonicalKeyValueHelperPath(methodName)};
    }
    return {canonicalKeyValueHelperPath(methodName)};
  }
  return {receiverStruct + "/" + methodName};
}

std::string preferCollectionHelperPath(const std::string &path,
                                       const std::unordered_map<std::string, const Definition *> &defMap) {
  std::string preferred = path;
  if (collection_helpers::isRootedArrayPath(preferred) && defMap.count(preferred) == 0) {
    const std::string suffix = preferred.substr(std::string(collection_helpers::kRootedArrayPrefix).size());
    if (classifierArrayVectorCompatibilitySuffixAllowed(suffix)) {
      const std::string stdlibAlias =
          stdlibSurfaceCanonicalHelperPath(StdlibSurfaceId::CollectionsManifestSurface0, suffix);
      if (defMap.count(stdlibAlias) > 0) {
        return stdlibAlias;
      }
    }
  }
  return preferred;
}

std::string inferStructReturnPathFromExprInternal(
    const Expr &expr,
    const std::unordered_map<std::string, LayoutFieldBinding> &knownFields,
    const std::unordered_set<std::string> &structNames,
    const ResolveStructTypePathFn &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    std::unordered_set<std::string> &visitedDefs);

std::string inferStructReturnPathFromDefinitionInternal(
    const std::string &defPath,
    const std::unordered_set<std::string> &structNames,
    const ResolveStructTypePathFn &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    std::unordered_set<std::string> &visitedDefs) {
  if (defPath.empty()) {
    return "";
  }
  if (!visitedDefs.insert(defPath).second) {
    return "";
  }
  struct VisitedDefScope {
    std::unordered_set<std::string> &visited;
    std::string path;
    ~VisitedDefScope() {
      visited.erase(path);
    }
  } visitedScope{visitedDefs, defPath};
  auto defIt = defMap.find(defPath);
  if (defIt == defMap.end() || defIt->second == nullptr) {
    return "";
  }

  const Definition &def = *defIt->second;
  for (const auto &transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string &returnTypeName = transform.templateArgs.front();
    const std::string specializedVectorResolved =
        resolveSpecializedExperimentalVectorReturnPath(returnTypeName);
    if (structNames.count(specializedVectorResolved) > 0) {
      return specializedVectorResolved;
    }
    const std::string specializedSoaResolved =
        resolveSpecializedExperimentalSoaVectorReturnPath(returnTypeName);
    if (structNames.count(specializedSoaResolved) > 0) {
      return specializedSoaResolved;
    }
    std::string resolved = resolveStructTypePath(returnTypeName, def.namespacePrefix);
    if (structNames.count(resolved) == 0 && !returnTypeName.empty() && returnTypeName[0] != '/') {
      const std::string rootResolved = resolveStructTypePath(returnTypeName, "");
      if (structNames.count(rootResolved) > 0) {
        resolved = rootResolved;
      } else if (!def.namespacePrefix.empty()) {
        const std::size_t slash = def.namespacePrefix.find_last_of('/');
        if (slash != std::string::npos && slash > 0) {
          const std::string parentNamespace = def.namespacePrefix.substr(0, slash);
          const std::string parentResolved = resolveStructTypePath(returnTypeName, parentNamespace);
          if (structNames.count(parentResolved) > 0) {
            resolved = parentResolved;
          }
        }
      }
      if (structNames.count(resolved) == 0) {
        const std::string uniqueResolved = resolveUniqueStructByLeafName(returnTypeName, structNames);
        if (!uniqueResolved.empty()) {
          resolved = uniqueResolved;
        }
      }
    }
    if (structNames.count(resolved) > 0) {
      return resolved;
    }
    break;
  }

  auto inferFromReturnValue = [&](const Expr &valueExpr,
                                  const std::unordered_map<std::string, LayoutFieldBinding> &knownFields) {
    return inferStructReturnPathFromExprInternal(
        valueExpr, knownFields, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
  };

  if (def.returnExpr.has_value()) {
    const std::unordered_map<std::string, LayoutFieldBinding> noFields;
    const std::string inferred = inferFromReturnValue(*def.returnExpr, noFields);
    if (!inferred.empty()) {
      return inferred;
    }
  }

  std::string inferred;
  std::unordered_map<std::string, LayoutFieldBinding> knownLocalBindings;
  const Expr *lastValueStmt = nullptr;
  for (const auto &stmt : def.statements) {
    if (stmt.isBinding) {
      LayoutFieldBinding bindingInfo;
      std::string bindingError;
      if (resolveLayoutFieldBinding(def,
                                    stmt,
                                    knownLocalBindings,
                                    structNames,
                                    resolveStructTypePath,
                                    resolveStructLayoutExprPath,
                                    defMap,
                                    bindingInfo,
                                    bindingError)) {
        knownLocalBindings[stmt.name()] = std::move(bindingInfo);
      }
      continue;
    }
    lastValueStmt = &stmt;
    if (!isReturnCall(stmt) || stmt.args().size() != 1) {
      continue;
    }
    const std::string candidate = inferFromReturnValue(stmt.args().front(), knownLocalBindings);
    if (candidate.empty()) {
      continue;
    }
    if (inferred.empty()) {
      inferred = candidate;
      continue;
    }
    if (candidate != inferred) {
      return "";
    }
  }

  if (inferred.empty() && lastValueStmt != nullptr) {
    return inferFromReturnValue(*lastValueStmt, knownLocalBindings);
  }

  return inferred;
}

std::string inferStructReturnPathFromExprInternal(
    const Expr &expr,
    const std::unordered_map<std::string, LayoutFieldBinding> &knownFields,
    const std::unordered_set<std::string> &structNames,
    const ResolveStructTypePathFn &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, const Definition *> &defMap,
    std::unordered_set<std::string> &visitedDefs) {
  if (expr.kind() == Expr::Kind::Name) {
    auto fieldIt = knownFields.find(expr.name());
    if (fieldIt == knownFields.end()) {
      return "";
    }
    std::string fieldType = fieldIt->second.typeName;
    if ((fieldType == "Reference" || fieldType == "Pointer") && !fieldIt->second.typeTemplateArg.empty()) {
      fieldType = fieldIt->second.typeTemplateArg;
    }
    const std::string resolved = resolveStructTypePath(fieldType, expr.namespacePrefix());
    return structNames.count(resolved) > 0 ? resolved : "";
  }
  if (expr.kind() != Expr::Kind::Call) {
    return "";
  }
  if (isMatchCall(expr)) {
    Expr lowered;
    std::string loweredError;
    if (!lowerMatchToIf(expr, lowered, loweredError)) {
      return "";
    }
    return inferStructReturnPathFromExprInternal(
        lowered, knownFields, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
  }
  if (isIfCall(expr) && expr.args().size() == 3) {
    const Expr *thenValue = getEnvelopeValueExpr(expr.args()[1], true);
    const Expr *elseValue = getEnvelopeValueExpr(expr.args()[2], true);
    const Expr &thenExpr = thenValue ? *thenValue : expr.args()[1];
    const Expr &elseExpr = elseValue ? *elseValue : expr.args()[2];
    const std::string thenPath = inferStructReturnPathFromExprInternal(
        thenExpr, knownFields, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
    if (thenPath.empty()) {
      return "";
    }
    const std::string elsePath = inferStructReturnPathFromExprInternal(
        elseExpr, knownFields, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
    return thenPath == elsePath ? thenPath : "";
  }
  if (const Expr *valueExpr = getEnvelopeValueExpr(expr, false)) {
    if (isReturnCall(*valueExpr) && !valueExpr->args().empty()) {
      return inferStructReturnPathFromExprInternal(valueExpr->args().front(),
                                                   knownFields,
                                                   structNames,
                                                   resolveStructTypePath,
                                                   resolveStructLayoutExprPath,
                                                   defMap,
                                                   visitedDefs);
    }
    return inferStructReturnPathFromExprInternal(
        *valueExpr, knownFields, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
  }
  if (expr.isMethodCall) {
    if (expr.args().empty()) {
      return "";
    }
    std::string receiverStruct =
        inferBuiltinCollectionReceiverPath(expr.args().front(), knownFields);
    if (receiverStruct.empty()) {
      receiverStruct = inferStructReturnPathFromExprInternal(expr.args().front(),
                                                             knownFields,
                                                             structNames,
                                                             resolveStructTypePath,
                                                             resolveStructLayoutExprPath,
                                                             defMap,
                                                             visitedDefs);
    }
    if (receiverStruct.empty()) {
      return "";
    }
    std::string rawMethodName = expr.name();
    if (!rawMethodName.empty() && rawMethodName.front() == '/') {
      rawMethodName.erase(rawMethodName.begin());
    }
    const std::string methodName = normalizeCollectionMethodName(expr.name());
    std::vector<std::string> candidates = collectionMethodPathCandidates(receiverStruct, methodName, rawMethodName);
    if ((collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Vector) || collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Array) || collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::String)) &&
        (methodName == "at" || methodName == "at_unsafe")) {
      const std::string canonicalCandidate =
          stdlibSurfaceCanonicalHelperPath(StdlibSurfaceId::CollectionsManifestSurface0, methodName);
      for (auto it = candidates.begin(); it != candidates.end();) {
        if (*it == canonicalCandidate) {
          it = candidates.erase(it);
        } else {
          ++it;
        }
      }
    }
    for (const auto &candidate : candidates) {
      if (const std::string inferred = inferStructReturnPathFromDefinitionInternal(
              candidate, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
          !inferred.empty()) {
        return inferred;
      }
    }
    return "";
  }

  const std::string resolvedExprPath = resolveStructLayoutExprPath(expr);
  if (isCollectionVectorConstructorPath(resolvedExprPath) && expr.templateArgs().size() == 1) {
    const std::string specializedVector = resolveSpecializedExperimentalVectorReturnPath(
        std::string("Vector") + "<" + trimTemplateTypeText(expr.templateArgs().front()) + ">");
    if (structNames.count(specializedVector) > 0) {
      return specializedVector;
    }
  }

  auto resolvedCandidates = collectionHelperPathCandidates(resolveStructLayoutExprPath(expr));
  if (!expr.isMethodCall && !expr.args().empty()) {
    std::string normalizedPath = resolveStructLayoutExprPath(expr);
    if (!normalizedPath.empty() && normalizedPath.front() != '/') {
      if (normalizedPath.rfind(vectorBuiltinStructNormalizedPath().substr(1) + "/", 0) == 0 ||
          normalizedPath.rfind(collectionMemberRoot("vector", false), 0) == 0) {
        normalizedPath.insert(normalizedPath.begin(), '/');
      }
    }
    if (normalizedPath.rfind(collectionMemberRoot("vector"), 0) == 0) {
      const std::string suffix = normalizedPath.substr(collectionMemberRoot("vector").size());
      if (suffix == "at" || suffix == "at_unsafe") {
        size_t receiverIndex = 0;
        if (hasNamedArguments(expr.argNames())) {
          bool foundValues = false;
          for (size_t i = 0; i < expr.args().size(); ++i) {
            if (i < expr.argNames().size() && expr.argNames()[i].has_value() &&
                *expr.argNames()[i] == "values") {
              receiverIndex = i;
              foundValues = true;
              break;
            }
          }
          if (!foundValues) {
            receiverIndex = 0;
          }
        }
        if (receiverIndex < expr.args().size()) {
          std::string receiverStruct =
              inferBuiltinCollectionReceiverPath(expr.args()[receiverIndex], knownFields);
          if (receiverStruct.empty()) {
            receiverStruct = inferStructReturnPathFromExprInternal(expr.args()[receiverIndex],
                                                                   knownFields,
                                                                   structNames,
                                                                   resolveStructTypePath,
                                                                   resolveStructLayoutExprPath,
                                                                   defMap,
                                                                   visitedDefs);
          }
          if (collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Vector) || collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::Array) || collection_helpers::isCollectionFamilyRoot(receiverStruct, collection_helpers::CollectionFamily::String)) {
            const std::string canonicalCandidate =
                stdlibSurfaceCanonicalHelperPath(StdlibSurfaceId::CollectionsManifestSurface0, suffix);
            for (auto it = resolvedCandidates.begin(); it != resolvedCandidates.end();) {
              if (*it == canonicalCandidate) {
                it = resolvedCandidates.erase(it);
              } else {
                ++it;
              }
            }
            if (resolvedCandidates.empty()) {
              return "";
            }
          }
        }
      }
    }
  }
  for (const auto &candidate : resolvedCandidates) {
    if (structNames.count(candidate) > 0) {
      return candidate;
    }
  }
  for (const auto &candidate : resolvedCandidates) {
    if (const std::string inferred = inferStructReturnPathFromDefinitionInternal(
            candidate, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
        !inferred.empty()) {
      return inferred;
    }
  }
  if (resolvedCandidates.empty()) {
    std::string resolved = resolveStructLayoutExprPath(expr);
    if (structNames.count(resolved) > 0) {
      return resolved;
    }
    resolved = preferCollectionHelperPath(resolved, defMap);
    return inferStructReturnPathFromDefinitionInternal(
        resolved, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
  }
  return "";
}

} // namespace

std::string inferStructReturnPathFromDefinition(
    const std::string &defPath,
    const std::unordered_set<std::string> &structNames,
    const ResolveStructTypePathFn &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, const Definition *> &defMap) {
  std::unordered_set<std::string> visitedDefs;
  return inferStructReturnPathFromDefinitionInternal(
      defPath, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
}

std::string inferStructReturnPathFromExpr(
    const Expr &expr,
    const std::unordered_map<std::string, LayoutFieldBinding> &knownFields,
    const std::unordered_set<std::string> &structNames,
    const ResolveStructTypePathFn &resolveStructTypePath,
    const ExprStringFn &resolveStructLayoutExprPath,
    const std::unordered_map<std::string, const Definition *> &defMap) {
  std::unordered_set<std::string> visitedDefs;
  return inferStructReturnPathFromExprInternal(
      expr, knownFields, structNames, resolveStructTypePath, resolveStructLayoutExprPath, defMap, visitedDefs);
}

namespace {

// The type text of the `return<T>` transform of `def`, trimmed, or empty.
std::string declaredReturnTypeText(const Definition &def) {
  for (const Transform &transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      return trimTemplateTypeText(transform.templateArgs.front());
    }
  }
  return {};
}

} // namespace

std::string declaredReturnTypeBase(const Definition &def) {
  std::string base;
  std::string arg;
  if (!splitTemplateTypeName(declaredReturnTypeText(def), base, arg)) {
    return {};
  }
  return normalizeDeclaredCollectionTypeBase(base);
}

std::string declaredReturnStructPath(
    const Definition &def,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName) {
  const std::string typeName = declaredReturnTypeText(def);
  if (typeName.empty()) {
    return {};
  }
  if (typeName.front() == '/') {
    return typeName;
  }
  std::string resolvedStructPath;
  return resolveStructTypeName(typeName, def.namespacePrefix, resolvedStructPath)
             ? resolvedStructPath
             : std::string{};
}

std::string
declaredReturnMapStoragePath(const Definition &def,
                             const std::unordered_map<std::string, const Definition *> &defMap) {
  std::string base;
  std::string argText;
  std::vector<std::string> args;
  if (!splitTemplateTypeName(declaredReturnTypeText(def), base, argText) ||
      trimTemplateTypeText(base) != "map" || !splitTemplateArgs(argText, args)) {
    return {};
  }
  return builtinMapStoragePath(args, defMap);
}

} // namespace primec::ir_lowerer
