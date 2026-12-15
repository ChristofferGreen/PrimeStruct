#include "definitions/SemanticsExternDeclarations.h"

#include <cctype>
#include <string_view>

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

} // namespace

bool isExternDefinition(const Definition &def) {
  return findTransform(def, "extern") != nullptr;
}

std::string externDeclarationProblem(const Definition &def, bool isFreeFunction) {
  const Transform *external = findTransform(def, "extern");
  if (external == nullptr) {
    return "";
  }
  if (!external->templateArgs.empty()) {
    return "extern takes named arguments, as in extern(symbol=\"name\", abi=\"c\")";
  }
  bool sawSymbol = false;
  bool sawAbi = false;
  for (const auto &argument : external->arguments) {
    std::string key;
    std::string value;
    if (!splitKeyValue(argument, key, value)) {
      return "extern arguments must be symbol=\"name\" or abi=\"c\"";
    }
    if (key == "symbol") {
      if (sawSymbol) {
        return "extern symbol given twice";
      }
      sawSymbol = true;
      if (!isCIdentifier(value)) {
        return "extern symbol must be a C identifier";
      }
    } else if (key == "abi") {
      if (sawAbi) {
        return "extern abi given twice";
      }
      sawAbi = true;
      if (value != "c" && value != "cpp") {
        return "extern abi must be \"c\" or \"cpp\"";
      }
    } else {
      return "extern has unknown argument " + key + " (expected symbol or abi)";
    }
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

} // namespace primec::semantics
