#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "calls/IrLowererCallHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <memory>
#include <optional>
#include <string_view>

#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/BuiltinGenericTypes.h"

namespace primec::ir_lowerer {

namespace {

std::string resolveCallPathWithoutSemanticFallbackProbes(const HirExprView &expr);

std::string experimentalCollectionMemberPath(std::string_view collectionName,
                                             std::string_view memberName) {
  return experimentalCollectionMemberRoot(collectionName) + std::string(memberName);
}

std::string experimentalCollectionSpecializedTypePrefix(std::string_view collectionName,
                                                        std::string_view typeName) {
  return stdCollectionsRoot() + "/" + collection_paths::typeIdentityFolder(collectionName) + "/" +
         std::string(typeName) + "__";
}

} // namespace

bool resolvesToPublishedDefinitionFamilyTarget(const std::string &resolvedPath) {
  if (!hasHirPublishedFacts() || resolvedPath.empty()) {
    return false;
  }
  const std::string templatedPrefix = resolvedPath + "<";
  const std::string specializedPrefix = resolvedPath + "__t";
  const std::string overloadPrefix = resolvedPath + "__ov";
  auto asStringView = [](const std::string &value) {
    return std::string_view(value.data(), value.size());
  };
  auto matchesResolvedFamily = [&](std::string_view publishedPath) {
    return publishedPath == asStringView(resolvedPath) ||
           publishedPath.starts_with(asStringView(templatedPrefix)) ||
           publishedPath.starts_with(asStringView(specializedPrefix)) ||
           publishedPath.starts_with(asStringView(overloadPrefix));
  };
  for (const auto &entry : hirDefinitions()) {
    if (matchesResolvedFamily(asStringView(entry.fullPath))) {
      return true;
    }
  }
  return false;
}

namespace {} // namespace

std::string resolveCallPathFromPublishedLookups(const HirExprView &expr) {
  if (!hasHirPublishedFacts()) {
    return resolveCallPathWithoutSemanticFallbackProbes(expr);
  }
  if (!expr.name().empty() && expr.name().front() == '/') {
    return expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    std::string scoped = expr.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    scoped += "/" + expr.name();
    if (findHirDefinition(scoped) != nullptr) {
      return scoped;
    }
    if (const std::string importAliasTargetPath = findHirImportAliasTargetPath(expr.name());
        !importAliasTargetPath.empty()) {
      return normalizeMapImportAliasPath(importAliasTargetPath);
    }
    const std::string root = "/" + expr.name();
    if (findHirDefinition(root) != nullptr) {
      return root;
    }
    return scoped;
  }
  if (const std::string importAliasTargetPath = findHirImportAliasTargetPath(expr.name());
      !importAliasTargetPath.empty()) {
    return normalizeMapImportAliasPath(importAliasTargetPath);
  }
  return "/" + expr.name();
}

namespace {

bool isResidualSoaBridgeHelperName(std::string_view helperName) {
  const std::string toAosHelper = collection_helpers::kToAos;
  return helperName == "count" || helperName == "get" || helperName == "ref" ||
         helperName == toAosHelper || helperName == "push" || helperName == "reserve";
}

} // namespace

bool isPublishedCollectionBridgeStdlibSurfaceId(std::optional<StdlibSurfaceId> surfaceId) {
  if (!surfaceId.has_value()) {
    return false;
  }
  const auto *vectorMetadata = vectorHelperSurfaceMetadata();
  const auto *mapMetadata = keyValueHelperSurfaceMetadata();
  return (vectorMetadata != nullptr && *surfaceId == vectorMetadata->id) ||
         (mapMetadata != nullptr && *surfaceId == mapMetadata->id) ||
         *surfaceId == StdlibSurfaceId::CollectionsColumnarHelpers;
}

namespace {

bool isPublishedCollectionBridgeCall(const HirExprView &expr) {
  return isPublishedCollectionBridgeStdlibSurfaceId(findHirDirectCallStdlibSurfaceId(expr)) ||
         isPublishedCollectionBridgeStdlibSurfaceId(findHirBridgePathChoiceStdlibSurfaceId(expr));
}

std::optional<std::string> residualBridgeChoiceFromResolvedPath(const std::string &resolvedPath) {
  auto parsePrefixedHelper = [&](std::string_view prefix) -> std::optional<std::string> {
    if (resolvedPath.rfind(prefix, 0) != 0) {
      return std::nullopt;
    }
    std::string helperName = resolvedPath.substr(prefix.size());
    const size_t specializationSuffix = helperName.find("__t");
    if (specializationSuffix != std::string::npos) {
      helperName.erase(specializationSuffix);
    }
    if (!isResidualSoaBridgeHelperName(helperName)) {
      return std::nullopt;
    }
    return helperName;
  };

  const std::string residualSoaPrefix =
      soa_paths::collectionPath(soa_paths::legacySoaFolder()) + "/";
  if (auto parsed = parsePrefixedHelper(residualSoaPrefix)) {
    return parsed;
  }
  return std::nullopt;
}

} // namespace

bool isResidualBridgeHelperPath(const std::string &resolvedPath) {
  return residualBridgeChoiceFromResolvedPath(resolvedPath).has_value();
}

namespace {} // namespace

bool isBridgeHelperCall(const HirExprView &expr, const std::string &resolvedPath) {
  return isPublishedCollectionBridgeCall(expr) || isResidualBridgeHelperPath(resolvedPath);
}

namespace {

HirDefinitionPtr preferExplicitExperimentalVectorHelperDefinition(
    const HirExprView &expr,
    const std::string &resolvedPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall ||
      resolvedPath.rfind(experimentalCollectionSpecializedTypePrefix("vector", "Vector"), 0) != 0) {
    return nullptr;
  }
  const std::string rawPath = resolveCallPathWithoutSemanticFallbackProbes(expr);
  if (rawPath != experimentalCollectionMemberPath("vector", "vector")) {
    return nullptr;
  }
  if (HirDefinitionPtr rawDef = resolveDefinitionByPath(defMap, rawPath); rawDef != nullptr) {
    return rawDef;
  }
  const std::string specializedPrefix = rawPath + "__t";
  const std::string overloadPrefix = rawPath + "__ov";
  for (const auto &[path, def] : defMap) {
    if (def == nullptr) {
      continue;
    }
    if (path.rfind(specializedPrefix, 0) == 0 || path.rfind(overloadPrefix, 0) == 0) {
      return def;
    }
  }
  return nullptr;
}

std::string resolveCallPathWithoutSemanticFallbackProbes(const HirExprView &expr) {
  if (!expr.name().empty() && expr.name()[0] == '/') {
    return expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    std::string scoped = expr.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    return scoped + "/" + expr.name();
  }
  return "/" + expr.name();
}

} // namespace

HirDefinitionPtr
resolveDefinitionCall(const HirExprView &callExpr,
                      const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                      const ExprStringFn &resolveExprPath) {
  if (callExpr.kind() != HirExprKind::Call || callExpr.isBinding || callExpr.isMethodCall ||
      !resolveExprPath) {
    return nullptr;
  }
  const std::string resolved = resolveExprPath(callExpr);
  const std::string rawPath = resolveCallPathWithoutSemanticFallbackProbes(callExpr);
  if (HirDefinitionPtr explicitExperimentalVectorHelperDef =
          preferExplicitExperimentalVectorHelperDefinition(callExpr, resolved, defMap);
      explicitExperimentalVectorHelperDef != nullptr) {
    return explicitExperimentalVectorHelperDef;
  }
  if (HirDefinitionPtr resolvedDef = resolveDefinitionByPath(defMap, resolved);
      resolvedDef != nullptr) {
    if (isStructDefinition(*resolvedDef) &&
        (!isStructConstructorCallShape(callExpr) ||
         isBuiltinFileHandleCall(callExpr.templateArgs().size(), resolved))) {
      return nullptr;
    }
    return resolvedDef;
  }
  const bool hasSemanticRootedRewrite = callExpr.semanticNodeId != 0 && !rawPath.empty() &&
                                        !resolved.empty() && rawPath.front() == '/' &&
                                        resolved.front() == '/' && rawPath != resolved;
  const size_t rawLeafStart = rawPath.find_last_of('/');
  const bool hasGeneratedRootedRawPath =
      !rawPath.empty() && rawPath.front() == '/' &&
      (rawPath.find("__t", rawLeafStart == std::string::npos ? 0 : rawLeafStart + 1) !=
           std::string::npos ||
       rawPath.find("__ov", rawLeafStart == std::string::npos ? 0 : rawLeafStart + 1) !=
           std::string::npos);
  if (rawPath != resolved && (!hasSemanticRootedRewrite || hasGeneratedRootedRawPath)) {
    if (HirDefinitionPtr rawDef = resolveDefinitionByPath(defMap, rawPath); rawDef != nullptr) {
      if (isStructDefinition(*rawDef) &&
          (!isStructConstructorCallShape(callExpr) ||
           isBuiltinFileHandleCall(callExpr.templateArgs().size(), rawPath))) {
        return nullptr;
      }
      return rawDef;
    }
  }
  return nullptr;
}

ResolveDefinitionCallFn
makeResolveDefinitionCall(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                          const ExprStringFn &resolveExprPath) {
  return [defMap, resolveExprPath](const HirExprView &expr) {
    return resolveDefinitionCall(expr, defMap, resolveExprPath);
  };
}

CallResolutionAdapters
makeCallResolutionAdapters(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                           const std::unordered_map<std::string, std::string> &importAliases) {
  CallResolutionAdapters adapters;
  adapters.resolveExprPath = makeResolveCallPathFromScope(defMap, importAliases);
  adapters.isTailCallCandidate = makeIsTailCallCandidate(defMap, adapters.resolveExprPath);
  adapters.definitionExists = makeDefinitionExistsByPath(defMap);
  return adapters;
}

EntryCallResolutionSetup
buildEntryCallResolutionSetup(const HirDefinitionView &entryDef,
                              bool definitionReturnsVoid,
                              const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                              const std::unordered_map<std::string, std::string> &importAliases) {
  EntryCallResolutionSetup setup{};
  setup.adapters = makeCallResolutionAdapters(defMap, importAliases);
  setup.hasTailExecution = hasTailExecutionCandidate(
      entryDef.statements, definitionReturnsVoid, setup.adapters.isTailCallCandidate);
  return setup;
}

ExprStringFn
makeResolveCallPathFromScope(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                             const std::unordered_map<std::string, std::string> &importAliases) {
  return [defMap, importAliases](const HirExprView &expr) {
    if (!expr.isMethodCall) {
      HirCallTarget bridgeTarget;
      if (lookupHirCallTarget(expr, HirCallTargetKind::BridgePathChoice, bridgeTarget)) {
        return bridgeTarget.resolvedPath;
      }
    }
    if (hasHirPublishedFacts() && expr.kind() == HirExprKind::Call) {
      if (expr.isMethodCall) {
        HirCallTarget methodTarget;
        if (lookupHirCallTarget(expr, HirCallTargetKind::MethodCall, methodTarget)) {
          return methodTarget.resolvedPath;
        }
        return resolveCallPathWithoutSemanticFallbackProbes(expr);
      }
      HirCallTarget directTarget;
      if (lookupHirCallTarget(expr, HirCallTargetKind::DirectCall, directTarget) &&
          !isPublishedCollectionBridgeStdlibSurfaceId(directTarget.stdlibSurfaceId) &&
          !isResidualBridgeHelperPath(directTarget.resolvedPath)) {
        return directTarget.resolvedPath;
      }
      return resolveCallPathWithoutSemanticFallbackProbes(expr);
    }
    HirCallTarget directTarget;
    if (lookupHirCallTarget(expr, HirCallTargetKind::DirectCall, directTarget)) {
      return directTarget.resolvedPath;
    }
    if (hasHirPublishedFacts()) {
      return resolveCallPathWithoutSemanticFallbackProbes(expr);
    }
    return resolveCallPathFromScope(expr, defMap, importAliases);
  };
}

ExprPredicateFn
makeIsTailCallCandidate(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                        const ExprStringFn &resolveExprPath) {
  return [defMap, resolveExprPath](const HirExprView &expr) {
    return isTailCallCandidate(expr, defMap, resolveExprPath);
  };
}

DefinitionExistsFn
makeDefinitionExistsByPath(const std::unordered_map<std::string, HirDefinitionPtr> &defMap) {
  return [defMap](const std::string &path) {
    return resolveDefinitionByPath(defMap, path) != nullptr;
  };
}

std::string
resolveCallPathFromScope(const HirExprView &expr,
                         const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                         const std::unordered_map<std::string, std::string> &importAliases) {
  if (!expr.name().empty() && expr.name()[0] == '/') {
    return expr.name();
  }
  if (!expr.namespacePrefix().empty()) {
    std::string scoped = expr.namespacePrefix();
    if (!scoped.empty() && scoped.front() != '/') {
      scoped.insert(scoped.begin(), '/');
    }
    scoped += "/" + expr.name();
    if (defMap.count(scoped) > 0) {
      return scoped;
    }
    auto importIt = importAliases.find(expr.name());
    if (importIt != importAliases.end()) {
      return normalizeMapImportAliasPath(importIt->second);
    }
    const std::string root = "/" + expr.name();
    if (defMap.count(root) > 0) {
      return root;
    }
    return scoped;
  }
  auto importIt = importAliases.find(expr.name());
  if (importIt != importAliases.end()) {
    return normalizeMapImportAliasPath(importIt->second);
  }
  return "/" + expr.name();
}

bool isTailCallCandidate(const HirExprView &expr,
                         const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                         const ExprStringFn &resolveExprPath) {
  if (expr.kind() != HirExprKind::Call || expr.isMethodCall || !resolveExprPath) {
    return false;
  }
  const std::string targetPath = resolveExprPath(expr);
  return resolveDefinitionByPath(defMap, targetPath) != nullptr;
}

bool hasTailExecutionCandidate(const HirExprViewRange &statements,
                               bool definitionReturnsVoid,
                               const ExprPredicateFn &isTailCallCandidateFn) {
  if (statements.empty() || !isTailCallCandidateFn) {
    return false;
  }
  const HirExprView lastStmt = statements.back();
  if (isReturnCall(lastStmt) && lastStmt.args().size() == 1) {
    return isTailCallCandidateFn(lastStmt.args().front());
  }
  return definitionReturnsVoid && isTailCallCandidateFn(lastStmt);
}

} // namespace primec::ir_lowerer
