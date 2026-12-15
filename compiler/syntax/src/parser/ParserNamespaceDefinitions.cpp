#include "ParserNamespaceDefinitions.h"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace primec::parser {

bool isNamespaceDefinition(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "namespace") {
      return true;
    }
  }
  return false;
}

bool isExternNamespaceDefinition(const Definition &def) {
  if (!isNamespaceDefinition(def)) {
    return false;
  }
  for (const auto &transform : def.transforms) {
    if (transform.name == "extern") {
      return true;
    }
  }
  return false;
}

void inheritExternNamespaces(std::vector<Definition> &definitions) {
  std::unordered_map<std::string, const Transform *> externByNamespace;
  for (const auto &def : definitions) {
    if (!isExternNamespaceDefinition(def)) {
      continue;
    }
    for (const auto &transform : def.transforms) {
      if (transform.name == "extern") {
        externByNamespace.emplace(def.fullPath, &transform);
        break;
      }
    }
  }
  if (externByNamespace.empty()) {
    return;
  }
  auto keyOf = [](const std::string &argument) {
    constexpr size_t Prefix = 7; // "assign("
    const size_t comma = argument.find(',');
    return argument.size() > Prefix && comma != std::string::npos
               ? argument.substr(Prefix, comma - Prefix)
               : argument;
  };
  for (auto &def : definitions) {
    if (isNamespaceDefinition(def) || def.name.empty()) {
      continue;
    }
    const size_t slash = def.fullPath.find_last_of('/');
    if (slash == std::string::npos) {
      continue;
    }
    const auto found = externByNamespace.find(def.fullPath.substr(0, slash));
    if (found == externByNamespace.end()) {
      continue;
    }
    Transform *own = nullptr;
    for (auto &transform : def.transforms) {
      if (transform.name == "extern") {
        own = &transform;
        break;
      }
    }
    const bool hasReturn =
        std::any_of(def.transforms.begin(), def.transforms.end(), [](const Transform &transform) {
          return transform.name == "return";
        });
    if (own == nullptr) {
      if (!hasReturn || !def.statements.empty() || def.returnExpr.has_value() || def.isNested) {
        continue;
      }
      Transform inherited;
      inherited.name = "extern";
      inherited.phase = TransformPhase::Semantic;
      inherited.sourceLine = def.sourceLine;
      inherited.sourceColumn = def.sourceColumn;
      def.transforms.push_back(std::move(inherited));
      own = &def.transforms.back();
    }
    for (const auto &argument : found->second->arguments) {
      const std::string key = keyOf(argument);
      const bool present = std::any_of(own->arguments.begin(),
                                       own->arguments.end(),
                                       [&](const std::string &mine) { return keyOf(mine) == key; });
      if (!present) {
        own->arguments.push_back(argument);
      }
    }
    addExternDefaults(def);
  }
}

// A foreign declaration is `[unsafe_api]` and `[effects(ffi)]` unless it is narrowed: `[trusted]` makes it callable
// from safe code, an `[effects(...)]` list or `[pure]` replaces `ffi`.
void addExternDefaults(Definition &def) {
  bool hasExtern = false;
  bool hasTrusted = false;
  bool hasUnsafe = false;
  bool hasEffects = false;
  for (const auto &transform : def.transforms) {
    hasExtern = hasExtern || transform.name == "extern";
    hasTrusted = hasTrusted || transform.name == "trusted";
    hasUnsafe = hasUnsafe || transform.name == "unsafe_api" || transform.name == "unsafe";
    hasEffects = hasEffects || transform.name == "effects" || transform.name == "pure";
  }
  if (!hasExtern || isNamespaceDefinition(def)) {
    return;
  }
  const int line = def.transforms.empty() ? 0 : def.transforms.front().sourceLine;
  const int column = def.transforms.empty() ? 0 : def.transforms.front().sourceColumn;
  auto add = [&](const std::string &name, std::vector<std::string> arguments) {
    Transform transform;
    transform.name = name;
    transform.arguments = std::move(arguments);
    transform.phase = TransformPhase::Semantic;
    transform.sourceLine = line;
    transform.sourceColumn = column;
    def.transforms.push_back(std::move(transform));
  };
  if (!hasEffects) {
    add("effects", {"ffi"});
  }
  if (!hasTrusted && !hasUnsafe) {
    add("unsafe_api", {});
  }
}

std::string namespaceDefinitionShapeError(const Definition &def) {
  if (!isNamespaceDefinition(def)) {
    return {};
  }
  for (const auto &transform : def.transforms) {
    if (transform.name == "return") {
      return "namespace definition cannot have a return transform: " + def.fullPath;
    }
  }
  if (!def.templateArgs.empty()) {
    return "namespace definition cannot have a template list: " + def.fullPath;
  }
  if (!def.parameters.empty()) {
    return "namespace definition cannot have parameters: " + def.fullPath;
  }
  if (!def.statements.empty()) {
    return "namespace definition body can only hold definitions: " + def.fullPath;
  }
  return {};
}

bool foldNamespaceDefinitions(std::vector<Definition> &definitions, NamespaceDefinitionError &error) {
  std::unordered_set<std::string> otherPaths;
  bool hasNamespace = false;
  for (const auto &def : definitions) {
    if (isNamespaceDefinition(def)) {
      hasNamespace = true;
    } else {
      otherPaths.insert(def.fullPath);
    }
  }
  if (!hasNamespace) {
    return true;
  }
  // Members of a namespace are plain definitions of the path, never helpers of an enclosing type.
  std::unordered_set<std::string> namespacePaths;
  for (const auto &def : definitions) {
    if (isNamespaceDefinition(def)) {
      namespacePaths.insert(def.fullPath);
    }
  }
  for (auto &def : definitions) {
    if (!def.isNested) {
      continue;
    }
    const size_t slash = def.fullPath.find_last_of('/');
    if (slash != std::string::npos && namespacePaths.count(def.fullPath.substr(0, slash)) != 0) {
      def.isNested = false;
    }
  }
  std::unordered_map<std::string, size_t> firstByPath;
  std::vector<Definition> out;
  out.reserve(definitions.size());
  for (auto &def : definitions) {
    if (!isNamespaceDefinition(def)) {
      out.push_back(std::move(def));
      continue;
    }
    if (otherPaths.count(def.fullPath) != 0) {
      if (def.transforms.size() != 1) {
        error = {"namespace definition shares its path with another definition, so its transform list must be "
                 "'namespace' alone: " + def.fullPath,
                 def.sourceLine, def.sourceColumn};
        return false;
      }
      continue;
    }
    auto found = firstByPath.find(def.fullPath);
    if (found == firstByPath.end()) {
      firstByPath.emplace(def.fullPath, out.size());
      out.push_back(std::move(def));
      continue;
    }
    Definition &first = out[found->second];
    for (auto &transform : def.transforms) {
      if (transform.name == "namespace") {
        continue;
      }
      first.transforms.push_back(std::move(transform));
    }
  }
  definitions = std::move(out);
  return true;
}

} // namespace primec::parser
