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
#include "primec/support/CompileContext.h"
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

#include <algorithm>
#include <sstream>

#include "primec/support/CollectionHelperNames.h"

namespace primec {

Context makeTemplateMonomorphContext(Program &program) {
  return Context(program);
}

void buildImportAliases(Context &ctx) {
  ctx.directImportAliases.clear();
  ctx.transitiveImportAliases.clear();
  ctx.stdlibScopedImportAliases.clear();
  ctx.importAliases.clear();
  ctx.directImportAliasTargets.clear();
  ctx.transitiveImportAliasTargets.clear();
  ctx.stdlibScopedImportAliasTargets.clear();
  ctx.importAliasTargets.clear();
  const std::string InternalVectorTypePath =
      semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
  const auto &directImportPaths =
      ctx.program.sourceImports.empty() ? ctx.program.imports : ctx.program.sourceImports;
  auto stdlibSurfaceImportAliasPriority = [](const StdlibSurfaceMetadata &metadata) {
    switch (metadata.shape) {
    case StdlibSurfaceShape::ConstructorFamily:
      return 30;
    case StdlibSurfaceShape::ErrorFamily:
      return 20;
    case StdlibSurfaceShape::HelperFamily:
      return 10;
    }
    return 0;
  };
  auto stdlibSurfaceMatchesImportAliasPath = [](const StdlibSurfaceMetadata &metadata,
                                                const std::string_view importPath) {
    return metadata.canonicalPath == importPath ||
           std::find(metadata.importAliasSpellings.begin(),
                     metadata.importAliasSpellings.end(),
                     importPath) != metadata.importAliasSpellings.end();
  };
  auto findStdlibSurfaceImportAliasMetadata =
      [&](const std::string_view importPath) -> const StdlibSurfaceMetadata * {
    const StdlibSurfaceMetadata *bestMatch = nullptr;
    int bestPriority = -1;
    for (const StdlibSurfaceMetadata &metadata : stdlibSurfaceRegistry()) {
      if (!stdlibSurfaceMatchesImportAliasPath(metadata, importPath)) {
        continue;
      }
      const int priority = stdlibSurfaceImportAliasPriority(metadata);
      if (bestMatch == nullptr || priority > bestPriority) {
        bestMatch = &metadata;
        bestPriority = priority;
      }
    }
    return bestMatch;
  };
  auto findStdlibSurfaceWildcardAliasMetadata =
      [&](const std::string_view importRoot,
          const std::string_view aliasName) -> const StdlibSurfaceMetadata * {
    const StdlibSurfaceMetadata *bestMatch = nullptr;
    int bestPriority = -1;
    for (const StdlibSurfaceMetadata &metadata : stdlibSurfaceRegistry()) {
      if (metadata.canonicalImportRoot != importRoot) {
        continue;
      }
      if (std::find(metadata.importAliasSpellings.begin(),
                    metadata.importAliasSpellings.end(),
                    aliasName) == metadata.importAliasSpellings.end()) {
        continue;
      }
      const int priority = stdlibSurfaceImportAliasPriority(metadata);
      if (bestMatch == nullptr || priority > bestPriority) {
        bestMatch = &metadata;
        bestPriority = priority;
      }
    }
    return bestMatch;
  };
  auto shouldSkipWildcardAlias = [](const std::string &prefix, const std::string &remainder) {
    return prefix == "/std/collections" && (remainder == "vector" || remainder == "map");
  };
  auto shouldKeepSoaHelperTargetOutOfImportAliases = [](const std::string &aliasName,
                                                        const std::string &targetPath) {
    return targetPath.rfind(templateMonomorphCompatibilitySoaHelperPrefix(), 0) == 0 &&
           (aliasName == "count" || aliasName == "get" || aliasName == "ref" ||
            aliasName == collection_helpers::kCountRef ||
            aliasName == collection_helpers::kGetRef || aliasName == collection_helpers::kRefRef ||
            aliasName == "reserve" || aliasName == "push" ||
            aliasName == templateMonomorphSoaToAosHelperName() ||
            aliasName == templateMonomorphSoaToAosHelperName(true));
  };
  auto recordAliasTarget =
      [](std::unordered_map<std::string, std::vector<std::string>> &targetAliasTargets,
         const std::string &aliasName,
         const std::string &targetPath) {
        auto &targets = targetAliasTargets[aliasName];
        if (std::find(targets.begin(), targets.end(), targetPath) == targets.end()) {
          targets.push_back(targetPath);
        }
      };
  auto targetsForAliasMap = [&](std::unordered_map<std::string, std::string> &targetAliases)
      -> std::unordered_map<std::string, std::vector<std::string>> & {
    if (&targetAliases == &ctx.directImportAliases) {
      return ctx.directImportAliasTargets;
    }
    return ctx.transitiveImportAliasTargets;
  };
  auto registerAlias = [&](std::unordered_map<std::string, std::string> &targetAliases,
                           const std::string &aliasName,
                           const std::string &targetPath) {
    recordAliasTarget(targetsForAliasMap(targetAliases), aliasName, targetPath);
    targetAliases.emplace(aliasName, targetPath);
    if (!shouldKeepSoaHelperTargetOutOfImportAliases(aliasName, targetPath)) {
      recordAliasTarget(ctx.importAliasTargets, aliasName, targetPath);
      ctx.importAliases.emplace(aliasName, targetPath);
    }
  };
  auto registerDefinitionAlias = [&](std::unordered_map<std::string, std::string> &targetAliases,
                                     const std::string &aliasName,
                                     const std::string &targetPath) {
    recordAliasTarget(targetsForAliasMap(targetAliases), aliasName, targetPath);
    targetAliases[aliasName] = targetPath;
    if (!shouldKeepSoaHelperTargetOutOfImportAliases(aliasName, targetPath)) {
      recordAliasTarget(ctx.importAliasTargets, aliasName, targetPath);
      ctx.importAliases[aliasName] = targetPath;
    }
  };
  auto registerStdlibSurfaceExactAlias =
      [&](std::unordered_map<std::string, std::string> &targetAliases,
          const std::string &importPath) {
        const StdlibSurfaceMetadata *metadata = findStdlibSurfaceImportAliasMetadata(importPath);
        if (metadata == nullptr) {
          return false;
        }
        const size_t slash = importPath.find_last_of('/');
        const std::string aliasName =
            slash == std::string::npos ? importPath : importPath.substr(slash + 1);
        if (aliasName.empty()) {
          return false;
        }
        registerDefinitionAlias(targetAliases, aliasName, std::string(metadata->canonicalPath));
        return true;
      };
  auto registerStdlibSurfaceWildcardAliases =
      [&](std::unordered_map<std::string, std::string> &targetAliases, const std::string &prefix) {
        for (const StdlibSurfaceMetadata &metadata : stdlibSurfaceRegistry()) {
          if (metadata.canonicalImportRoot != prefix) {
            continue;
          }
          for (const std::string_view spelling : metadata.importAliasSpellings) {
            if (spelling.empty() || spelling.front() == '/') {
              continue;
            }
            const StdlibSurfaceMetadata *preferred =
                findStdlibSurfaceWildcardAliasMetadata(prefix, spelling);
            if (preferred != &metadata) {
              continue;
            }
            registerDefinitionAlias(
                targetAliases, std::string(spelling), std::string(preferred->canonicalPath));
          }
        }
      };
  for (const auto &importPath : directImportPaths) {
    if (importPath.empty() || importPath[0] != '/') {
      continue;
    }
    bool isWildcard = false;
    std::string prefix;
    if (importPath.size() >= 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
      isWildcard = true;
      prefix = importPath.substr(0, importPath.size() - 2);
    } else if (importPath.find('/', 1) == std::string::npos) {
      isWildcard = true;
      prefix = importPath;
    }
    if (isWildcard) {
      registerStdlibSurfaceWildcardAliases(ctx.directImportAliases, prefix);
      if (prefix == collection_paths::moduleRoot(collection_paths::kVectorFolder)) {
        if (ctx.sourceDefs.count(InternalVectorTypePath) > 0) {
          registerDefinitionAlias(ctx.directImportAliases, "Vector", InternalVectorTypePath);
        }
      }
      const std::string scopedPrefix = prefix + "/";
      for (const auto &[publicPath, overloads] : ctx.helperOverloads) {
        (void)overloads;
        if (publicPath.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = publicPath.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (shouldSkipWildcardAlias(prefix, remainder)) {
          continue;
        }
        registerAlias(ctx.directImportAliases, remainder, publicPath);
      }
      for (const auto &[publicPath, overloads] : ctx.genericTypeOverloads) {
        (void)overloads;
        if (publicPath.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = publicPath.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (shouldSkipWildcardAlias(prefix, remainder)) {
          continue;
        }
        registerAlias(ctx.directImportAliases, remainder, publicPath);
      }
      for (const auto &entry : ctx.sourceDefs) {
        const std::string &path = entry.first;
        if (ctx.helperOverloadInternalToPublic.count(path) > 0) {
          continue;
        }
        if (ctx.genericTypeOverloadInternalToPublic.count(path) > 0) {
          continue;
        }
        if (path.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = path.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (shouldSkipWildcardAlias(prefix, remainder)) {
          continue;
        }
        registerDefinitionAlias(ctx.directImportAliases, remainder, path);
      }
      continue;
    }
    if (registerStdlibSurfaceExactAlias(ctx.directImportAliases, importPath)) {
      continue;
    }
    auto defIt = ctx.sourceDefs.find(importPath);
    if (defIt == ctx.sourceDefs.end()) {
      if (ctx.helperOverloads.count(importPath) == 0 &&
          ctx.genericTypeOverloads.count(importPath) == 0) {
        continue;
      }
    }
    const std::string remainder = importPath.substr(importPath.find_last_of('/') + 1);
    if (remainder.empty()) {
      continue;
    }
    if (defIt != ctx.sourceDefs.end()) {
      registerDefinitionAlias(ctx.directImportAliases, remainder, importPath);
    } else {
      registerAlias(ctx.directImportAliases, remainder, importPath);
    }
  }

  if (ctx.program.sourceImports.empty()) {
    return;
  }

  std::unordered_set<std::string> directImportSet(directImportPaths.begin(),
                                                  directImportPaths.end());
  for (const auto &importPath : ctx.program.imports) {
    if (directImportSet.count(importPath) != 0 || importPath.empty() || importPath[0] != '/') {
      continue;
    }
    bool isWildcard = false;
    std::string prefix;
    if (importPath.size() >= 2 && importPath.compare(importPath.size() - 2, 2, "/*") == 0) {
      isWildcard = true;
      prefix = importPath.substr(0, importPath.size() - 2);
    } else if (importPath.find('/', 1) == std::string::npos) {
      isWildcard = true;
      prefix = importPath;
    }
    if (isWildcard) {
      registerStdlibSurfaceWildcardAliases(ctx.transitiveImportAliases, prefix);
      if (prefix == collection_paths::moduleRoot(collection_paths::kVectorFolder)) {
        if (ctx.sourceDefs.count(InternalVectorTypePath) > 0) {
          registerDefinitionAlias(ctx.transitiveImportAliases, "Vector", InternalVectorTypePath);
        }
        // Fall through to the member scans so transitive collection
        // module imports expose their helper names to stdlib-scoped
        // resolution exactly like every other module.
      }
      const std::string scopedPrefix = prefix + "/";
      for (const auto &[publicPath, overloads] : ctx.helperOverloads) {
        (void)overloads;
        if (publicPath.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = publicPath.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (shouldSkipWildcardAlias(prefix, remainder) || semantics::isRootBuiltinName(remainder)) {
          continue;
        }
        registerAlias(ctx.transitiveImportAliases, remainder, publicPath);
      }
      for (const auto &[publicPath, overloads] : ctx.genericTypeOverloads) {
        (void)overloads;
        if (publicPath.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = publicPath.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (shouldSkipWildcardAlias(prefix, remainder) || semantics::isRootBuiltinName(remainder)) {
          continue;
        }
        registerAlias(ctx.transitiveImportAliases, remainder, publicPath);
      }
      for (const auto &entry : ctx.sourceDefs) {
        const std::string &path = entry.first;
        if (ctx.helperOverloadInternalToPublic.count(path) > 0) {
          continue;
        }
        if (ctx.genericTypeOverloadInternalToPublic.count(path) > 0) {
          continue;
        }
        if (path.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        const std::string remainder = path.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (shouldSkipWildcardAlias(prefix, remainder) || semantics::isRootBuiltinName(remainder)) {
          continue;
        }
        registerDefinitionAlias(ctx.transitiveImportAliases, remainder, path);
      }
      continue;
    }
    if (registerStdlibSurfaceExactAlias(ctx.transitiveImportAliases, importPath)) {
      continue;
    }
    const std::string remainder = importPath.substr(importPath.find_last_of('/') + 1);
    if (remainder.empty()) {
      continue;
    }
    if (ctx.sourceDefs.count(importPath) > 0) {
      registerDefinitionAlias(ctx.transitiveImportAliases, remainder, importPath);
    } else {
      registerAlias(ctx.transitiveImportAliases, remainder, importPath);
    }
  }

  ctx.stdlibScopedImportAliases = ctx.transitiveImportAliases;
  for (const auto &[aliasName, targetPath] : ctx.directImportAliases) {
    ctx.stdlibScopedImportAliases[aliasName] = targetPath;
  }
  ctx.stdlibScopedImportAliasTargets = ctx.transitiveImportAliasTargets;
  for (const auto &[aliasName, targetPaths] : ctx.directImportAliasTargets) {
    for (const std::string &targetPath : targetPaths) {
      recordAliasTarget(ctx.stdlibScopedImportAliasTargets, aliasName, targetPath);
    }
  }
}

bool isPathUnderTemplateRoot(const std::string &path,
                             const std::unordered_set<std::string> &templateRoots) {
  if (templateRoots.empty() || path.empty()) {
    return false;
  }
  if (templateRoots.find(path) != templateRoots.end()) {
    return true;
  }
  std::string prefix;
  prefix.reserve(path.size());
  size_t pos = 0;
  while ((pos = path.find('/', pos + 1)) != std::string::npos) {
    prefix.assign(path, 0, pos);
    if (templateRoots.find(prefix) != templateRoots.end()) {
      return true;
    }
  }
  return false;
}

bool rewriteMonomorphizedDefinitions(Context &ctx,
                                     const std::unordered_set<std::string> &templateRoots,
                                     std::string &error) {
  const auto *onlyDefs = CompileContext::current().onlyValidateDefinitions;
  const auto *baseDefs = static_cast<const std::unordered_map<std::string, const Definition *> *>(
      CompileContext::current().basePostMonomorphDefs);
  const bool useBaseDefs = onlyDefs != nullptr && baseDefs != nullptr;
  for (const auto &def : ctx.program.definitions) {
    if (useBaseDefs && onlyDefs->count(def.fullPath) == 0) {
      if (isPathUnderTemplateRoot(def.fullPath, templateRoots)) {
        const bool isPublic = std::any_of(def.transforms.begin(),
                                          def.transforms.end(),
                                          [](const Transform &t) { return t.name == "public"; });
        if (isPublic && !def.templateArgs.empty()) {
          ctx.droppedTemplatePaths.push_back(def.fullPath);
        }
        continue;
      }
      if (const auto baseIt = baseDefs->find(def.fullPath); baseIt != baseDefs->end()) {
        if (ctx.outputPaths.insert(baseIt->second->fullPath).second) {
          ctx.outputDefs.push_back(*baseIt->second);
        }
        continue;
      }
    }
    Definition clone = def;
    std::string overloadInternalPath;
    std::string overloadName;
    if (resolveHelperOverloadDefinitionIdentity(def, ctx, overloadInternalPath, overloadName)) {
      clone.fullPath = std::move(overloadInternalPath);
      clone.name = std::move(overloadName);
    } else if (resolveGenericTypeOverloadDefinitionIdentity(
                   def, ctx, overloadInternalPath, overloadName)) {
      clone.fullPath = std::move(overloadInternalPath);
      clone.name = std::move(overloadName);
    }
    if (isPathUnderTemplateRoot(clone.fullPath, templateRoots)) {
      const bool isPublic =
          std::any_of(def.transforms.begin(), def.transforms.end(), [](const Transform &transform) {
            return transform.name == "public";
          });
      if (isPublic && !def.templateArgs.empty()) {
        ctx.droppedTemplatePaths.push_back(def.fullPath);
      }
      continue;
    }
    // Concrete (non-template) internal stdlib definitions are already in canonical
    // form — their template siblings get instantiated on demand. Skip the full
    // rewrite pass for these to avoid O(n) traversals over thousands of bodies.
    const bool isConcreteInternal =
        def.templateArgs.empty() && def.namespacePrefix.find("/internal_") != std::string::npos;
    if (!isConcreteInternal) {
      if (!rewriteDefinition(clone, SubstMap{}, {}, ctx, error)) {
        return false;
      }
    }
    if (ctx.outputPaths.insert(clone.fullPath).second) {
      ctx.outputDefs.push_back(std::move(clone));
    }
  }
  if (useBaseDefs) {
    for (const auto &[path, baseDef] : *baseDefs) {
      if (onlyDefs->count(path) == 0 && ctx.outputPaths.insert(path).second) {
        ctx.outputDefs.push_back(*baseDef);
      }
    }
  }
  return true;
}

bool rewriteMonomorphizedExecutions(Context &ctx, std::string &error) {
  ctx.outputExecs.reserve(ctx.program.executions.size());
  for (const auto &exec : ctx.program.executions) {
    Execution clone = exec;
    if (!rewriteExecution(clone, ctx, error)) {
      return false;
    }
    ctx.outputExecs.push_back(std::move(clone));
  }
  return true;
}

} // namespace primec
