#pragma once

#include <string>
#include <string_view>

#include "primec/ast/Ast.h"

namespace primec::semantics {

// Splits a printed `assign(key, "value"utf8)` argument of a transform such as `extern(symbol="name")`; returns false
// when the argument has another shape.
inline bool splitExternKeyValue(const std::string &text, std::string &key, std::string &value) {
  constexpr std::string_view Prefix = "assign(";
  if (text.size() < Prefix.size() + 1 || text.compare(0, Prefix.size(), Prefix) != 0 ||
      text.back() != ')') {
    return false;
  }
  const size_t comma = text.find(", ");
  if (comma == std::string::npos) {
    return false;
  }
  key = text.substr(Prefix.size(), comma - Prefix.size());
  std::string rest = text.substr(comma + 2, text.size() - comma - 3);
  if (rest.size() < 2 || rest.front() != '"') {
    return false;
  }
  const size_t close = rest.rfind('"');
  if (close == 0) {
    return false;
  }
  value = rest.substr(1, close - 1);
  const std::string_view suffix = std::string_view(rest).substr(close + 1);
  return suffix.empty() || suffix == "utf8" || suffix == "ascii";
}

// The transform of that name on the definition, or null.
inline const Transform *findExternTransform(const Definition &def, std::string_view name) {
  for (const auto &transform : def.transforms) {
    if (transform.name == name) {
      return &transform;
    }
  }
  return nullptr;
}

// True when the definition is a foreign declaration (carries `[extern]` and is not a namespace).
inline bool isExternDefinition(const Definition &def) {
  return findExternTransform(def, "extern") != nullptr &&
         findExternTransform(def, "namespace") == nullptr;
}

// The metadata of a foreign declaration: `symbol` (the function name when not given), `abi` ("c" when not given), the
// optional `lib` and `header` (a declaration in a `[namespace extern(...)]` has the namespace's already), and whether
// it is `[trusted]`. `isForeign` is false for any other definition.
struct ExternMetadata {
  bool isForeign = false;
  std::string symbol = {};
  std::string abi = {};
  std::string lib = {};
  std::string header = {};
  bool trusted = false;
  // `[thread_safe]`: the C function may run on several threads at once; `[main_thread_only]`: only on the thread that
  // started the run (the VM with task threads). Neither: calls from task threads take one lock (IrForeignThreading).
  bool threadSafe = false;
  bool mainThreadOnly = false;
};

inline ExternMetadata externMetadata(const Definition &def) {
  ExternMetadata metadata;
  if (!isExternDefinition(def)) {
    return metadata;
  }
  metadata.isForeign = true;
  metadata.symbol = def.name;
  metadata.abi = "c";
  metadata.trusted = findExternTransform(def, "trusted") != nullptr;
  metadata.threadSafe = findExternTransform(def, "thread_safe") != nullptr;
  metadata.mainThreadOnly = findExternTransform(def, "main_thread_only") != nullptr;
  for (const auto &argument : findExternTransform(def, "extern")->arguments) {
    std::string key;
    std::string value;
    if (!splitExternKeyValue(argument, key, value)) {
      continue;
    }
    if (key == "symbol") {
      metadata.symbol = value;
    } else if (key == "abi") {
      metadata.abi = value;
    } else if (key == "lib") {
      metadata.lib = value;
    } else if (key == "header") {
      metadata.header = value;
    }
  }
  return metadata;
}

} // namespace primec::semantics
