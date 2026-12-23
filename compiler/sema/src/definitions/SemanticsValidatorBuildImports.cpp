#include "typecheck/NameResolver.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"

#include "primec/support/StdlibSurfaceRegistry.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <unordered_set>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::semantics {
namespace {

int stdlibSurfaceImportAliasPriority(const StdlibSurfaceMetadata &metadata) {
  switch (metadata.shape) {
  case StdlibSurfaceShape::ConstructorFamily:
    return 30;
  case StdlibSurfaceShape::ErrorFamily:
    return 20;
  case StdlibSurfaceShape::HelperFamily:
    return 10;
  }
  return 0;
}

bool stdlibSurfaceMatchesImportAliasPath(const StdlibSurfaceMetadata &metadata,
                                         const std::string_view importPath) {
  return metadata.canonicalPath == importPath ||
         std::find(metadata.importAliasSpellings.begin(),
                   metadata.importAliasSpellings.end(),
                   importPath) != metadata.importAliasSpellings.end();
}

bool stdlibSurfaceMatchesWildcardRoot(const StdlibSurfaceMetadata &metadata,
                                      const std::string_view importRoot) {
  return metadata.canonicalImportRoot == importRoot || metadata.canonicalPath == importRoot ||
         std::find(metadata.importAliasSpellings.begin(),
                   metadata.importAliasSpellings.end(),
                   importRoot) != metadata.importAliasSpellings.end();
}

const StdlibSurfaceMetadata *
findStdlibSurfaceImportAliasMetadata(const std::string_view importPath) {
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
}

std::string resolveStdlibSurfaceImportAliasTarget(const std::string_view importPath) {
  const StdlibSurfaceMetadata *metadata = findStdlibSurfaceImportAliasMetadata(importPath);
  if (metadata == nullptr) {
    return std::string(importPath);
  }
  return std::string(metadata->canonicalPath);
}

bool isCanonicalSoaVectorHelperAliasName(std::string_view aliasName) {
  return aliasName == "count" || aliasName == "get" || aliasName == "ref" ||
         aliasName == collection_helpers::kCountRef || aliasName == collection_helpers::kGetRef ||
         aliasName == collection_helpers::kRefRef || aliasName == "reserve" ||
         aliasName == "push" || collection_helpers::isToAosHelperName(aliasName);
}

std::string genericTypeFamilyNameForInternalName(std::string_view name) {
  const size_t arityMarker = name.find("__arity");
  if (arityMarker == std::string_view::npos || arityMarker == 0) {
    return {};
  }
  size_t cursor = arityMarker + std::string_view("__arity").size();
  const size_t firstDigit = cursor;
  while (cursor < name.size() && std::isdigit(static_cast<unsigned char>(name[cursor]))) {
    ++cursor;
  }
  if (cursor == firstDigit) {
    return {};
  }
  if (cursor == name.size()) {
    return std::string(name.substr(0, arityMarker));
  }
  if (cursor + 3 >= name.size() || name.compare(cursor, 3, "__t") != 0) {
    return {};
  }
  cursor += 3;
  const size_t firstHexDigit = cursor;
  while (cursor < name.size() && std::isxdigit(static_cast<unsigned char>(name[cursor]))) {
    ++cursor;
  }
  if (cursor != name.size() || cursor == firstHexDigit) {
    return {};
  }
  return std::string(name.substr(0, arityMarker));
}

const StdlibSurfaceMetadata *
findStdlibSurfaceWildcardAliasMetadata(const std::string_view importRoot,
                                       const std::string_view aliasName) {
  const StdlibSurfaceMetadata *bestMatch = nullptr;
  int bestPriority = -1;
  for (const StdlibSurfaceMetadata &metadata : stdlibSurfaceRegistry()) {
    if (!stdlibSurfaceMatchesWildcardRoot(metadata, importRoot)) {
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
}

} // namespace

namespace {

// True when `text` names `name` as an unqualified identifier: not part of a longer identifier and not the last
// segment of a slash path.
bool mentionsUnqualifiedName(const std::string &text, const std::string &name) {
  size_t pos = 0;
  while ((pos = text.find(name, pos)) != std::string::npos) {
    const size_t end = pos + name.size();
    const bool startOk = pos == 0 || !(std::isalnum(static_cast<unsigned char>(text[pos - 1])) ||
                                       text[pos - 1] == '_' || text[pos - 1] == '/');
    const bool endOk = end >= text.size() ||
                       !(std::isalnum(static_cast<unsigned char>(text[end])) || text[end] == '_');
    if (startOk && endOk) {
      return true;
    }
    pos = end;
  }
  return false;
}

bool transformsMentionName(const std::vector<Transform> &transforms, const std::string &name) {
  for (const Transform &transform : transforms) {
    if (mentionsUnqualifiedName(transform.name, name)) {
      return true;
    }
    for (const std::string &arg : transform.templateArgs) {
      if (mentionsUnqualifiedName(arg, name)) {
        return true;
      }
    }
  }
  return false;
}

bool exprMentionsName(const Expr &expr, const std::string &name) {
  if ((expr.kind() == Expr::Kind::Name || expr.kind() == Expr::Kind::Call) && !expr.isFieldAccess &&
      !expr.isMethodCall && expr.name() == name) {
    return true;
  }
  if (transformsMentionName(expr.transforms(), name)) {
    return true;
  }
  for (const std::string &arg : expr.templateArgs()) {
    if (mentionsUnqualifiedName(arg, name)) {
      return true;
    }
  }
  for (const Expr &arg : expr.args()) {
    if (exprMentionsName(arg, name)) {
      return true;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (exprMentionsName(arg, name)) {
      return true;
    }
  }
  return false;
}

} // namespace

bool NameResolver::reportAmbiguousImportUses(
    const std::function<bool(const std::string &, const Definition *)> &addDiagnostic) {
  std::vector<std::string> names;
  for (const auto &entry : ambiguousImportAliases_) {
    names.push_back(entry.first);
  }
  std::sort(names.begin(), names.end());
  for (const std::string &name : names) {
    const std::vector<std::string> &paths = ambiguousImportAliases_.at(name);
    for (const Definition &def : state_.program.definitions) {
      // A definition inside one of the exporting modules, or one that defines the name next to itself, resolves
      // the bare name locally.
      if (state_.defMap.count(def.namespacePrefix + "/" + name) > 0 ||
          std::any_of(paths.begin(), paths.end(), [&](const std::string &path) {
            return path.compare(0, path.find_last_of('/'), def.namespacePrefix) == 0;
          })) {
        continue;
      }
      bool mentioned = transformsMentionName(def.transforms, name);
      for (const Expr &param : def.parameters) {
        mentioned = mentioned || exprMentionsName(param, name);
      }
      for (const Expr &stmt : def.statements) {
        mentioned = mentioned || exprMentionsName(stmt, name);
      }
      if (def.returnExpr.has_value()) {
        mentioned = mentioned || exprMentionsName(*def.returnExpr, name);
      }
      if (!mentioned) {
        continue;
      }
      std::string message = "import creates name conflict: " + name + " is exported by ";
      for (size_t i = 0; i < paths.size(); ++i) {
        message += (i == 0 ? "" : (i + 1 == paths.size() ? " and " : ", ")) + paths[i];
      }
      message += "; write the full path";
      if (!addDiagnostic(message, &def)) {
        return false;
      }
      break;
    }
  }
  return true;
}

bool NameResolver::buildImportAliases() {
  directImportAliases_.clear();
  transitiveImportAliases_.clear();
  importAliases_.clear();
  ambiguousImportAliases_.clear();
  std::vector<SemanticDiagnosticRecord> importDiagnosticRecords;
  const bool collectImportDiagnostics = diagnostics_.shouldCollectStructuredDiagnostics();
  auto failImportDiagnostic = [&](std::string message,
                                  const Definition *relatedDef = nullptr) -> bool {
    return diagnostics_.failInContext(nullptr, relatedDef, std::move(message));
  };

  auto addImportDiagnostic = [&](const std::string &message,
                                 const Definition *relatedDef = nullptr) {
    if (!collectImportDiagnostics) {
      return failImportDiagnostic(message, relatedDef);
    }
    SemanticDiagnosticRecord record;
    record.message = message;
    if (relatedDef != nullptr && relatedDef->sourceLine > 0 && relatedDef->sourceColumn > 0) {
      SemanticDiagnosticRelatedSpan related;
      related.span.line = relatedDef->sourceLine;
      related.span.column = relatedDef->sourceColumn;
      related.span.endLine = relatedDef->sourceLine;
      related.span.endColumn = relatedDef->sourceColumn;
      related.label = "definition: " + relatedDef->fullPath;
      record.relatedSpans.push_back(std::move(related));
    }
    diagnostics_.rememberFirstCollectedDiagnosticMessage(message);
    importDiagnosticRecords.push_back(std::move(record));
    // Collect mode: keep scanning the remaining imports. Every call site
    // already skips past the offending import (continue/break) after a
    // recorded diagnostic, and the records are published together by
    // finalizeCollectedStructuredDiagnostics() at the end. Returning false
    // here aborted the loop on the first record and dropped the whole
    // record list.
    return true;
  };

  const auto isGeneratedTemplateSpecializationName = [](const std::string &name) {
    const size_t marker = name.rfind("__t");
    if (marker == std::string::npos || marker + 3 >= name.size()) {
      return false;
    }
    for (size_t i = marker + 3; i < name.size(); ++i) {
      if (!std::isxdigit(static_cast<unsigned char>(name[i]))) {
        return false;
      }
    }
    return true;
  };

  auto hasCoveringStdlibWildcardImport = [&](const std::string &importPath) {
    if (importPath.rfind("/std/", 0) != 0) {
      return false;
    }
    std::string targetPrefix = importPath;
    if (targetPrefix.size() >= 2 && targetPrefix.compare(targetPrefix.size() - 2, 2, "/*") == 0) {
      targetPrefix.erase(targetPrefix.size() - 2);
    }
    const auto &allImportPaths = state_.validationPlan->imports.directImportPaths;
    for (const auto &otherImport : allImportPaths) {
      if (otherImport == importPath || otherImport.rfind("/std/", 0) != 0) {
        continue;
      }
      std::string otherPrefix = otherImport;
      if (otherPrefix.size() >= 2 && otherPrefix.compare(otherPrefix.size() - 2, 2, "/*") == 0) {
        otherPrefix.erase(otherPrefix.size() - 2);
      } else if (otherPrefix.find('/', 1) != std::string::npos) {
        continue;
      }
      if (targetPrefix == otherPrefix) {
        return true;
      }
      if (targetPrefix.size() > otherPrefix.size() && targetPrefix.rfind(otherPrefix, 0) == 0 &&
          targetPrefix[otherPrefix.size()] == '/') {
        return true;
      }
    }
    return false;
  };

  auto registerStdlibSurfaceWildcardAliases =
      [&](const std::string &prefix, std::unordered_map<std::string, std::string> &targetAliases) {
        bool sawAlias = false;
        for (const StdlibSurfaceMetadata &metadata : stdlibSurfaceRegistry()) {
          if (!stdlibSurfaceMatchesWildcardRoot(metadata, prefix)) {
            continue;
          }
          if (metadata.canonicalImportRoot == prefix) {
            for (const std::string_view spelling : metadata.importAliasSpellings) {
              if (spelling.empty() || spelling.front() == '/') {
                continue;
              }
              const StdlibSurfaceMetadata *preferred =
                  findStdlibSurfaceWildcardAliasMetadata(prefix, spelling);
              if (preferred != &metadata) {
                continue;
              }
              const std::string aliasName(spelling);
              const std::string aliasPath(preferred->canonicalPath);
              targetAliases[aliasName] = aliasPath;
              importAliases_[aliasName] = aliasPath;
              sawAlias = true;
            }
            continue;
          }
          sawAlias = true;
        }
        return sawAlias;
      };
  auto registerCanonicalSoaVectorWildcardAliases =
      [&](const std::string &prefix, std::unordered_map<std::string, std::string> &targetAliases) {
        if (prefix != collection_paths::moduleRoot(collection_paths::kSoaFolder)) {
          return false;
        }
        bool sawAlias = false;
        const std::string soaTypePath = collection_paths::memberPath(
            collection_paths::kSoaFolder, collection_paths::kSoaVectorTypeName);
        const std::string soaTypeName(collection_paths::kSoaVectorTypeName);
        const std::string soaTypePrefix = soaTypePath + "__";
        auto defIt = state_.defMap.find(soaTypePath);
        if (defIt == state_.defMap.end() || defIt->second == nullptr) {
          for (const auto &[path, defPtr] : state_.defMap) {
            if (defPtr != nullptr && path.rfind(soaTypePrefix, 0) == 0) {
              defIt = state_.defMap.find(path);
              break;
            }
          }
        }
        if (defIt != state_.defMap.end() && defIt->second != nullptr) {
          targetAliases[soaTypeName] = soaTypePath;
          importAliases_[soaTypeName] = soaTypePath;
          sawAlias = true;
        }
        static const std::array<std::string_view, 10> kHelpers = {"count",
                                                                  "get",
                                                                  "ref",
                                                                  collection_helpers::kCountRef,
                                                                  collection_helpers::kGetRef,
                                                                  collection_helpers::kRefRef,
                                                                  "reserve",
                                                                  "push",
                                                                  collection_helpers::kToAos,
                                                                  collection_helpers::kToAosRef};
        for ([[maybe_unused]] const std::string_view helperName : kHelpers) {
          sawAlias = true;
        }
        return sawAlias;
      };
  auto registerInternalVectorWildcardAliases =
      [&](const std::string &prefix, std::unordered_map<std::string, std::string> &targetAliases) {
        if (prefix != collection_paths::moduleRoot(collection_paths::kVectorFolder)) {
          return false;
        }
        const std::string vectorPath = canonicalVectorTypeIdentityPrefix() + "Vector";
        auto defIt = state_.defMap.find(vectorPath);
        if (defIt == state_.defMap.end() || defIt->second == nullptr ||
            state_.publicDefinitions.count(vectorPath) == 0) {
          return false;
        }
        targetAliases["Vector"] = vectorPath;
        importAliases_["Vector"] = vectorPath;
        return true;
      };
  auto shouldPublishMergedImportAlias = [&](std::string_view aliasName,
                                            std::string_view targetPath) {
    return !(targetPath.rfind(collection_helpers::kCanonicalSoaPrefix, 0) == 0 &&
             isCanonicalSoaVectorHelperAliasName(aliasName));
  };
  auto isMetadataBackedWildcardAliasDefinition = [&](const std::string &prefix,
                                                     const std::string &aliasName,
                                                     const std::string &existingAliasPath,
                                                     const std::string &candidatePath) {
    const StdlibSurfaceMetadata *preferred =
        findStdlibSurfaceWildcardAliasMetadata(prefix, aliasName);
    return preferred != nullptr && existingAliasPath == preferred->canonicalPath &&
           stdlibSurfaceMatchesImportAliasPath(*preferred, candidatePath);
  };

  // Two imported modules that export the same bare name are not an
  // error at the import; the name is dropped from the alias maps and an
  // unqualified use of it is reported (after the imports are processed).
  auto markAmbiguous =
      [&](const std::string &name, const std::string &first, const std::string &second) {
        auto &paths = ambiguousImportAliases_[name];
        for (const std::string &candidate : {first, second}) {
          if (std::find(paths.begin(), paths.end(), candidate) == paths.end()) {
            paths.push_back(candidate);
          }
        }
        std::sort(paths.begin(), paths.end());
        directImportAliases_.erase(name);
        importAliases_.erase(name);
      };
  auto noteIfAmbiguous = [&](const std::string &name, const std::string &path) {
    auto it = ambiguousImportAliases_.find(name);
    if (it == ambiguousImportAliases_.end()) {
      return false;
    }
    if (std::find(it->second.begin(), it->second.end(), path) == it->second.end()) {
      it->second.push_back(path);
      std::sort(it->second.begin(), it->second.end());
    }
    return true;
  };

  const auto &importPaths = state_.validationPlan->imports.directImportPaths;
  for (const auto &importPath : importPaths) {
    if (isDirectCollectionVectorImportPath(importPath)) {
      if (!addImportDiagnostic(directCollectionVectorImportDiagnostic())) {
        return false;
      }
      continue;
    }
    if (isDirectExperimentalMapImportPath(importPath)) {
      if (!addImportDiagnostic(directExperimentalMapImportDiagnostic())) {
        return false;
      }
      continue;
    }
    if (isDirectRemovedSoaCompatibilityImportPath(importPath)) {
      if (!addImportDiagnostic(directRemovedSoaCompatibilityImportDiagnostic())) {
        return false;
      }
      continue;
    }
    if (importPath == "/std/math") {
      if (!addImportDiagnostic(
              "import /std/math is not supported; use import /std/math/* or /std/math/<name>")) {
        return false;
      }
      continue;
    }
    if (importPath.empty() || importPath[0] != '/') {
      if (!addImportDiagnostic("import path must be a slash path")) {
        return false;
      }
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
      const bool sawStdlibSurfaceWildcardAliases =
          registerStdlibSurfaceWildcardAliases(prefix, directImportAliases_);
      bool sawCanonicalSoaVectorWildcardAliases =
          registerCanonicalSoaVectorWildcardAliases(prefix, directImportAliases_);
      bool sawInternalVectorWildcardAliases =
          registerInternalVectorWildcardAliases(prefix, directImportAliases_);
      const std::string scopedPrefix = prefix + "/";
      bool sawImmediateDefinition = sawStdlibSurfaceWildcardAliases ||
                                    sawCanonicalSoaVectorWildcardAliases ||
                                    sawInternalVectorWildcardAliases;
      bool importError = false;
      std::vector<std::string> matchingPaths;
      matchingPaths.reserve(state_.defMap.size());
      for (const auto &[path, defPtr] : state_.defMap) {
        if (defPtr == nullptr || path.rfind(scopedPrefix, 0) != 0) {
          continue;
        }
        matchingPaths.push_back(path);
      }
      std::sort(matchingPaths.begin(), matchingPaths.end());
      for (const auto &path : matchingPaths) {
        auto defIt = state_.defMap.find(path);
        if (defIt == state_.defMap.end() || defIt->second == nullptr) {
          continue;
        }
        SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, *defIt->second);
        const std::string remainder = path.substr(scopedPrefix.size());
        if (remainder.empty() || remainder.find('/') != std::string::npos) {
          continue;
        }
        if (state_.publicDefinitions.count(path) == 0) {
          continue;
        }
        sawImmediateDefinition = true;
        if (isGeneratedTemplateSpecializationName(remainder)) {
          const std::string familyName = genericTypeFamilyNameForInternalName(remainder);
          if (!familyName.empty()) {
            importAliases_.emplace(familyName, scopedPrefix + familyName);
          }
          continue;
        }
        if (const std::string familyName = genericTypeFamilyNameForInternalName(remainder);
            !familyName.empty()) {
          importAliases_.emplace(familyName, scopedPrefix + familyName);
          continue;
        }
        if (isRootBuiltinName(remainder)) {
          if (!addImportDiagnostic("import creates name conflict: " + remainder, defIt->second)) {
            return false;
          }
          importError = true;
          break;
        }
        if (allowMathBareName(remainder) && isMathBuiltinName(remainder)) {
          if (!addImportDiagnostic("import creates name conflict: " + remainder, defIt->second)) {
            return false;
          }
          importError = true;
          break;
        }
        const std::string rootPath = "/" + remainder;
        auto rootIt = state_.defMap.find(rootPath);
        if (rootIt != state_.defMap.end()) {
          if (!addImportDiagnostic("import creates name conflict: " + remainder, rootIt->second)) {
            return false;
          }
          importError = true;
          break;
        }
        if (noteIfAmbiguous(remainder, path)) {
          continue;
        }
        auto [it, inserted] = directImportAliases_.emplace(remainder, path);
        if (!inserted && it->second != path) {
          if (isMetadataBackedWildcardAliasDefinition(prefix, remainder, it->second, path)) {
            continue;
          }
          markAmbiguous(remainder, it->second, path);
          continue;
        }
        if (shouldPublishMergedImportAlias(remainder, path)) {
          importAliases_.emplace(remainder, path);
        }
      }
      if (importError) {
        continue;
      }
      // A module of templates only has no definition left when nothing instantiated them; importing it is still valid.
      if (!sawImmediateDefinition) {
        const auto templateIt = std::lower_bound(state_.program.templateDefinitionPaths.begin(),
                                                 state_.program.templateDefinitionPaths.end(),
                                                 scopedPrefix);
        if (templateIt != state_.program.templateDefinitionPaths.end() &&
            templateIt->rfind(scopedPrefix, 0) == 0) {
          sawImmediateDefinition = true;
        }
      }
      if (!sawImmediateDefinition && prefix != "/std/math") {
        if (hasCoveringStdlibWildcardImport(importPath)) {
          continue;
        }
        // TODO-5229: a lazy-managed stdlib module (see
        // lazyStdlibModuleKeys_) producing zero spliced definitions is not
        // necessarily an error - default whole-file splice never
        // distinguishes "genuinely unused" from "used" for a wildcard
        // import (it always includes the whole module either way), so an
        // unused-but-valid wildcard import of a real module is never an
        // error there. Treat it the same way here instead of hard-failing
        // just because the closure scan's syntactic matches (if any)
        // didn't survive - e.g. a source-level name that collides with an
        // unrelated compiler builtin of the same spelling.
        if (state_.lazyStdlibModuleKeys != nullptr &&
            state_.lazyStdlibModuleKeys->count(prefix) > 0) {
          continue;
        }
        // Report the canonical wildcard spelling: `import /foo` is
        // shorthand for `import /foo/*`. The parser normalizes it that way
        // in program.imports, but program.sourceImports (preferred here
        // when present) keeps the bare token text.
        if (!addImportDiagnostic("unknown import path: " + prefix + "/*")) {
          return false;
        }
        continue;
      }
      continue;
    }
    bool isMathBuiltinImport = false;
    if (importPath.rfind("/std/math/", 0) == 0 && importPath.size() > 10) {
      std::string name = importPath.substr(10);
      if (name.find('/') == std::string::npos && name != "*" && isMathBuiltinName(name)) {
        isMathBuiltinImport = true;
      }
    }
    const std::string aliasTargetPath = resolveStdlibSurfaceImportAliasTarget(importPath);
    if (findStdlibSurfaceImportAliasMetadata(importPath) != nullptr &&
        state_.defMap.find(aliasTargetPath) == state_.defMap.end()) {
      const std::string aliasName = importPath.substr(importPath.find_last_of('/') + 1);
      auto [it, inserted] = directImportAliases_.emplace(aliasName, aliasTargetPath);
      if (!inserted && it->second != aliasTargetPath) {
        if (!addImportDiagnostic("import creates name conflict: " + aliasName)) {
          return false;
        }
      }
      if (shouldPublishMergedImportAlias(aliasName, aliasTargetPath)) {
        importAliases_.emplace(aliasName, aliasTargetPath);
      }
      continue;
    }
    auto defIt = state_.defMap.find(aliasTargetPath);
    if (defIt == state_.defMap.end()) {
      if (!isMathBuiltinImport) {
        if (!addImportDiagnostic("unknown import path: " + importPath)) {
          return false;
        }
      }
      continue;
    }
    if (state_.publicDefinitions.count(aliasTargetPath) == 0) {
      if (!addImportDiagnostic("import path refers to private definition: " + importPath,
                               defIt->second)) {
        return false;
      }
      continue;
    }
    const std::string remainder = importPath.substr(importPath.find_last_of('/') + 1);
    if (remainder.empty()) {
      continue;
    }
    if (isRootBuiltinName(remainder)) {
      if (!addImportDiagnostic("import creates name conflict: " + remainder, defIt->second)) {
        return false;
      }
      continue;
    }
    if (allowMathBareName(remainder) && isMathBuiltinName(remainder)) {
      if (!addImportDiagnostic("import creates name conflict: " + remainder, defIt->second)) {
        return false;
      }
      continue;
    }
    const std::string rootPath = "/" + remainder;
    auto rootIt = state_.defMap.find(rootPath);
    if (rootIt != state_.defMap.end()) {
      if (!addImportDiagnostic("import creates name conflict: " + remainder, rootIt->second)) {
        return false;
      }
      continue;
    }
    if (noteIfAmbiguous(remainder, aliasTargetPath)) {
      continue;
    }
    auto [it, inserted] = directImportAliases_.emplace(remainder, aliasTargetPath);
    if (!inserted && it->second != aliasTargetPath) {
      markAmbiguous(remainder, it->second, aliasTargetPath);
      continue;
    }
    if (shouldPublishMergedImportAlias(remainder, aliasTargetPath)) {
      importAliases_.emplace(remainder, aliasTargetPath);
    }
  }

  if (state_.validationPlan->imports.hasSourceImports) {
    auto registerTransitiveImportAlias = [&](const std::string &importPath) {
      if (importPath.empty() || importPath[0] != '/') {
        return;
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
        registerStdlibSurfaceWildcardAliases(prefix, transitiveImportAliases_);
        registerCanonicalSoaVectorWildcardAliases(prefix, transitiveImportAliases_);
        // Register the collection type alias, then fall through to the
        // member scan so transitive collection module imports expose their
        // helper names exactly like every other module.
        registerInternalVectorWildcardAliases(prefix, transitiveImportAliases_);
        const std::string scopedPrefix = prefix + "/";
        std::vector<std::string> matchingPaths;
        matchingPaths.reserve(state_.defMap.size());
        for (const auto &[path, defPtr] : state_.defMap) {
          if (defPtr == nullptr || path.rfind(scopedPrefix, 0) != 0) {
            continue;
          }
          matchingPaths.push_back(path);
        }
        std::sort(matchingPaths.begin(), matchingPaths.end());
        for (const auto &path : matchingPaths) {
          auto defIt = state_.defMap.find(path);
          if (defIt == state_.defMap.end() || defIt->second == nullptr ||
              state_.publicDefinitions.count(path) == 0) {
            continue;
          }
          const std::string remainder = path.substr(scopedPrefix.size());
          if (remainder.empty() || remainder.find('/') != std::string::npos ||
              isRootBuiltinName(remainder) ||
              (allowMathBareName(remainder) && isMathBuiltinName(remainder))) {
            continue;
          }
          if (isGeneratedTemplateSpecializationName(remainder)) {
            const std::string familyName = genericTypeFamilyNameForInternalName(remainder);
            if (!familyName.empty()) {
              importAliases_.emplace(familyName, scopedPrefix + familyName);
            }
            continue;
          }
          if (const std::string familyName = genericTypeFamilyNameForInternalName(remainder);
              !familyName.empty()) {
            importAliases_.emplace(familyName, scopedPrefix + familyName);
            continue;
          }
          const std::string rootPath = "/" + remainder;
          if (state_.defMap.find(rootPath) != state_.defMap.end()) {
            continue;
          }
          if (ambiguousImportAliases_.count(remainder) > 0) {
            continue;
          }
          transitiveImportAliases_.emplace(remainder, path);
          if (shouldPublishMergedImportAlias(remainder, path)) {
            importAliases_.emplace(remainder, path);
          }
        }
        return;
      }
      const std::string aliasTargetPath = resolveStdlibSurfaceImportAliasTarget(importPath);
      if (findStdlibSurfaceImportAliasMetadata(importPath) != nullptr &&
          state_.defMap.find(aliasTargetPath) == state_.defMap.end()) {
        const std::string remainder = importPath.substr(importPath.find_last_of('/') + 1);
        if (!remainder.empty()) {
          const std::string rootPath = "/" + remainder;
          if (state_.defMap.find(rootPath) == state_.defMap.end()) {
            transitiveImportAliases_.emplace(remainder, aliasTargetPath);
            if (shouldPublishMergedImportAlias(remainder, aliasTargetPath)) {
              importAliases_.emplace(remainder, aliasTargetPath);
            }
          }
        }
        return;
      }
      auto defIt = state_.defMap.find(aliasTargetPath);
      if (defIt == state_.defMap.end() || state_.publicDefinitions.count(aliasTargetPath) == 0) {
        return;
      }
      const std::string remainder = importPath.substr(importPath.find_last_of('/') + 1);
      if (remainder.empty() || isRootBuiltinName(remainder) ||
          (allowMathBareName(remainder) && isMathBuiltinName(remainder))) {
        return;
      }
      const std::string rootPath = "/" + remainder;
      if (state_.defMap.find(rootPath) != state_.defMap.end()) {
        return;
      }
      if (ambiguousImportAliases_.count(remainder) > 0) {
        return;
      }
      transitiveImportAliases_.emplace(remainder, aliasTargetPath);
      if (shouldPublishMergedImportAlias(remainder, aliasTargetPath)) {
        importAliases_.emplace(remainder, aliasTargetPath);
      }
    };
    for (const auto &importPath : state_.validationPlan->imports.transitiveImportPaths) {
      registerTransitiveImportAlias(importPath);
    }
  }

  if (!ambiguousImportAliases_.empty() && !reportAmbiguousImportUses(addImportDiagnostic)) {
    return false;
  }

  if (!diagnostics_.finalizeCollectedStructuredDiagnostics(importDiagnosticRecords)) {
    return false;
  }
  return true;
}

bool NameResolver::allowMathBareName(const std::string &name) const {
  if (name.empty() || name.find('/') != std::string::npos) {
    return false;
  }
  if (!state_.currentValidationState.context.definitionPath.empty()) {
    if (state_.currentValidationState.context.definitionPath == "/std/math" ||
        state_.currentValidationState.context.definitionPath.rfind("/std/math/", 0) == 0) {
      return true;
    }
    if (state_.currentValidationState.context.definitionPath.rfind("/std/", 0) == 0) {
      for (const auto &importPath : state_.validationPlan->imports.programImportPaths) {
        if (importPath == "/std/math/*") {
          return true;
        }
        if (importPath.rfind("/std/math/", 0) == 0 && importPath.size() > 10) {
          const std::string importedName = importPath.substr(10);
          if (!importedName.empty() && importedName.find('/') == std::string::npos) {
            return true;
          }
        }
      }
    }
  }
  return hasAnyMathImport();
}

bool NameResolver::hasAnyMathImport() const {
  return mathImportAll_ || !mathImports_.empty();
}

} // namespace primec::semantics
