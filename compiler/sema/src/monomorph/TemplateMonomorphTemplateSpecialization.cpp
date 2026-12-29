#include <algorithm>
#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/TemplateMonomorphDefinitionBindingSetup.h"
#include "monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.h"
#include "monomorph/TemplateMonomorphDefinitionReturnOrchestration.h"
#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExecutionRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphFinalOrchestration.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "monomorph/TemplateMonomorphTemplateSpecialization.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "helpers/SemanticsHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "monomorph/TemplateMonomorphCoreUtilities.h"
#include "monomorph/TemplateMonomorphSetupUtilities.h"
#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h"
#include "monomorph/TemplateMonomorphSourceDefinitionSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <sstream>


namespace primec {

std::vector<Definition> collectTemplateSpecializationFamily(const std::string &basePath, const Context &ctx) {
  std::vector<Definition> family;
  family.reserve(ctx.sourceDefs.size());
  for (const auto &entry : ctx.sourceDefs) {
    if (isPathPrefix(basePath, entry.first)) {
      family.push_back(entry.second);
    }
  }
  return family;
}

bool canReplaceGeneratedTemplateShell(const Definition &existingDef, const Definition &clone) {
  if (existingDef.templateArgs.empty()) {
    return false;
  }
  const size_t slash = clone.fullPath.find_last_of('/');
  if (slash == std::string::npos) {
    return false;
  }
  return isGeneratedTemplateSpecializationPath(std::string_view(clone.fullPath).substr(0, slash));
}

std::string parentPathForDefinition(const std::string &path) {
  const size_t slash = path.find_last_of('/');
  if (slash == std::string::npos) {
    return {};
  }
  return path.substr(0, slash);
}

std::vector<TemplateRootInfo> collectNestedTemplateRoots(const std::string &basePath,
                                                         const std::vector<Definition> &family) {
  std::vector<TemplateRootInfo> nestedTemplates;
  nestedTemplates.reserve(family.size());
  for (const auto &def : family) {
    if (def.fullPath == basePath) {
      continue;
    }
    if (!def.templateArgs.empty()) {
      nestedTemplates.push_back({def.fullPath, def.templateArgs});
    }
  }
  return nestedTemplates;
}

std::optional<size_t> finalTypePackParameterIndex(const Definition &def) {
  for (size_t i = 0; i < def.templateArgIsPack.size(); ++i) {
    if (def.templateArgIsPack[i]) {
      return i;
    }
  }
  return std::nullopt;
}

bool definitionAllowsEmptyTypePackSpecialization(const Definition &def) {
  const std::optional<size_t> packIndex = finalTypePackParameterIndex(def);
  return packIndex.has_value() && *packIndex == 0;
}

bool bindTemplateArguments(const Definition &baseDef,
                           const std::vector<std::string> &resolvedArgs,
                           const std::vector<TemplateArgument> *resolvedArgDetails,
                           const std::string &displayPath,
                           TemplateArgumentBinding &bindingOut,
                           std::string &error) {
  bindingOut = {};
  const std::optional<size_t> packIndex = finalTypePackParameterIndex(baseDef);
  if (!packIndex.has_value()) {
    if (baseDef.templateArgs.size() != resolvedArgs.size()) {
      std::ostringstream out;
      out << "template argument count mismatch for " << displayPath
          << ": expected " << baseDef.templateArgs.size()
          << ", got " << resolvedArgs.size();
      error = out.str();
      return false;
    }
    bindingOut.mapping.reserve(baseDef.templateArgs.size());
    for (size_t i = 0; i < baseDef.templateArgs.size(); ++i) {
      bindingOut.mapping.emplace(baseDef.templateArgs[i], resolvedArgs[i]);
      if (normalizedTemplateArgumentAt(resolvedArgs, resolvedArgDetails, i).kind ==
          TemplateArgumentKind::Integer) {
        bindingOut.integerParameters.insert(baseDef.templateArgs[i]);
      }
    }
    return true;
  }

  const size_t ordinaryParameterCount = *packIndex;
  if (resolvedArgs.size() < ordinaryParameterCount) {
    std::ostringstream out;
    out << "template argument count mismatch for " << displayPath
        << ": expected at least " << ordinaryParameterCount
        << ", got " << resolvedArgs.size();
    error = out.str();
    return false;
  }
  bindingOut.mapping.reserve(ordinaryParameterCount);
  for (size_t i = 0; i < ordinaryParameterCount; ++i) {
    bindingOut.mapping.emplace(baseDef.templateArgs[i], resolvedArgs[i]);
    if (normalizedTemplateArgumentAt(resolvedArgs, resolvedArgDetails, i).kind ==
        TemplateArgumentKind::Integer) {
      bindingOut.integerParameters.insert(baseDef.templateArgs[i]);
    }
  }
  TemplatePackBinding packBinding;
  packBinding.parameterName = baseDef.templateArgs[*packIndex];
  packBinding.arguments.assign(resolvedArgs.begin() +
                                   static_cast<std::ptrdiff_t>(ordinaryParameterCount),
                               resolvedArgs.end());
  bindingOut.packBindings.push_back(std::move(packBinding));
  return true;
}

std::unordered_set<std::string> collectShadowedTemplateParams(const std::string &definitionPath,
                                                              const std::vector<TemplateRootInfo> &nestedTemplates) {
  std::unordered_set<std::string> shadowedParams;
  for (const auto &nested : nestedTemplates) {
    if (isPathPrefix(nested.fullPath, definitionPath)) {
      for (const auto &param : nested.params) {
        shadowedParams.insert(param);
      }
    }
  }
  return shadowedParams;
}

bool isUnderNestedTemplateRoot(const std::string &basePath,
                               const std::string &definitionPath,
                               const std::vector<TemplateRootInfo> &nestedTemplates) {
  if (definitionPath == basePath) {
    return false;
  }
  for (const auto &nested : nestedTemplates) {
    if (isPathPrefix(nested.fullPath, definitionPath)) {
      return true;
    }
  }
  return false;
}

bool isSliceTemplateBasePath(std::string_view basePath) {
  const std::string_view prefix = collection_helpers::kCanonicalSlicePrefix;
  if (!basePath.starts_with(prefix)) {
    return false;
  }
  const std::string_view leaf = basePath.substr(prefix.size());
  return leaf == "ReadSlice" || leaf == "WriteSlice";
}

bool isSliceComparableOnlyMethod(std::string_view basePath, std::string_view defPath) {
  if (!isSliceTemplateBasePath(basePath)) {
    return false;
  }
  if (defPath.size() <= basePath.size() + 1 || defPath[basePath.size()] != '/') {
    return false;
  }
  const std::string_view leaf = defPath.substr(basePath.size() + 1);
  return leaf == "find" || leaf == "rfind" || leaf == "contains" || leaf == "occurrences" ||
         leaf == "equals" || leaf == "compare" || leaf == "startsWith" || leaf == "endsWith" ||
         leaf == "findSlice" || leaf == "splitCount" || leaf == "splitPart" || leaf == "sort";
}

bool isStructTemplateArg(const std::string &arg, const Context &ctx) {
  const auto check = [&](const std::string &path) {
    const auto it = ctx.sourceDefs.find(path);
    return it != ctx.sourceDefs.end() && isStructDefinition(it->second);
  };
  if (check(arg)) {
    return true;
  }
  if (!arg.empty() && arg.front() != '/') {
    if (check("/" + arg)) {
      return true;
    }
    if (const auto aliasIt = ctx.importAliases.find(arg);
        aliasIt != ctx.importAliases.end() && check(aliasIt->second)) {
      return true;
    }
    std::string prefix = ctx.currentDefinitionPath;
    while (true) {
      const size_t slash = prefix.rfind('/');
      if (slash == std::string::npos || slash == 0) {
        break;
      }
      prefix.resize(slash);
      if (check(prefix + "/" + arg)) {
        return true;
      }
    }
  }
  return false;
}

bool specializeTemplateDefinitionFamily(const std::string &basePath,
                                        const TemplateArgumentBinding &templateBinding,
                                        const std::string &specializedBasePath,
                                        const std::string &specializedName,
                                        const std::string &cacheKey,
                                        const std::vector<std::string> &resolvedArgs,
                                        Context &ctx,
                                        std::string &error) {
  const std::string requestedBy = ctx.currentDefinitionPath;
  std::vector<Definition> family = collectTemplateSpecializationFamily(basePath, ctx);
  if (isSliceTemplateBasePath(basePath) && resolvedArgs.size() == 1 &&
      isStructTemplateArg(resolvedArgs[0], ctx)) {
    family.erase(std::remove_if(family.begin(),
                                family.end(),
                                [&](const Definition &def) {
                                  return isSliceComparableOnlyMethod(basePath, def.fullPath);
                                }),
                 family.end());
  }
  // Rewrite the base definition first: its methods read field types of the instance through `this`
  // (`ident(this.base)` infers from the field), so the instance struct is registered before they are rewritten.
  size_t baseOriginalIndex = 0;
  for (size_t i = 0; i < family.size(); ++i) {
    if (family[i].fullPath == basePath) {
      baseOriginalIndex = i;
      break;
    }
  }
  std::stable_partition(family.begin(), family.end(), [&](const Definition &def) { return def.fullPath == basePath; });
  const std::vector<TemplateRootInfo> nestedTemplates = collectNestedTemplateRoots(basePath, family);
  std::vector<Definition> clones;
  clones.reserve(family.size());
  std::vector<bool> cloneOutputs;
  cloneOutputs.reserve(family.size());
  std::unordered_set<std::string> clonePaths;
  clonePaths.reserve(family.size());
  std::vector<bool> replaceExistingShells;
  replaceExistingShells.reserve(family.size());

  // `family` is a private copy: each definition becomes its clone in place.
  for (Definition &def : family) {
    const std::string defPath = def.fullPath;
    const bool shouldOutputClone = !isUnderNestedTemplateRoot(basePath, defPath, nestedTemplates);
    const std::string defNamespacePrefix = def.namespacePrefix;
    Definition clone = std::move(def);
    clone.fullPath = replacePathPrefix(defPath, basePath, specializedBasePath);
    clone.namespacePrefix = replacePathPrefix(defNamespacePrefix, basePath, specializedBasePath);
    if (defPath == basePath) {
      clone.name = specializedName;
      clone.namespacePrefix = parentPathForDefinition(specializedBasePath);
      clone.templateArgs.clear();
      clone.templateArgIsPack.clear();
      clone.instanceOfTemplate = basePath;
      clone.instanceTemplateArgs = resolvedArgs;
      clone.instanceRequestedBy = requestedBy;
    }
    if (!templateBinding.packBindings.empty() && shouldOutputClone) {
      clone.templatePackBindings = templateBinding.packBindings;
    }
    if (!clonePaths.insert(clone.fullPath).second) {
      error = "template specialization conflicts with existing definition: " + clone.fullPath;
      ctx.specializationCache.erase(cacheKey);
      return false;
    }
    const auto existingIt = ctx.sourceDefs.find(clone.fullPath);
    const bool replaceExistingShell = existingIt != ctx.sourceDefs.end() &&
                                      canReplaceGeneratedTemplateShell(existingIt->second, clone);
    if (existingIt != ctx.sourceDefs.end() && !replaceExistingShell) {
      error = "template specialization conflicts with existing definition: " + clone.fullPath;
      ctx.specializationCache.erase(cacheKey);
      return false;
    }

    const std::unordered_set<std::string> shadowedParams =
        collectShadowedTemplateParams(defPath, nestedTemplates);
    SubstMap mapping = templateBinding.mapping;
    for (const auto &param : shadowedParams) {
      mapping.erase(param);
    }
    if (!rewriteDefinition(clone, mapping, shadowedParams, ctx, error)) {
      ctx.specializationCache.erase(cacheKey);
      return false;
    }
    if (defPath == basePath && isStructDefinition(clone) && !replaceExistingShell &&
        ctx.sourceDefs.count(clone.fullPath) == 0) {
      ctx.sourceDefs.emplace(clone.fullPath, clone);
      ctx.sourceDefsFamilyPathIndexValid = false;
    }
    clones.push_back(std::move(clone));
    cloneOutputs.push_back(shouldOutputClone);
    replaceExistingShells.push_back(replaceExistingShell);
  }
  // Emit in the original family order (nested definitions before their parent).
  if (baseOriginalIndex > 0 && baseOriginalIndex < clones.size()) {
    std::rotate(clones.begin(), clones.begin() + 1, clones.begin() + static_cast<std::ptrdiff_t>(baseOriginalIndex) + 1);
    auto rotateFlags = [&](std::vector<bool> &flags) {
      const bool first = flags.front();
      for (size_t i = 0; i < baseOriginalIndex; ++i) {
        flags[i] = flags[i + 1];
      }
      flags[baseOriginalIndex] = first;
    };
    rotateFlags(cloneOutputs);
    rotateFlags(replaceExistingShells);
  }

  for (size_t cloneIndex = 0; cloneIndex < clones.size(); ++cloneIndex) {
    Definition &clone = clones[cloneIndex];
    if (replaceExistingShells[cloneIndex]) {
      ctx.sourceDefs[clone.fullPath] = clone;
    } else {
      ctx.sourceDefs.try_emplace(clone.fullPath, clone);
    }
    if (!clone.templateArgs.empty()) {
      ctx.templateDefs.insert(clone.fullPath);
    } else {
      ctx.templateDefs.erase(clone.fullPath);
    }

    if (cloneOutputs[cloneIndex] && clone.templateArgs.empty()) {
      if (ctx.outputPaths.insert(clone.fullPath).second) {
        ctx.outputDefs.push_back(std::move(clone));
      }
    }
  }
  if (!clones.empty()) {
    ctx.sourceDefsFamilyPathIndexValid = false;
  }

  // The overloaded methods of the generic struct (same name, different parameters) were cloned under their internal
  // names; the specialization gets the same families under its own path, so a call selects among them as it does in
  // a struct that is not generic.
  const std::string methodPrefix = basePath + "/";
  std::vector<std::string> overloadedMethodPaths;
  for (const auto &[publicPath, entries] : ctx.helperOverloads) {
    (void)entries;
    if (publicPath.rfind(methodPrefix, 0) == 0) {
      overloadedMethodPaths.push_back(publicPath);
    }
  }
  std::sort(overloadedMethodPaths.begin(), overloadedMethodPaths.end());
  for (const std::string &publicPath : overloadedMethodPaths) {
    const std::string specializedPublicPath = specializedBasePath + publicPath.substr(basePath.size());
    if (ctx.helperOverloads.count(specializedPublicPath) > 0) {
      continue;
    }
    std::vector<HelperOverloadEntry> specializedEntries = ctx.helperOverloads.at(publicPath);
    for (HelperOverloadEntry &entry : specializedEntries) {
      if (entry.internalPath.rfind(methodPrefix, 0) != 0 || entry.sourceKey.rfind(methodPrefix, 0) != 0) {
        continue;
      }
      entry.internalPath = specializedBasePath + entry.internalPath.substr(basePath.size());
      entry.sourceKey = specializedBasePath + entry.sourceKey.substr(basePath.size());
      ctx.helperOverloadInternalToPublic.emplace(entry.internalPath, specializedPublicPath);
      ctx.helperOverloadDefinitionIdentity.emplace(entry.sourceKey, entry.internalPath);
    }
    ctx.helperOverloads.emplace(specializedPublicPath, std::move(specializedEntries));
  }

  return true;
}

} // namespace primec
