#include "definitions/SemanticsExternDeclarations.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

const Transform *findTransform(const Definition &def, std::string_view name) {
  for (const auto &transform : def.transforms) {
    if (transform.name == name) {
      return &transform;
    }
  }
  return nullptr;
}

// Splits a printed `assign(key, "value"utf8)` argument; returns false when it has another shape.
bool splitKeyValue(const std::string &text, std::string &key, std::string &value) {
  constexpr std::string_view Prefix = "assign(";
  if (text.compare(0, Prefix.size(), Prefix) != 0 || text.back() != ')') {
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

bool isCIdentifier(const std::string &text) {
  if (text.empty() || std::isdigit(static_cast<unsigned char>(text.front())) != 0) {
    return false;
  }
  for (const char c : text) {
    if (std::isalnum(static_cast<unsigned char>(c)) == 0 && c != '_') {
      return false;
    }
  }
  return true;
}

// Checks the named arguments of an `extern(...)` list. A declaration may name symbol, abi, lib and header; the
// namespace form has no symbol.
std::string externArgumentsProblem(const Transform &external, bool allowSymbol) {
  if (!external.templateArgs.empty()) {
    return "extern takes named arguments, as in extern(symbol=\"name\", abi=\"c\")";
  }
  std::vector<std::string> seen;
  for (const auto &argument : external.arguments) {
    std::string key;
    std::string value;
    if (!splitKeyValue(argument, key, value)) {
      return "extern arguments must be named strings, as in abi=\"c\"";
    }
    if (std::find(seen.begin(), seen.end(), key) != seen.end()) {
      return "extern " + key + " given twice";
    }
    seen.push_back(key);
    if (key == "symbol" && allowSymbol) {
      if (!isCIdentifier(value)) {
        return "extern symbol must be a C identifier";
      }
    } else if (key == "abi") {
      if (value != "c" && value != "cpp") {
        return "extern abi must be \"c\" or \"cpp\"";
      }
    } else if (key == "lib" || key == "header") {
      if (value.empty() || value.find_first_of("\n\r\"") != std::string::npos) {
        return "extern " + key + " must be a plain non-empty string";
      }
    } else {
      return "extern has unknown argument " + key +
             (allowSymbol ? " (expected symbol, abi, lib or header)"
                          : " (expected abi, lib or header)");
    }
  }
  return "";
}

} // namespace

bool isExternDefinition(const Definition &def) {
  return findTransform(def, "extern") != nullptr && findTransform(def, "namespace") == nullptr;
}

std::string externDeclarationProblem(const Definition &def, bool isFreeFunction) {
  const Transform *external = findTransform(def, "extern");
  if (external == nullptr || findTransform(def, "namespace") != nullptr) {
    return "";
  }
  const std::string keyProblem = externArgumentsProblem(*external, true);
  if (!keyProblem.empty()) {
    return keyProblem;
  }
  if (findTransform(def, "host") != nullptr) {
    return "extern declaration cannot also be host";
  }
  if (!def.templateArgs.empty()) {
    return "extern declaration cannot be generic";
  }
  if (findTransform(def, "return") == nullptr) {
    return "extern declaration requires an explicit return type";
  }
  if (!isFreeFunction) {
    return "extern declaration must be a free function";
  }
  if (!def.statements.empty() || def.returnExpr.has_value()) {
    return "extern declaration must have an empty body";
  }
  if (findTransform(def, "pure") != nullptr && findTransform(def, "trusted") == nullptr) {
    return "extern declaration cannot be pure without trusted";
  }
  return "";
}

ExternMetadata externMetadata(const Definition &def) {
  ExternMetadata metadata;
  if (!isExternDefinition(def)) {
    return metadata;
  }
  metadata.isForeign = true;
  metadata.symbol = def.name;
  metadata.abi = "c";
  metadata.trusted = findTransform(def, "trusted") != nullptr;
  for (const auto &argument : findTransform(def, "extern")->arguments) {
    std::string key;
    std::string value;
    if (!splitKeyValue(argument, key, value)) {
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

std::string externNamespaceHeader(const Definition &ns) {
  const Transform *external = findTransform(ns, "extern");
  if (external == nullptr || findTransform(ns, "namespace") == nullptr) {
    return "";
  }
  for (const auto &argument : external->arguments) {
    std::string key;
    std::string value;
    if (splitKeyValue(argument, key, value) && key == "header") {
      return value;
    }
  }
  return "";
}

std::string externNamespaceProblem(const Definition &def) {
  const Transform *external = findTransform(def, "extern");
  if (external == nullptr || findTransform(def, "namespace") == nullptr) {
    return "";
  }
  return externArgumentsProblem(*external, false);
}

} // namespace primec::semantics
