#include "typecheck/NameResolver.h"
#include "primec/support/Hash.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string_view>

namespace primec::semantics {

std::string NameResolver::resolveExprConcreteCallPath(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &expr,
    const std::string &candidatePath) const {
  const Definition *activeDefinition = diagnostics_.currentDefinition();
  const Execution *activeExecution = diagnostics_.currentExecution();
  const bool hasScopedOwner = activeDefinition != nullptr || activeExecution != nullptr;
  if (hasScopedOwner && (callTargetResolutionScratch_.definitionOwner != activeDefinition ||
                         callTargetResolutionScratch_.executionOwner != activeExecution)) {
    callTargetResolutionScratch_.resetArena();
    callTargetResolutionScratch_.definitionOwner = activeDefinition;
    callTargetResolutionScratch_.executionOwner = activeExecution;
  } else if (!hasScopedOwner &&
             (!callTargetResolutionScratch_.definitionFamilyPathCache.empty() ||
              !callTargetResolutionScratch_.overloadFamilyPathCache.empty() ||
              !callTargetResolutionScratch_.overloadFamilyPrefixCache.empty() ||
              !callTargetResolutionScratch_.specializationPrefixCache.empty() ||
              !callTargetResolutionScratch_.overloadCandidatePathCache.empty() ||
              !callTargetResolutionScratch_.normalizedMethodNameCache.empty() ||
              !callTargetResolutionScratch_.explicitRemovedMethodPathCache.empty() ||
              !callTargetResolutionScratch_.concreteCallBaseCandidates.empty() ||
              callTargetResolutionScratch_.definitionOwner != nullptr ||
              callTargetResolutionScratch_.executionOwner != nullptr)) {
    callTargetResolutionScratch_.resetArena();
  }

  auto pathExists = [&](const std::string &path) {
    return state_.defMap.count(path) > 0 || state_.paramsByDef.count(path) > 0;
  };
  auto hasDefinitionFamilyPath = [&](std::string_view path) {
    const std::string pathText(path);
    if (pathExists(pathText)) {
      return true;
    }
    return anyDefinitionFamilyPathStartsWith(pathText + "<") ||
           anyDefinitionFamilyPathStartsWith(pathText + "__t");
  };
  // `==`/`!=` on a struct with a generated `Equal`/`NotEqual` call it. Inside a struct method (and so in a lambda body,
  // the `call` method of its closure struct) the builtin resolves to the scoped `/Owner/equal`, which names no
  // definition: it is still the builtin comparison.
  std::string comparisonName;
  const bool isBuiltinComparisonCall =
      !expr.isMethodCall && getBuiltinComparisonName(expr, comparisonName) &&
      (comparisonName == "equal" || comparisonName == "not_equal") && !pathExists(candidatePath);
  const bool isEqualCandidate = candidatePath == "/equal" || candidatePath == "equal" ||
                                (isBuiltinComparisonCall && comparisonName == "equal");
  if (isEqualCandidate || candidatePath == "/not_equal" || candidatePath == "not_equal" ||
      isBuiltinComparisonCall) {
    std::string reflectedStructEqualityHelperPath;
    if (host_.resolveReflectedStructEqualityHelperPath(params,
                                                       locals,
                                                       expr,
                                                       isEqualCandidate ? "equal" : "not_equal",
                                                       reflectedStructEqualityHelperPath) &&
        pathExists(reflectedStructEqualityHelperPath)) {
      return reflectedStructEqualityHelperPath;
    }
  }
  auto overloadFamilyPrefix = [&](const std::string &path) {
    if (!hasScopedOwner) {
      return path + "__ov";
    }
    const SymbolId pathKey = callTargetResolutionScratch_.keyInterner.intern(path);
    if (pathKey == InvalidSymbolId) {
      return path + "__ov";
    }
    if (const auto cacheIt = callTargetResolutionScratch_.overloadFamilyPrefixCache.find(pathKey);
        cacheIt != callTargetResolutionScratch_.overloadFamilyPrefixCache.end()) {
      return cacheIt->second;
    }
    auto [insertIt, inserted] =
        callTargetResolutionScratch_.overloadFamilyPrefixCache.emplace(pathKey, path + "__ov");
    (void)inserted;
    return insertIt->second;
  };
  auto specializationPrefix = [&](const std::string &basePath) {
    if (!hasScopedOwner) {
      return basePath + "__t";
    }
    const SymbolId basePathKey = callTargetResolutionScratch_.keyInterner.intern(basePath);
    if (basePathKey == InvalidSymbolId) {
      return basePath + "__t";
    }
    if (const auto cacheIt =
            callTargetResolutionScratch_.specializationPrefixCache.find(basePathKey);
        cacheIt != callTargetResolutionScratch_.specializationPrefixCache.end()) {
      return cacheIt->second;
    }
    auto [insertIt, inserted] = callTargetResolutionScratch_.specializationPrefixCache.emplace(
        basePathKey, basePath + "__t");
    (void)inserted;
    return insertIt->second;
  };
  auto overloadCandidatePath = [&](const std::string &path, size_t parameterCount) {
    if (!hasScopedOwner ||
        parameterCount > static_cast<size_t>(std::numeric_limits<uint32_t>::max())) {
      return overloadFamilyPrefix(path) + std::to_string(parameterCount);
    }
    const SymbolId pathKey = callTargetResolutionScratch_.keyInterner.intern(path);
    if (pathKey == InvalidSymbolId) {
      return overloadFamilyPrefix(path) + std::to_string(parameterCount);
    }
    const CallTargetResolutionScratch::SymbolIndexKey key{pathKey,
                                                          static_cast<uint32_t>(parameterCount)};
    if (const auto cacheIt = callTargetResolutionScratch_.overloadCandidatePathCache.find(key);
        cacheIt != callTargetResolutionScratch_.overloadCandidatePathCache.end()) {
      return cacheIt->second;
    }
    const std::string cachedPath = overloadFamilyPrefix(path) + std::to_string(parameterCount);
    auto [insertIt, inserted] =
        callTargetResolutionScratch_.overloadCandidatePathCache.emplace(key, cachedPath);
    (void)inserted;
    return insertIt->second;
  };
  auto computeHasOverloadFamily = [&](const std::string &path) {
    return overloadFamilyBasePaths_.count(path) > 0;
  };
  auto hasOverloadFamily = [&](const std::string &path) {
    if (!hasScopedOwner) {
      return computeHasOverloadFamily(path);
    }
    const SymbolId pathKey = callTargetResolutionScratch_.keyInterner.intern(path);
    if (pathKey != InvalidSymbolId) {
      if (const auto cacheIt = callTargetResolutionScratch_.overloadFamilyPathCache.find(pathKey);
          cacheIt != callTargetResolutionScratch_.overloadFamilyPathCache.end()) {
        return cacheIt->second;
      }
    }
    const bool hasOverloads = computeHasOverloadFamily(path);
    if (pathKey != InvalidSymbolId) {
      callTargetResolutionScratch_.overloadFamilyPathCache.emplace(pathKey, hasOverloads);
    }
    return hasOverloads;
  };
  auto appendIfMissing = [](auto &paths, const std::string &path) {
    if (path.empty()) {
      return;
    }
    if (std::find(paths.begin(), paths.end(), path) == paths.end()) {
      paths.push_back(path);
    }
  };
  auto isKeyValueEntryConstructorPath = [](const std::string &path) {
    const auto *metadata = keyValueHelperSurfaceMetadataLocal();
    if (metadata == nullptr) {
      return false;
    }
    return primec::resolveStdlibSurfaceMemberName(*metadata, path) == "entry";
  };
  auto explicitCallPath = [](const Expr &callExpr) -> std::string {
    if (callExpr.kind() != Expr::Kind::Call || callExpr.isMethodCall || callExpr.name().empty()) {
      return {};
    }
    if (callExpr.name().front() == '/') {
      return callExpr.name();
    }
    std::string prefix = callExpr.namespacePrefix();
    if (!prefix.empty() && prefix.front() != '/') {
      prefix.insert(prefix.begin(), '/');
    }
    if (prefix.empty()) {
      return "/" + callExpr.name();
    }
    return prefix + "/" + callExpr.name();
  };
  const std::string directExplicitCallPath = explicitCallPath(expr);
  auto isKeyValueEntryConstructorExpr = [&](const Expr &argExpr) {
    if (argExpr.kind() != Expr::Kind::Call || argExpr.isMethodCall) {
      return false;
    }
    const std::string resolvedArgPath = resolveCalleePath(argExpr);
    if (isKeyValueEntryConstructorPath(resolvedArgPath)) {
      return true;
    }
    return isKeyValueEntryConstructorPath(explicitCallPath(argExpr));
  };
  auto stripWhitespace = [](const std::string &text) {
    std::string out;
    out.reserve(text.size());
    for (char c : text) {
      if (!std::isspace(static_cast<unsigned char>(c))) {
        out.push_back(c);
      }
    }
    return out;
  };
  const std::string templateHashSuffix = [&]() {
    if (expr.templateArgs().empty()) {
      return std::string{};
    }
    auto isUnsignedIntegerArgText = [](std::string_view text) {
      if (text.empty()) {
        return false;
      }
      if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
        for (size_t i = 2; i < text.size(); ++i) {
          if (text[i] == '_') {
            continue;
          }
          if (!std::isxdigit(static_cast<unsigned char>(text[i]))) {
            return false;
          }
        }
        return true;
      }
      for (char c : text) {
        if (c == '_') {
          continue;
        }
        if (!std::isdigit(static_cast<unsigned char>(c))) {
          return false;
        }
      }
      return true;
    };
    auto isIntegerTemplateArg = [&](size_t index) {
      if (index < expr.templateArgDetails().size() &&
          expr.templateArgDetails()[index].text == expr.templateArgs()[index]) {
        return expr.templateArgDetails()[index].kind == TemplateArgumentKind::Integer;
      }
      return isUnsignedIntegerArgText(expr.templateArgs()[index]);
    };
    std::ostringstream canonical;
    for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
      if (i > 0) {
        canonical << ",";
      }
      canonical << (isIntegerTemplateArg(i) ? "int:" : "type:")
                << stripWhitespace(expr.templateArgs()[i]);
    }
    std::ostringstream out;
    out << std::hex << nameHash(canonical.str());
    return out.str();
  }();
  auto templateArgsMatchSpecialization = [&](const Definition &specDef) {
    if (specDef.instanceTemplateArgs.empty()) {
      return true;
    }
    if (specDef.instanceTemplateArgs.size() != expr.templateArgs().size()) {
      return false;
    }
    for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
      const std::string expectedArg =
          normalizeBindingTypeName(stripWhitespace(expr.templateArgs()[i]));
      const std::string actualArg =
          normalizeBindingTypeName(stripWhitespace(specDef.instanceTemplateArgs[i]));
      if (expectedArg == actualArg) {
        continue;
      }
      const std::string resolvedExpected = resolveTypePath(expectedArg, expr.namespacePrefix());
      const std::string resolvedActual = resolveTypePath(actualArg, specDef.namespacePrefix);
      if (resolvedExpected.empty() || resolvedExpected != resolvedActual) {
        return false;
      }
    }
    return true;
  };
  auto specializedPathForBase = [&](const std::string &basePath) {
    if (expr.templateArgs().empty()) {
      return std::string{};
    }
    const std::string specializationPrefixText = specializationPrefix(basePath);
    const std::string directCandidate = specializationPrefixText + templateHashSuffix;
    if (pathExists(directCandidate)) {
      return directCandidate;
    }
    if (ambiguousSpecializationBasePaths_.count(basePath) > 0) {
      return std::string{};
    }
    const auto specializationIt = uniqueSpecializationPathByBase_.find(basePath);
    if (specializationIt == uniqueSpecializationPathByBase_.end()) {
      return std::string{};
    }
    if (!pathExists(specializationIt->second)) {
      return std::string{};
    }
    if (const auto defIt = state_.defMap.find(specializationIt->second);
        defIt != state_.defMap.end() && defIt->second != nullptr &&
        !templateArgsMatchSpecialization(*defIt->second)) {
      return std::string{};
    }
    return specializationIt->second;
  };
  auto stripSamePathSoaSpecializationSuffix = [](std::string path) {
    const size_t lastSlash = path.find_last_of('/');
    const size_t specializationSuffix = path.find("__t");
    if (specializationSuffix != std::string::npos && lastSlash != std::string::npos &&
        specializationSuffix > lastSlash) {
      path.erase(specializationSuffix);
    }
    return path;
  };
  auto canonicalSamePathSoaHelperBase = [&](std::string_view path) -> std::string {
    const std::string strippedPath = stripSamePathSoaSpecializationSuffix(std::string(path));
    if (isExperimentalSoaVectorSpecializedTypePath(strippedPath)) {
      const size_t lastSlash = strippedPath.find_last_of('/');
      const std::string helperName =
          lastSlash == std::string::npos ? std::string{} : strippedPath.substr(lastSlash + 1);
      if (isSupportedCompatibilitySoaHelperName(helperName)) {
        return preferredSoaHelperTargetForCollectionType(helperName,
                                                         internalSoaCollectionTypePath(true));
      }
    }
    const std::string canonicalToAosPath = canonicalizeLegacySoaToAosHelperPath(strippedPath);
    if (isCanonicalStdlibSoaHelperPath(canonicalToAosPath, collection_helpers::kToAos) ||
        isCanonicalStdlibSoaHelperPath(canonicalToAosPath, collection_helpers::kToAosRef)) {
      return canonicalToAosPath;
    }
    const std::string canonicalGetPath = canonicalizeLegacySoaGetHelperPath(strippedPath);
    if (isCanonicalStdlibSoaHelperPath(canonicalGetPath, "count") ||
        isCanonicalStdlibSoaHelperPath(canonicalGetPath, collection_helpers::kCountRef) ||
        isCanonicalStdlibSoaHelperPath(canonicalGetPath, "get") ||
        isCanonicalStdlibSoaHelperPath(canonicalGetPath, collection_helpers::kGetRef)) {
      return canonicalGetPath;
    }
    const std::string canonicalRefPath = canonicalizeLegacySoaRefHelperPath(strippedPath);
    if (isCanonicalSoaRefLikeHelperPath(canonicalRefPath)) {
      return canonicalRefPath;
    }
    if (isLegacyOrCanonicalSoaHelperPath(strippedPath, "push") ||
        isLegacyOrCanonicalSoaHelperPath(strippedPath, "reserve")) {
      return strippedPath;
    }
    return {};
  };

  const bool hasTemplateOverloads = hasOverloadFamily(candidatePath);
  const bool isTypeNamespaceCall = isTypeNamespaceMethodCall(params, locals, expr, candidatePath);
  if (!expr.isMethodCall && expr.namespacePrefix().empty() &&
      expr.name().find('/') == std::string::npos && expr.args().size() == 1 &&
      !hasNamedArguments(expr.argNames()) && expr.templateArgs().empty() &&
      !expr.hasBodyArguments && expr.bodyArguments().empty()) {
    auto primitiveReceiverTypeName = [&](const Expr &receiver) -> std::string {
      if (receiver.kind() == Expr::Kind::Literal) {
        return "i32";
      }
      if (receiver.kind() == Expr::Kind::BoolLiteral) {
        return "bool";
      }
      if (receiver.kind() == Expr::Kind::FloatLiteral) {
        return "f64";
      }
      if (receiver.kind() != Expr::Kind::Name) {
        return {};
      }
      const BindingInfo *binding = findParamBinding(params, receiver.name());
      if (binding == nullptr) {
        const auto localIt = locals.find(receiver.name());
        if (localIt != locals.end()) {
          binding = &localIt->second;
        }
      }
      if (binding == nullptr || !binding->typeTemplateArg.empty()) {
        return {};
      }
      const std::string normalizedType = normalizeBindingTypeName(binding->typeName);
      if (normalizedType == "i32" || normalizedType == "i64" || normalizedType == "u64" ||
          normalizedType == "u8" || normalizedType == "bool" || normalizedType == "f32" ||
          normalizedType == "f64" || normalizedType == "integer" || normalizedType == "decimal" ||
          normalizedType == "complex") {
        return normalizedType;
      }
      return {};
    };
    const std::string receiverTypeName = primitiveReceiverTypeName(expr.args().front());
    if (!receiverTypeName.empty()) {
      const std::string methodStylePath = "/" + receiverTypeName + "/" + expr.name();
      if (hasDefinitionFamilyPath(methodStylePath)) {
        return methodStylePath;
      }
    }
    const BindingInfo *collectionBinding = nullptr;
    if (expr.args().front().kind() == Expr::Kind::Name) {
      collectionBinding = findParamBinding(params, expr.args().front().name());
      if (collectionBinding == nullptr) {
        const auto localIt = locals.find(expr.args().front().name());
        if (localIt != locals.end()) {
          collectionBinding = &localIt->second;
        }
      }
    }
    if (collectionBinding != nullptr) {
      std::string collectionTypeText = collectionBinding->typeName;
      if (!collectionBinding->typeTemplateArg.empty()) {
        collectionTypeText += "<" + collectionBinding->typeTemplateArg + ">";
      }
      const std::string collectionPath =
          inferMethodCollectionTypePathFromTypeText(collectionTypeText);
      if ((collection_helpers::isCollectionFamilyRoot(
               collectionPath, collection_helpers::CollectionFamily::Array) ||
           collection_helpers::isCollectionFamilyRoot(
               collectionPath, collection_helpers::CollectionFamily::String)) &&
          (expr.name() == "count" || expr.name() == "capacity" || expr.name() == "at" ||
           expr.name() == "at_unsafe")) {
        const std::string collectionHelperPath = collectionPath + "/" + expr.name();
        if (hasDefinitionFamilyPath(collectionHelperPath)) {
          return collectionHelperPath;
        }
      }
    }
  }
  const bool hasExplicitReceiverBinding =
      expr.isMethodCall && !expr.args().empty() && expr.args().front().kind() == Expr::Kind::Name &&
      (findParamBinding(params, expr.args().front().name()) != nullptr ||
       locals.count(expr.args().front().name()) > 0);
  const std::string keyValueConstructorBasePath = [&]() -> std::string {
    const auto *metadata = keyValueConstructorSurfaceMetadataLocal();
    if (metadata == nullptr) {
      return {};
    }
    const std::string canonicalPath(metadata->canonicalPath);
    if (candidatePath == canonicalPath || candidatePath.rfind(canonicalPath + "__ov", 0) == 0) {
      return canonicalPath;
    }
    for (std::string_view alias : metadata->importAliasSpellings) {
      if (alias.find('/') != std::string_view::npos) {
        continue;
      }
      const std::string rootedAlias = "/" + std::string(alias);
      if (candidatePath == rootedAlias || candidatePath.rfind(rootedAlias + "__ov", 0) == 0) {
        return canonicalPath;
      }
    }
    return {};
  }();
  const bool usesTemplatedKeyValueConstructor =
      !keyValueConstructorBasePath.empty() && !expr.templateArgs().empty();
  const bool usesFlatKeyValueConstructorArgs =
      usesTemplatedKeyValueConstructor && expr.args().size() % 2 == 0;
  const bool usesEntryKeyValueConstructorArgs =
      !expr.args().empty() &&
      std::all_of(expr.args().begin(), expr.args().end(), [&](const Expr &arg) {
        return isKeyValueEntryConstructorExpr(arg);
      });
  const bool hasVisibleKeyValueConstructorHelper =
      !keyValueConstructorBasePath.empty() &&
      (hasDeclaredDefinitionPath(keyValueConstructorBasePath) ||
       hasImportedDefinitionPath(keyValueConstructorBasePath));
  const bool preferDirectKeyValueConstructorCandidate =
      hasVisibleKeyValueConstructorHelper && !expr.isMethodCall &&
      (usesFlatKeyValueConstructorArgs || usesEntryKeyValueConstructorArgs);
  auto buildBaseCandidates = [&](auto &baseCandidates) {
    baseCandidates.clear();
    if (preferDirectKeyValueConstructorCandidate) {
      appendIfMissing(baseCandidates, overloadCandidatePath(keyValueConstructorBasePath, 1));
      appendIfMissing(baseCandidates, keyValueConstructorBasePath);
    }
    if (hasTemplateOverloads) {
      if (isTypeNamespaceCall && !expr.args().empty()) {
        appendIfMissing(baseCandidates,
                        overloadCandidatePath(candidatePath, expr.args().size() - 1));
      } else if (expr.isMethodCall) {
        const size_t parameterCount =
            hasExplicitReceiverBinding ? expr.args().size() : expr.args().size() + 1;
        appendIfMissing(baseCandidates, overloadCandidatePath(candidatePath, parameterCount));
      } else {
        appendIfMissing(baseCandidates, overloadCandidatePath(candidatePath, expr.args().size()));
      }
    }
    appendIfMissing(baseCandidates, candidatePath);
  };
  auto resolveFromBaseCandidates = [&](const auto &baseCandidates) {
    if (!expr.templateArgs().empty()) {
      if (const std::string preferredTemplateBearingSamePathCandidate =
              canonicalSamePathSoaHelperBase(candidatePath);
          !preferredTemplateBearingSamePathCandidate.empty() &&
          pathExists(preferredTemplateBearingSamePathCandidate)) {
        const size_t lastSlash = preferredTemplateBearingSamePathCandidate.rfind('/');
        if (lastSlash != std::string::npos) {
          const std::string helperName =
              preferredTemplateBearingSamePathCandidate.substr(lastSlash + 1);
          const std::string samePathOverridePath = samePathSoaHelperTargetPath(helperName);
          if (hasDefinitionFamilyPath(samePathOverridePath)) {
            return samePathOverridePath;
          }
        }
        return preferredTemplateBearingSamePathCandidate;
      }
    }
    const auto preferredMethodLikeSamePathSoaHelperCandidate = [&]() -> std::string {
      if (!expr.isMethodCall) {
        return {};
      }
      std::string canonicalCountPath(candidatePath);
      const size_t countTemplateSuffix = canonicalCountPath.find("__t");
      if (countTemplateSuffix != std::string::npos) {
        canonicalCountPath.erase(countTemplateSuffix);
      }
      if (canonicalCountPath == samePathSoaHelperTargetPath("count")) {
        canonicalCountPath = compatibilitySoaHelperTargetPath("count");
      } else if (canonicalCountPath == samePathSoaHelperTargetPath(collection_helpers::kCountRef)) {
        canonicalCountPath = compatibilitySoaHelperTargetPath(collection_helpers::kCountRef);
      }
      if (isCanonicalStdlibSoaHelperPath(canonicalCountPath, "count") &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath("count"))) {
        return samePathSoaHelperTargetPath("count");
      }
      if (isCanonicalStdlibSoaHelperPath(canonicalCountPath, collection_helpers::kCountRef) &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath(collection_helpers::kCountRef))) {
        return samePathSoaHelperTargetPath(collection_helpers::kCountRef);
      }
      const std::string canonicalGetPath = canonicalizeLegacySoaGetHelperPath(candidatePath);
      if (isCanonicalStdlibSoaHelperPath(canonicalGetPath, "get") &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath("get"))) {
        return samePathSoaHelperTargetPath("get");
      }
      if (isCanonicalStdlibSoaHelperPath(canonicalGetPath, collection_helpers::kGetRef) &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath(collection_helpers::kGetRef))) {
        return samePathSoaHelperTargetPath(collection_helpers::kGetRef);
      }
      const std::string canonicalRefPath = canonicalizeLegacySoaRefHelperPath(candidatePath);
      if (isCanonicalStdlibSoaHelperPath(canonicalRefPath, "ref") &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath("ref"))) {
        return samePathSoaHelperTargetPath("ref");
      }
      if (isCanonicalStdlibSoaHelperPath(canonicalRefPath, collection_helpers::kRefRef) &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath(collection_helpers::kRefRef))) {
        return samePathSoaHelperTargetPath(collection_helpers::kRefRef);
      }
      const std::string canonicalToAosPath = canonicalizeLegacySoaToAosHelperPath(candidatePath);
      if (isCanonicalStdlibSoaHelperPath(canonicalToAosPath, collection_helpers::kToAos) &&
          hasDefinitionFamilyPath(collection_helpers::kRootedToAos)) {
        return collection_helpers::kRootedToAos;
      }
      if (isCanonicalStdlibSoaHelperPath(canonicalToAosPath, collection_helpers::kToAosRef) &&
          hasDefinitionFamilyPath(collection_helpers::kRootedToAosRef)) {
        return collection_helpers::kRootedToAosRef;
      }
      if (isCanonicalStdlibSoaHelperPath(candidatePath, "push") &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath("push"))) {
        return samePathSoaHelperTargetPath("push");
      }
      if (isCanonicalStdlibSoaHelperPath(candidatePath, "reserve") &&
          hasDefinitionFamilyPath(samePathSoaHelperTargetPath("reserve"))) {
        return samePathSoaHelperTargetPath("reserve");
      }
      return {};
    }();
    if (!preferredMethodLikeSamePathSoaHelperCandidate.empty()) {
      return preferredMethodLikeSamePathSoaHelperCandidate;
    }
    const auto preferredDirectToAosSamePathHelperCandidate = [&]() -> std::string {
      if (expr.isMethodCall || !expr.templateArgs().empty()) {
        return {};
      }
      if ((candidatePath == collection_helpers::kRootedToAos ||
           candidatePath == collection_helpers::kRootedToAosRef) &&
          hasDefinitionFamilyPath(candidatePath)) {
        return candidatePath;
      }
      return {};
    }();
    if (!preferredDirectToAosSamePathHelperCandidate.empty()) {
      return preferredDirectToAosSamePathHelperCandidate;
    }
    const std::string samePathSoaCandidateBase = canonicalSamePathSoaHelperBase(candidatePath);
    // A call already named by its specialization (`get__t<hash>` of one soa element type) is that definition: the
    // shared base would answer for every element type.
    if (!samePathSoaCandidateBase.empty() && samePathSoaCandidateBase != candidatePath &&
        stripSamePathSoaSpecializationSuffix(candidatePath) != candidatePath &&
        pathExists(candidatePath)) {
      return candidatePath;
    }
    if (!samePathSoaCandidateBase.empty() && hasDefinitionFamilyPath(samePathSoaCandidateBase)) {
      if (!expr.isMethodCall) {
        const size_t lastSlash = samePathSoaCandidateBase.rfind('/');
        if (lastSlash != std::string::npos) {
          const std::string helperName = samePathSoaCandidateBase.substr(lastSlash + 1);
          const std::string userSamePathOverride = samePathSoaHelperTargetPath(helperName);
          if (!userSamePathOverride.empty() && userSamePathOverride != samePathSoaCandidateBase &&
              hasDefinitionFamilyPath(userSamePathOverride)) {
            return userSamePathOverride;
          }
        }
      }
      return samePathSoaCandidateBase;
    }
    for (const auto &basePath : baseCandidates) {
      const std::string samePathSoaHelperBase = canonicalSamePathSoaHelperBase(basePath);
      if (!samePathSoaHelperBase.empty() && hasDefinitionFamilyPath(samePathSoaHelperBase)) {
        return samePathSoaHelperBase;
      }
      if (const std::string specializedPath = specializedPathForBase(basePath);
          !specializedPath.empty()) {
        return specializedPath;
      }
      if (hasDefinitionFamilyPath(basePath)) {
        return basePath;
      }
    }
    if (!keyValueConstructorBasePath.empty() && !hasVisibleKeyValueConstructorHelper) {
      return std::string{};
    }
    return baseCandidates.empty() ? candidatePath : baseCandidates.front();
  };

  if (hasScopedOwner) {
    auto &baseCandidates = callTargetResolutionScratch_.concreteCallBaseCandidates;
    buildBaseCandidates(baseCandidates);
    return resolveFromBaseCandidates(baseCandidates);
  }
  std::vector<std::string> baseCandidates;
  buildBaseCandidates(baseCandidates);
  return resolveFromBaseCandidates(baseCandidates);
}

} // namespace primec::semantics
