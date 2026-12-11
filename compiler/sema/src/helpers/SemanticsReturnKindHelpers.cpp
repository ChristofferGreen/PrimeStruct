#include "helpers/SemanticsHelpers.h"

#include <algorithm>
#include <cctype>
#include <functional>

namespace primec::semantics {

ReturnKind getReturnKind(const Definition &def,
                         const std::unordered_set<std::string> &structNames,
                         const std::unordered_map<std::string, std::string> &importAliases,
                         std::string &error,
                         const std::unordered_set<std::string> *sumNames) {
  auto containsUninitializedType = [](const std::string &text) -> bool {
    auto trim = [](const std::string &value) -> std::string {
      size_t start = 0;
      while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start])) != 0) {
        ++start;
      }
      size_t end = value.size();
      while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
        --end;
      }
      return value.substr(start, end - start);
    };
    std::function<bool(const std::string &)> contains;
    contains = [&](const std::string &value) -> bool {
      std::string trimmed = trim(value);
      if (trimmed.empty()) {
        return false;
      }
      if (!trimmed.empty() && trimmed[0] == '/') {
        trimmed.erase(0, 1);
      }
      std::string base;
      std::string arg;
      if (splitTemplateTypeName(trimmed, base, arg)) {
        base = trim(base);
        if (!base.empty() && base[0] == '/') {
          base.erase(0, 1);
        }
        if (base == "uninitialized") {
          return true;
        }
        std::vector<std::string> args;
        if (splitTopLevelTemplateArgs(arg, args)) {
          for (const auto &entry : args) {
            if (contains(entry)) {
              return true;
            }
          }
        }
        return false;
      }
      return trimmed == "uninitialized";
    };
    return contains(text);
  };
  ReturnKind kind = ReturnKind::Unknown;
  bool sawReturn = false;
  for (const auto &transform : def.transforms) {
    if (transform.name != "return") {
      continue;
    }
    if (transform.templateArgs.size() != 1) {
      error = "return transform requires a type on " + def.fullPath;
      return ReturnKind::Unknown;
    }
    const std::string &typeName = transform.templateArgs.front();
    if (containsUninitializedType(typeName)) {
      auto extractTopLevelUninitializedReturnTarget =
          [&](const std::string &typeText, std::string &innerTypeOut) -> bool {
        std::string base;
        std::string argText;
        if (!splitTemplateTypeName(typeText, base, argText)) {
          return false;
        }
        if (normalizeBindingTypeName(base) != "uninitialized") {
          return false;
        }
        innerTypeOut = argText;
        return !innerTypeOut.empty();
      };
      std::string returnBase;
      std::string returnArgText;
      std::string wrappedTargetType;
      const bool allowWrappedUninitializedReturn =
          splitTemplateTypeName(typeName, returnBase, returnArgText) &&
          (normalizeBindingTypeName(returnBase) == "Pointer" ||
           normalizeBindingTypeName(returnBase) == "Reference") &&
          extractTopLevelUninitializedReturnTarget(returnArgText, wrappedTargetType) &&
          !containsUninitializedType(wrappedTargetType);
      if (!allowWrappedUninitializedReturn) {
        error = "uninitialized storage is not allowed as return type on " + def.fullPath;
        return ReturnKind::Unknown;
      }
    }
    if (typeName == "auto") {
      if (sawReturn) {
        if (kind == ReturnKind::Unknown) {
          error = "duplicate return transform on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        error = "conflicting return types on " + def.fullPath;
        return ReturnKind::Unknown;
      }
      sawReturn = true;
      kind = ReturnKind::Unknown;
      continue;
    }
    std::function<bool(const std::string &)> isAllowedCollectionTypeArg =
        [&](const std::string &typeArg) -> bool {
      const std::string normalizedArg = normalizeBindingTypeName(typeArg);
      if (isPrimitiveBindingTypeName(normalizedArg)) {
        return true;
      }
      for (const auto &templateArg : def.templateArgs) {
        if (templateArg == normalizedArg) {
          return true;
        }
      }
      if (!resolveStructTypePath(normalizedArg, def.namespacePrefix, structNames).empty()) {
        return true;
      }
      auto importIt = importAliases.find(normalizedArg);
      if (importIt != importAliases.end() && structNames.count(importIt->second) > 0) {
        return true;
      }
      std::string base;
      std::string arg;
      if (!splitTemplateTypeName(normalizedArg, base, arg)) {
        return false;
      }
      base = normalizeBindingTypeName(base);
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(arg, args)) {
        return false;
      }
      if (base == "array" || base == "vector" || base == "soa" ||
          base == "Buffer" || base == "Reference" || base == "Pointer" ||
          base == "uninitialized" || base == "Task") {
        return args.size() == 1 && isAllowedCollectionTypeArg(args.front());
      }
      if (isKeyValueSurfaceTypeName(base)) {
        return args.size() == 2 &&
               validateBuiltinComparableKeyType(args.front(), &def.templateArgs, error) &&
               isAllowedCollectionTypeArg(args.back());
      }
      return false;
    };
    // The first plain name inside `typeArg` that is neither a builtin type, a template parameter nor a struct, so
    // a missing import or a typo is named. Empty when every plain name resolves (the element is then disallowed
    // for another reason and keeps the generic message).
    std::function<std::string(const std::string &)> findUnknownTypeName =
        [&](const std::string &typeArg) -> std::string {
      const std::string normalizedArg = normalizeBindingTypeName(typeArg);
      std::string base;
      std::string arg;
      if (!splitTemplateTypeName(normalizedArg, base, arg)) {
        if (isPrimitiveBindingTypeName(normalizedArg) ||
            returnKindForTypeName(normalizedArg) != ReturnKind::Unknown ||
            std::find(def.templateArgs.begin(), def.templateArgs.end(), normalizedArg) !=
                def.templateArgs.end() ||
            !resolveStructTypePath(normalizedArg, def.namespacePrefix, structNames).empty()) {
          return "";
        }
        auto importIt = importAliases.find(normalizedArg);
        if (importIt != importAliases.end() && structNames.count(importIt->second) > 0) {
          return "";
        }
        if (sumNames != nullptr &&
            (!resolveStructTypePath(normalizedArg, def.namespacePrefix, *sumNames).empty() ||
             (importIt != importAliases.end() && sumNames->count(importIt->second) > 0))) {
          return "";
        }
        return normalizedArg;
      }
      std::vector<std::string> args;
      if (!splitTopLevelTemplateArgs(arg, args)) {
        return "";
      }
      for (const std::string &nested : args) {
        const std::string unknown = findUnknownTypeName(nested);
        if (!unknown.empty()) {
          return unknown;
        }
      }
      return "";
    };
    auto unsupportedElementError = [&](const std::vector<std::string> &elementArgs) -> std::string {
      for (const std::string &element : elementArgs) {
        const std::string unknown = findUnknownTypeName(element);
        if (!unknown.empty()) {
          return "unknown return type: " + unknown + " on " + def.fullPath;
        }
      }
      return "unsupported return type on " + def.fullPath;
    };
    std::function<ReturnKind(const std::string &)> resolveReturnTypeKind =
        [&](const std::string &candidateType) -> ReturnKind {
      const std::string normalizedType = normalizeBindingTypeName(candidateType);
      if (normalizedType == "never") {
        // Diverging functions produce no value; validated like void returns.
        // Divergence itself is tracked via definitionHasNeverReturn(...).
        return ReturnKind::Void;
      }
      ReturnKind resolvedKind = returnKindForTypeName(normalizedType);
      if (resolvedKind == ReturnKind::Array && sumNames != nullptr) {
        // `returnKindForTypeName` accepts any element of `vector`, `array`, `soa` and `Buffer`; name an element
        // that is not a type.
        std::string collectionBase;
        std::string collectionArg;
        std::vector<std::string> collectionArgs;
        if (splitTemplateTypeName(normalizedType, collectionBase, collectionArg) &&
            splitTopLevelTemplateArgs(collectionArg, collectionArgs) &&
            collectionArgs.size() == 1) {
          collectionBase = normalizeBindingTypeName(collectionBase);
          if (collectionBase == "vector" || collectionBase == "array" || collectionBase == "soa" ||
              collectionBase == "Buffer") {
            const std::string unknown = findUnknownTypeName(collectionArgs.front());
            if (!unknown.empty()) {
              error = "unknown return type: " + unknown + " on " + def.fullPath;
              return ReturnKind::Unknown;
            }
          }
        }
      }
      if (resolvedKind != ReturnKind::Unknown) {
        return resolvedKind;
      }
      std::string base;
      std::string arg;
      if (splitTemplateTypeName(normalizedType, base, arg) && normalizeBindingTypeName(base) == "uninitialized") {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          error = "uninitialized return type requires exactly one template argument on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        return resolveReturnTypeKind(args.front());
      }
      if (splitTemplateTypeName(normalizedType, base, arg) && (base == "Reference" || base == "Pointer")) {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          error = base + " return type requires exactly one template argument on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        return resolveReturnTypeKind(args.front());
      }
      if (splitTemplateTypeName(normalizedType, base, arg) && normalizeBindingTypeName(base) == "Task") {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          error = "Task return type requires exactly one template argument on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        if (!isAllowedCollectionTypeArg(args.front())) {
          error = unsupportedElementError(args);
          return ReturnKind::Unknown;
        }
        return ReturnKind::Array;
      }
      if (splitTemplateTypeName(normalizedType, base, arg) && base == "vector") {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          error = "vector return type requires exactly one template argument on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        if (!isAllowedCollectionTypeArg(args.front())) {
          error = unsupportedElementError(args);
          return ReturnKind::Unknown;
        }
        return ReturnKind::Array;
      }
      if (splitTemplateTypeName(normalizedType, base, arg) && normalizeBindingTypeName(base) == "map") {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 2) {
          error = "map return type requires exactly two template arguments on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        if (!validateBuiltinComparableKeyType(args.front(), &def.templateArgs, error)) {
          return ReturnKind::Unknown;
        }
        if (!isAllowedCollectionTypeArg(args.front()) || !isAllowedCollectionTypeArg(args.back())) {
          error = unsupportedElementError(args);
          return ReturnKind::Unknown;
        }
        return ReturnKind::Array;
      }
      if (splitTemplateTypeName(normalizedType, base, arg) && base == "soa") {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          error = "soa return type requires exactly one template argument on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        if (!isSoaVectorStructElementType(args.front(), def.namespacePrefix, structNames, importAliases)) {
          error = "soa return type requires struct element type on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        return ReturnKind::Array;
      }
      if (normalizedType == "array") {
        error = "array return type requires exactly one template argument on " + def.fullPath;
        return ReturnKind::Unknown;
      }
      if (normalizedType == "soa") {
        error = "soa return type requires exactly one template argument on " + def.fullPath;
        return ReturnKind::Unknown;
      }
      if (splitTemplateTypeName(normalizedType, base, arg) && base == "array") {
        std::vector<std::string> args;
        if (!splitTopLevelTemplateArgs(arg, args) || args.size() != 1) {
          error = "array return type requires exactly one template argument on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        const std::string elem = normalizeBindingTypeName(args.front());
        if (!isPrimitiveBindingTypeName(elem)) {
          error = "unsupported return type on " + def.fullPath;
          return ReturnKind::Unknown;
        }
        return ReturnKind::Array;
      }
      std::string resolvedType = resolveStructTypePath(normalizedType, def.namespacePrefix, structNames);
      if (resolvedType.empty()) {
        auto importIt = importAliases.find(normalizedType);
        if (importIt != importAliases.end() && structNames.count(importIt->second) > 0) {
          resolvedType = importIt->second;
        }
      }
      if (resolvedType.empty()) {
        // A plain name that is neither a builtin type nor a struct: name it, so a missing import is findable
        // (the binding check says the same for a parameter). A templated spelling keeps the generic message.
        if (normalizedType.find('<') == std::string::npos) {
          error = "unknown return type: " + normalizedType + " on " + def.fullPath;
        } else {
          error = "unsupported return type on " + def.fullPath;
        }
        return ReturnKind::Unknown;
      }
      return ReturnKind::Array;
    };
    ReturnKind nextKind = resolveReturnTypeKind(typeName);
    if (nextKind == ReturnKind::Unknown && error.empty()) {
      error = "unsupported return type on " + def.fullPath;
      return ReturnKind::Unknown;
    }
    if (sawReturn) {
      if (nextKind == kind) {
        error = "duplicate return transform on " + def.fullPath;
        return ReturnKind::Unknown;
      }
      error = "conflicting return types on " + def.fullPath;
      return ReturnKind::Unknown;
    }
    sawReturn = true;
    kind = nextKind;
  }
  return kind;
}

bool definitionHasNeverReturn(const Definition &def) {
  for (const auto &transform : def.transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        normalizeBindingTypeName(transform.templateArgs.front()) == "never") {
      return true;
    }
  }
  return false;
}

} // namespace primec::semantics
