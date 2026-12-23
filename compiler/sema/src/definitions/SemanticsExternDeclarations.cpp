#include "definitions/SemanticsExternDeclarations.h"

#include <algorithm>
#include <cctype>
#include <string_view>
#include <vector>

namespace primec::semantics {
namespace {

const Transform *findTransform(const Definition &def, std::string_view name) {
  return findExternTransform(def, name);
}

bool splitKeyValue(const std::string &text, std::string &key, std::string &value) {
  return splitExternKeyValue(text, key, value);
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
  // The symbol of a C++ declaration is the call expression (`ns::f`, `new ns::T($0)`, `static_cast<ns::T *>($0)->m($1)`).
  bool cppAbi = false;
  for (const auto &argument : external.arguments) {
    std::string probeKey;
    std::string probeValue;
    if (splitKeyValue(argument, probeKey, probeValue) && probeKey == "abi" && probeValue == "cpp") {
      cppAbi = true;
    }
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
      if (cppAbi) {
        if (value.empty() || value.find_first_of("\n\r\"") != std::string::npos) {
          return "extern symbol of a C++ declaration must be a non-empty C++ expression without "
                 "quotes or line breaks";
        }
      } else if (!isCIdentifier(value)) {
        return "extern symbol must be a C identifier";
      }
    } else if (key == "abi") {
      if (value != "c" && value != "cpp") {
        return "extern abi must be \"c\" or \"cpp\"";
      }
    } else if (key == "std") {
      static const char *const standards[] = {"c++11", "c++14", "c++17", "c++20", "c++23"};
      if (std::find(std::begin(standards), std::end(standards), value) == std::end(standards)) {
        return "extern std must be one of c++11, c++14, c++17, c++20, c++23";
      }
    } else if (key == "lib" || key == "header") {
      if (value.empty() || value.find_first_of("\n\r\"") != std::string::npos) {
        return "extern " + key + " must be a plain non-empty string";
      }
    } else if (allowSymbol && (key == "cpp_inline_size" || key == "cpp_inline_align")) {
      if (value.empty() || value.find_first_not_of("0123456789") != std::string::npos) {
        return "extern " + key + " must be a positive integer string";
      }
    } else {
      return "extern has unknown argument " + key +
             (allowSymbol ? " (expected symbol, abi, lib, header or std)"
                          : " (expected abi, lib, header or std)");
    }
  }
  return "";
}

} // namespace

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
  if (!def.templateArgs.empty() && externMetadata(def).symbol.rfind("__ps_", 0) != 0) {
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
  if (findTransform(def, "thread_safe") != nullptr &&
      findTransform(def, "main_thread_only") != nullptr) {
    return "extern declaration cannot be both thread_safe and main_thread_only";
  }
  if (findTransform(def, "pure") != nullptr && findTransform(def, "trusted") == nullptr) {
    return "extern declaration cannot be pure without trusted";
  }
  return "";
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
