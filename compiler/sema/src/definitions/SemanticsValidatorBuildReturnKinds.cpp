#include "typecheck/TypeChecker.h"
#include "typecheck/NameResolver.h"

#include "ownership/SemanticsSendable.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "primec/support/CollectionHelperNames.h"

#include <algorithm>
#include <string>
#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

struct SourcePosition {
  int line = 0;
  int column = 0;
};

// Where the type an `unknown return type: <name> on <path>` message names is written: inside the type of the
// definition's return transform, at the unknown name when the type spells it on one line. Other messages, and a
// definition whose return type has no recorded position, get none, so they keep the definition's span.
SourcePosition unknownReturnTypePosition(const Definition &def, const std::string &message) {
  constexpr std::string_view prefix = "unknown return type: ";
  if (message.rfind(prefix, 0) != 0) {
    return {};
  }
  const std::size_t onPos = message.find(" on ", prefix.size());
  const std::string unknown = message.substr(
      prefix.size(), onPos == std::string::npos ? std::string::npos : onPos - prefix.size());
  for (const auto &transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    // `[return<T>]` from the source records where `T` starts; the return transform made from a surface type
    // transform (`[T] name()`) has the position of that type.
    SourcePosition position{transform.sourceLine, transform.sourceColumn};
    std::string text = transform.templateArgs.front();
    if (transform.templateArgDetails.size() == 1 &&
        transform.templateArgDetails.front().sourceLine > 0) {
      const TemplateArgument &arg = transform.templateArgDetails.front();
      position = SourcePosition{arg.sourceLine, arg.sourceColumn};
      text = arg.text;
    }
    if (position.line <= 0 || position.column <= 0) {
      return {};
    }
    const std::size_t offset = unknown.empty() ? std::string::npos : text.find(unknown);
    if (offset != std::string::npos && text.find('\n') == std::string::npos) {
      position.column += static_cast<int>(offset);
    }
    return position;
  }
  return {};
}

const StdlibSurfaceMetadata *
keyValueConstructorSurfaceMetadataForBuildReturnKinds() {
  return keyValueConstructorSurfaceMetadataLocal();
}

std::string keyValueCollectionMarkerPathForBuildReturnKinds() {
  const StdlibSurfaceMetadata *metadata =
      keyValueConstructorSurfaceMetadataForBuildReturnKinds();
  if (metadata != nullptr) {
    for (std::string_view alias : metadata->importAliasSpellings) {
      if (alias.empty()) {
        continue;
      }
      std::string rootedAlias(alias);
      if (rootedAlias.front() != '/') {
        rootedAlias.insert(rootedAlias.begin(), '/');
      }
      if (rootedAlias.find('/', 1) == std::string::npos) {
        return rootedAlias;
      }
    }
  }
  return std::string(1, '/') + std::string("map");
}

} // namespace

std::string TypeChecker::resolveStructReturnPathForBuild(const std::string &typeName,
                                                         const std::string &namespacePrefix) const {
  if (typeName.empty()) {
    return "";
  }

  auto normalizeCollectionPath = [](const std::string &baseName) -> std::string {
    if (baseName == "array" || baseName == "vector" || baseName == "string") {
      return "/" + baseName;
    }
    if (isKeyValueSurfaceTypeName(baseName)) {
      return keyValueCollectionMarkerPathForBuildReturnKinds();
    }
    return "";
  };

  std::string normalizedType = normalizeBindingTypeName(typeName);
  if (std::string collectionPath = normalizeCollectionPath(normalizedType); !collectionPath.empty()) {
    return collectionPath;
  }

  std::string collectionBase;
  std::string collectionArgs;
  if (splitTemplateTypeName(normalizedType, collectionBase, collectionArgs)) {
    std::vector<std::string> args;
    if (splitTopLevelTemplateArgs(collectionArgs, args)) {
      if (collectionBase == "array" && args.size() == 1) {
        return collection_helpers::kRootedArray;
      }
      if (collectionBase == "vector" && args.size() == 1) {
        return collection_helpers::kRootedVector;
      }
      if (isKeyValueSurfaceTypeName(collectionBase) && args.size() == 2) {
        return inference_.specializedExperimentalKeyValueStructReturnPath(args);
      }
    }
  }

  if (typeName.front() == '/') {
    return state_.structNames.count(typeName) > 0 ? typeName : "";
  }

  std::string current = namespacePrefix;
  while (true) {
    if (!current.empty()) {
      std::string direct = current + "/" + typeName;
      if (state_.structNames.count(direct) > 0) {
        return direct;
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

  auto importIt = nameResolver_.importAliases().find(typeName);
  if (importIt != nameResolver_.importAliases().end() &&
      state_.structNames.count(importIt->second) > 0) {
    return importIt->second;
  }

  const std::string suffix = "/" + typeName;
  std::string uniqueMatch;
  for (const auto &path : state_.structNames) {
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

bool TypeChecker::buildDefinitionReturnKinds(
    const std::unordered_set<std::string> &explicitStructs) {
  auto isLocalGeneratedStructReturn = [&](const Definition &def, const std::string &structPath) {
    if (structPath.empty() || state_.structNames.count(def.fullPath) > 0) {
      return false;
    }
    const std::string localPrefix = def.fullPath + "/";
    return structPath.rfind(localPrefix, 0) == 0;
  };
  for (const auto &def : state_.program.definitions) {
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    const bool channelInstance = def.instanceOfTemplate == "/std/sync/Channel";
    if ((def.instanceOfTemplate == "/std/sync/Mutex" || channelInstance) &&
        def.instanceTemplateArgs.size() == 1 && state_.structNames.count(def.fullPath) > 0) {
      // Every task that locks the mutex reaches the value, and what is sent on a channel is received by another
      // task, so the type is sendable. Checked here, ahead of
      // the return kinds: the helpers a Mutex instantiates have no return kind for some such types.
      // The element is spelled as the program wrote it, so an imported name resolves through its import.
      std::string element = def.instanceTemplateArgs.front();
      if (const auto aliasIt = nameResolver_.importAliases().find(element);
          aliasIt != nameResolver_.importAliases().end()) {
        element = aliasIt->second;
      }
      std::string violation =
          sendableViolation(element, def.namespacePrefix, borrowChecker_.sendableTypeLookup());
      if (!violation.empty()) {
        const std::string elementText = borrowChecker_.diagnosticTypeText(element);
        std::string message = std::string(channelInstance ? "Channel" : "Mutex") + " element " +
                              elementText + " is not sendable";
        if (violation.rfind("it is ", 0) != 0) {
          // The first step names the element again (`field `next` of Record`); the message already has.
          const std::string owner = " of " + elementText;
          const size_t ownerAt = violation.find(owner);
          const size_t firstStepEnd = std::min(violation.find(", "), violation.find(" is "));
          if (ownerAt != std::string::npos && ownerAt + owner.size() == firstStepEnd) {
            violation.erase(ownerAt, owner.size());
          }
          message += ": " + violation;
        }
        return diagnostics_.failDefinitionDiagnostic(def, std::move(message));
      }
    }
    if (state_.structNames.count(def.fullPath) > 0) {
      state_.returnStructs[def.fullPath] = def.fullPath;
      continue;
    }
    for (const auto &transform : def.transforms) {
      if (transform.name != "return" || transform.templateArgs.size() != 1) {
        continue;
      }
      const std::string structPath =
          resolveStructReturnPathForBuild(transform.templateArgs.front(), def.namespacePrefix);
      if (!structPath.empty()) {
        state_.returnStructs[def.fullPath] = structPath;
      } else if (const Definition *sumDef = nameResolver_.resolveSumDefinitionForTypeText(
                     transform.templateArgs.front(), def.namespacePrefix)) {
        state_.returnStructs[def.fullPath] = sumDef->fullPath;
      }
      break;
    }
  }

  std::vector<SemanticDiagnosticRecord> returnKindDiagnosticRecords;
  const bool collectReturnKindDiagnostics = diagnostics_.shouldCollectStructuredDiagnostics();
  for (const auto &def : state_.program.definitions) {
    SemanticDiagnostics::DefinitionContextScope definitionScope(diagnostics_, def);
    auto failReturnKindDiagnostic = [&](std::string message) -> bool {
      const SourcePosition at = unknownReturnTypePosition(def, message);
      return diagnostics_.failDefinitionDiagnosticAt(def, at.line, at.column, std::move(message));
    };
    auto addReturnKindDiagnostic = [&](const std::string &message) -> bool {
      if (!collectReturnKindDiagnostics) {
        return failReturnKindDiagnostic(message);
      }
      SemanticDiagnosticRecord record;
      record.message = message;
      SourcePosition at = unknownReturnTypePosition(def, message);
      if (at.line <= 0) {
        at = SourcePosition{def.sourceLine, def.sourceColumn};
      }
      if (at.line > 0 && at.column > 0) {
        record.primarySpan.line = at.line;
        record.primarySpan.column = at.column;
        record.primarySpan.endLine = at.line;
        record.primarySpan.endColumn = at.column;
        record.hasPrimarySpan = true;
      }
      SemanticDiagnosticRelatedSpan related;
      related.span.line = def.sourceLine;
      related.span.column = def.sourceColumn;
      related.span.endLine = def.sourceLine;
      related.span.endColumn = def.sourceColumn;
      related.label = "definition: " + def.fullPath;
      record.relatedSpans.push_back(std::move(related));
      diagnostics_.rememberFirstCollectedDiagnosticMessage(message);
      returnKindDiagnosticRecords.push_back(std::move(record));
      return true;
    };
    ReturnKind kind = ReturnKind::Void;
    bool isSumDefinition = false;
    for (const auto &transform : def.transforms) {
      if (transform.name == "sum") {
        isSumDefinition = true;
        break;
      }
    }
    if (isSumDefinition) {
      kind = ReturnKind::Void;
    } else if (explicitStructs.count(def.fullPath) > 0) {
      kind = ReturnKind::Array;
    } else {
      bool hasExplicitSumReturn = false;
      std::string returnKindError;
      for (const auto &transform : def.transforms) {
        if (transform.name != "return" || transform.templateArgs.size() != 1) {
          continue;
        }
        if (const std::string localStructPath =
                resolveStructReturnPathForBuild(transform.templateArgs.front(),
                                                def.namespacePrefix);
            isLocalGeneratedStructReturn(def, localStructPath)) {
          returnKindError = SemanticDiagnostics::formatLocalGeneratedStructEscapeDiagnostic(
              state_.program, localStructPath);
          break;
        }
        // A pointer or a reference to a sum, or its uninitialized storage, is an address like one to a struct
        // (`bufferAlloc<Maybe<String>>` returns `Pointer<Maybe<String>>`).
        std::string sumTypeText = transform.templateArgs.front();
        for (;;) {
          std::string wrapperBase;
          std::string wrapperArg;
          std::vector<std::string> wrapperArgs;
          if (!splitTemplateTypeName(
                  normalizeBindingTypeName(sumTypeText), wrapperBase, wrapperArg) ||
              !splitTopLevelTemplateArgs(wrapperArg, wrapperArgs) || wrapperArgs.size() != 1) {
            break;
          }
          wrapperBase = normalizeBindingTypeName(wrapperBase);
          if (wrapperBase != "Pointer" && wrapperBase != "Reference" &&
              wrapperBase != "uninitialized") {
            break;
          }
          sumTypeText = wrapperArgs.front();
        }
        hasExplicitSumReturn = nameResolver_.resolveSumDefinitionForTypeText(
                                   sumTypeText, def.namespacePrefix) != nullptr;
        break;
      }
      if (!hasExplicitSumReturn) {
        for (const auto &transform : def.transforms) {
          if (transform.name != "return" || transform.templateArgs.size() != 1) {
            continue;
          }
          std::string base;
          std::string arg;
          if (!splitTemplateTypeName(transform.templateArgs.front(), base, arg) || base != "soa") {
            break;
          }
          std::vector<std::string> args;
          if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
            break;
          }
          if (!isSoaVectorStructElementType(args.front(),
                                            def.namespacePrefix,
                                            state_.structNames,
                                            nameResolver_.importAliases())) {
            returnKindError = "soa return type requires struct element type on " + def.fullPath;
            break;
          }
          if (!inference_.validateSoaVectorElementFieldEnvelopes(args.front(),
                                                                 def.namespacePrefix)) {
            returnKindError = diagnostics_.error();
          }
          break;
        }
      }
      if (returnKindError.empty()) {
        kind = hasExplicitSumReturn ? ReturnKind::Array
                                    : getReturnKind(def,
                                                    state_.structNames,
                                                    nameResolver_.importAliases(),
                                                    returnKindError,
                                                    &state_.sumNames);
        if (kind == ReturnKind::Unknown && isLifecycleHelperName(def.fullPath) &&
            !def.returnExpr.has_value()) {
          kind = ReturnKind::Void;
        }
      }
      if (!returnKindError.empty()) {
        if (!addReturnKindDiagnostic(returnKindError)) {
          return false;
        }
        continue;
      }
    }
    state_.returnKinds[def.fullPath] = kind;
  }

  if (!diagnostics_.finalizeCollectedStructuredDiagnostics(returnKindDiagnosticRecords)) {
    return false;
  }
  return true;
}

}  // namespace primec::semantics
