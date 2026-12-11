#include "typecheck/NameResolver.h"
#include "primec/support/Hash.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "inference/method_targets/SemanticsValidatorMethodTargetResolutionDetail.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>

namespace primec::semantics {
using namespace method_target_detail;

namespace {

std::string stripTemplateHashWhitespace(const std::string &text) {
  std::string out;
  out.reserve(text.size());
  for (char c : text) {
    if (!std::isspace(static_cast<unsigned char>(c))) {
      out.push_back(c);
    }
  }
  return out;
}

std::string templateSpecializationSuffixForSum(const std::vector<std::string> &templateArgs) {
  std::ostringstream out;
  out << "__t" << std::hex << nameHash(stripTemplateHashWhitespace(joinTemplateArgs(templateArgs)));
  return out.str();
}

bool splitGenericSumInternalPath(const std::string &path,
                                 std::string &familyPathOut,
                                 size_t &arityOut,
                                 bool &hasSpecializationOut) {
  familyPathOut.clear();
  arityOut = 0;
  hasSpecializationOut = false;
  const size_t arityMarker = path.rfind("__arity");
  if (arityMarker == std::string::npos || arityMarker == 0) {
    return false;
  }
  size_t cursor = arityMarker + std::string("__arity").size();
  const size_t firstDigit = cursor;
  while (cursor < path.size() && std::isdigit(static_cast<unsigned char>(path[cursor]))) {
    arityOut = (arityOut * 10) + static_cast<size_t>(path[cursor] - '0');
    ++cursor;
  }
  if (cursor == firstDigit) {
    return false;
  }
  if (cursor == path.size()) {
    familyPathOut = path.substr(0, arityMarker);
    return true;
  }
  if (cursor + 3 >= path.size() || path.compare(cursor, 3, "__t") != 0) {
    return false;
  }
  cursor += 3;
  const size_t firstHexDigit = cursor;
  while (cursor < path.size() && std::isxdigit(static_cast<unsigned char>(path[cursor]))) {
    ++cursor;
  }
  if (cursor != path.size() || cursor == firstHexDigit) {
    return false;
  }
  familyPathOut = path.substr(0, arityMarker);
  hasSpecializationOut = true;
  return true;
}

} // namespace

const Definition *
NameResolver::resolveSumDefinitionForTypeText(const std::string &typeText,
                                              const std::string &namespacePrefix) const {
  if (typeText.empty()) {
    return nullptr;
  }
  std::string normalized = normalizeBindingTypeName(typeText);
  std::string base;
  std::string argText;
  std::vector<std::string> templateArgs;
  if (splitTemplateTypeName(normalized, base, argText)) {
    if (!splitTopLevelTemplateArgs(argText, templateArgs)) {
      return nullptr;
    }
    normalized = normalizeBindingTypeName(base);
  }

  auto definitionForPath = [&](const std::string &path) -> const Definition * {
    if (path.empty() || state_.sumNames.count(path) == 0) {
      return nullptr;
    }
    auto it = state_.defMap.find(path);
    if (it == state_.defMap.end() || it->second == nullptr || !isSumDefinition(*it->second)) {
      return nullptr;
    }
    return it->second;
  };

  auto definitionForGenericFamilyPath = [&](const std::string &path) -> const Definition * {
    if (path.empty()) {
      return nullptr;
    }
    if (templateArgs.empty()) {
      return definitionForPath(path);
    }

    std::string familyPath = path;
    size_t existingArity = 0;
    bool hasExistingSpecialization = false;
    if (splitGenericSumInternalPath(path, familyPath, existingArity, hasExistingSpecialization)) {
      if (hasExistingSpecialization) {
        return existingArity == templateArgs.size() ? definitionForPath(path) : nullptr;
      }
      if (existingArity != templateArgs.size()) {
        return nullptr;
      }
      const std::string specializedPath = path + templateSpecializationSuffixForSum(templateArgs);
      if (const Definition *specialized = definitionForPath(specializedPath)) {
        return specialized;
      }
      return definitionForPath(path);
    }

    const std::string arityPath = path + "__arity" + std::to_string(templateArgs.size());
    const std::string specializedPath =
        arityPath + templateSpecializationSuffixForSum(templateArgs);
    if (const Definition *specialized = definitionForPath(specializedPath)) {
      return specialized;
    }
    if (const Definition *arityDef = definitionForPath(arityPath)) {
      return arityDef;
    }
    if (const Definition *directSpecialized =
            definitionForPath(path + templateSpecializationSuffixForSum(templateArgs))) {
      return directSpecialized;
    }
    return nullptr;
  };

  if (!normalized.empty() && normalized.front() == '/') {
    return definitionForGenericFamilyPath(normalized);
  }

  auto importIt = importAliases_.find(normalized);
  if (importIt != importAliases_.end()) {
    if (const Definition *imported = definitionForGenericFamilyPath(importIt->second)) {
      return imported;
    }
  }

  std::string current = namespacePrefix;
  while (true) {
    if (!current.empty()) {
      const std::string direct = current + "/" + normalized;
      if (const Definition *directDef = definitionForGenericFamilyPath(direct)) {
        return directDef;
      }
      if (current.size() > normalized.size()) {
        const size_t start = current.size() - normalized.size();
        if (start > 0 && current[start - 1] == '/' &&
            current.compare(start, normalized.size(), normalized) == 0) {
          if (const Definition *currentDef = definitionForGenericFamilyPath(current)) {
            return currentDef;
          }
        }
      }
    } else {
      if (const Definition *rootDef = definitionForGenericFamilyPath("/" + normalized)) {
        return rootDef;
      }
    }
    if (current.empty()) {
      break;
    }
    const size_t slash = current.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      current.clear();
    } else {
      current.erase(slash);
    }
  }

  const std::string suffix = "/" + normalized;
  const Definition *uniqueMatch = nullptr;
  for (const auto &path : state_.sumNames) {
    if (path.size() < suffix.size() ||
        path.compare(path.size() - suffix.size(), suffix.size(), suffix) != 0) {
      continue;
    }
    const Definition *candidate = definitionForPath(path);
    if (candidate == nullptr) {
      continue;
    }
    if (uniqueMatch != nullptr && uniqueMatch != candidate) {
      return nullptr;
    }
    uniqueMatch = candidate;
  }
  return uniqueMatch;
}

bool NameResolver::resolveDeclaredSumMethodTarget(const std::string &sumPath,
                                                  const std::string &normalizedMethodName,
                                                  std::string &resolvedOut,
                                                  bool &isBuiltinOut) const {
  if (sumPath.empty() || state_.sumNames.count(sumPath) == 0) {
    return false;
  }
  auto stripGeneratedLeafSuffix = [](std::string path) {
    const size_t leafStart = path.find_last_of('/');
    const size_t searchStart =
        leafStart == std::string::npos ? 0 : leafStart + 1;
    const size_t generatedSuffix = path.find("__", searchStart);
    if (generatedSuffix != std::string::npos) {
      path.erase(generatedSuffix);
    }
    return path;
  };
  auto appendCandidate = [](std::vector<std::string> &candidates,
                            std::string candidate) {
    if (!candidate.empty() &&
        std::find(candidates.begin(), candidates.end(), candidate) ==
            candidates.end()) {
      candidates.push_back(std::move(candidate));
    }
  };

  std::vector<std::string> candidates;
  const std::string canonicalSumPath = stripGeneratedLeafSuffix(sumPath);
  if (canonicalSumPath != sumPath) {
    appendCandidate(candidates,
                    canonicalSumPath + "/" + normalizedMethodName);
  }
  appendCandidate(candidates, sumPath + "/" + normalizedMethodName);
  const size_t leafStart = canonicalSumPath.find_last_of('/');
  const std::string leafName = leafStart == std::string::npos
                                   ? canonicalSumPath
                                   : canonicalSumPath.substr(leafStart + 1);
  if (!leafName.empty()) {
    appendCandidate(candidates, "/" + leafName + "/" + normalizedMethodName);
  }

  for (const std::string &candidate : candidates) {
    if (hasDefinitionFamilyPath(candidate) ||
        hasDefinitionPath(candidate) ||
        hasImportedDefinitionPath(candidate)) {
      resolvedOut = candidate;
      isBuiltinOut = false;
      return true;
    }
  }
  return false;
}

std::string NameResolver::resolveSumTypePath(const std::string &typeText,
                                             const std::string &namespacePrefix) const {
  if (const Definition *sumDef =
          resolveSumDefinitionForTypeText(typeText, namespacePrefix)) {
    if (typeText.find('<') != std::string::npos &&
        sumDef->fullPath.find("__t") == std::string::npos) {
      std::string typeBase;
      std::string typeArgs;
      if (splitTemplateTypeName(normalizeBindingTypeName(typeText),
                                typeBase, typeArgs) &&
          !typeArgs.empty()) {
        const uint64_t hash = nameHashSkippingWhitespace(typeArgs);
        std::ostringstream candidate;
        candidate << sumDef->fullPath << "__t" << std::hex << hash;
        if (state_.sumNames.count(candidate.str()) > 0) {
          return candidate.str();
        }
      }
      if (auto specializedIt = uniqueSpecializationPathByBase_.find(sumDef->fullPath);
          specializedIt != uniqueSpecializationPathByBase_.end() &&
          state_.sumNames.count(specializedIt->second) > 0) {
        return specializedIt->second;
      }
    }
    return sumDef->fullPath;
  }
  return "";
}

bool NameResolver::maybeFailRetiredMaybeMutableHelperForType(
    const std::string &typeName,
    const std::string &typeTemplateArg,
    const std::string &normalizedMethodName,
    const Expr &receiver,
    bool &handledOut) {
  handledOut = false;
  if (!isRetiredMaybeMutableHelperName(normalizedMethodName)) {
    return false;
  }
  const std::string normalizedTypeName = normalizeBindingTypeName(typeName);
  std::string normalizedBaseTypeName = normalizedTypeName;
  if (!normalizedBaseTypeName.empty() && normalizedBaseTypeName.front() == '/') {
    normalizedBaseTypeName.erase(normalizedBaseTypeName.begin());
  }
  const std::string typeTextForResolution =
      (typeName.empty() || typeTemplateArg.empty())
          ? typeName
          : typeName + "<" + typeTemplateArg + ">";
  std::string resolvedMaybeType =
      resolveSumTypePath(typeTextForResolution, receiver.namespacePrefix());
  if (resolvedMaybeType.empty()) {
    resolvedMaybeType = resolveSumTypePath(typeName, receiver.namespacePrefix());
  }
  if (!isMaybeSumTypePath(resolvedMaybeType) &&
      !isMaybeSumTypePath(normalizedTypeName) &&
      !isMaybeSumTypePath(normalizedBaseTypeName)) {
    return false;
  }
  handledOut = true;
  std::string replacement;
  if (normalizedMethodName == "set") {
    replacement = "use some<T>(value) or Maybe<T>{[some] value} instead";
  } else if (normalizedMethodName == "clear") {
    replacement = "use Maybe<T>{} or none<T>() instead";
  } else {
    replacement = "use pick(value) and rebind the Maybe explicitly instead";
  }
  return diagnostics_.failExprDiagnostic(receiver,
                                         "sum-backed Maybe<T> has no mutable helper " +
                                             normalizedMethodName + "; " + replacement);
}

bool NameResolver::resolveRetiredMaybeMutableHelperMethodTarget(
    const Expr &receiver,
    const std::string &normalizedMethodName,
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    bool &handledOut) {
  handledOut = false;
  if (!isRetiredMaybeMutableHelperName(normalizedMethodName)) {
    return false;
  }
  std::string receiverTypeName;
  std::string receiverTypeTemplateArg;
  if (receiver.kind() == Expr::Kind::Name) {
    if (const BindingInfo *paramBinding = findParamBinding(params, receiver.name())) {
      receiverTypeName = paramBinding->typeName;
      receiverTypeTemplateArg = paramBinding->typeTemplateArg;
    } else if (auto it = locals.find(receiver.name()); it != locals.end()) {
      receiverTypeName = it->second.typeName;
      receiverTypeTemplateArg = it->second.typeTemplateArg;
    }
  } else if (receiver.kind() == Expr::Kind::Call) {
    BindingInfo inferredReceiverBinding;
    if (withPreservedError([&]() {
          return host_.inferBindingTypeFromInitializer(
              receiver, params, locals, inferredReceiverBinding, nullptr);
        }) &&
        !inferredReceiverBinding.typeName.empty()) {
      receiverTypeName = normalizeBindingTypeName(inferredReceiverBinding.typeName);
      receiverTypeTemplateArg = inferredReceiverBinding.typeTemplateArg;
    }
  }
  return maybeFailRetiredMaybeMutableHelperForType(
      receiverTypeName, receiverTypeTemplateArg, normalizedMethodName, receiver, handledOut);
}

std::string
NameResolver::resolveMethodTargetStructTypePath(const std::string &typeName,
                                                const std::string &namespacePrefix) const {
  if (typeName.empty()) {
    return "";
  }
  if (!typeName.empty() && typeName[0] == '/') {
    return typeName;
  }
  std::string current = namespacePrefix;
  while (true) {
    if (!current.empty()) {
      std::string scoped = current + "/" + typeName;
      if (state_.structNames.count(scoped) > 0) {
        return scoped;
      }
      if (current.size() > typeName.size()) {
        const size_t start = current.size() - typeName.size();
        if (start > 0 && current[start - 1] == '/' &&
            current.compare(start, typeName.size(), typeName) == 0 &&
            state_.structNames.count(current) > 0) {
          return current;
        }
      }
    } else {
      std::string root = "/" + typeName;
      if (state_.structNames.count(root) > 0) {
        return root;
      }
    }
    if (current.empty()) {
      break;
    }
    const size_t slash = current.find_last_of('/');
    if (slash == std::string::npos || slash == 0) {
      current.clear();
    } else {
      current.erase(slash);
    }
  }
  auto importIt = importAliases_.find(typeName);
  if (importIt != importAliases_.end()) {
    return importIt->second;
  }
  return "";
}

bool NameResolver::resolveFieldBindingTarget(
    const std::vector<ParameterInfo> &params,
    const std::unordered_map<std::string, BindingInfo> &locals,
    const Expr &target,
    BindingInfo &bindingOut) {
  if (!(target.kind() == Expr::Kind::Call && target.isFieldAccess && target.args().size() == 1)) {
    return false;
  }
  return resolveStructFieldBinding(
      params, locals, target.args().front(), target.name(), bindingOut);
}

bool NameResolver::extractWrappedPointeeType(const std::string &typeText,
                                             std::string &pointeeTypeOut) const {
  pointeeTypeOut.clear();
  std::string base;
  std::string argText;
  if (!splitTemplateTypeName(normalizeBindingTypeName(typeText), base, argText)) {
    return false;
  }
  base = normalizeBindingTypeName(base);
  if (base != "Reference" && base != "Pointer") {
    return false;
  }
  std::vector<std::string> args;
  if (!splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
    return false;
  }
  pointeeTypeOut = args.front();
  return !pointeeTypeOut.empty();
}

} // namespace primec::semantics
