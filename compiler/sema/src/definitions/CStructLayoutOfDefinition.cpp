#include "definitions/CStructLayoutOfDefinition.h"

#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace primec::semantics {
namespace {

constexpr int MaxNestingDepth = 32;

const Transform *findTransform(const std::vector<Transform> &transforms, std::string_view name) {
  for (const auto &transform : transforms) {
    if (transform.name == name) {
      return &transform;
    }
  }
  return nullptr;
}

size_t countTransforms(const std::vector<Transform> &transforms, std::string_view name) {
  size_t count = 0;
  for (const auto &transform : transforms) {
    count += transform.name == name ? 1 : 0;
  }
  return count;
}

// The argument of `align(n)`: a positive integer, with or without an `i32` suffix.
std::optional<uint32_t> parseAlignArgument(const std::string &text) {
  std::string digits = text;
  if (digits.size() > 3 && digits.compare(digits.size() - 3, 3, "i32") == 0) {
    digits.resize(digits.size() - 3);
  }
  if (digits.empty() || digits.size() > 9) {
    return std::nullopt;
  }
  uint64_t value = 0;
  for (const char c : digits) {
    if (std::isdigit(static_cast<unsigned char>(c)) == 0) {
      return std::nullopt;
    }
    value = value * 10 + static_cast<uint64_t>(c - '0');
  }
  if (value == 0) {
    return std::nullopt;
  }
  return static_cast<uint32_t>(value);
}

bool isBindingAuxName(const std::string &name) {
  return name == "mut" || name == "public" || name == "private" || name == "static" || name == "ctor_only" ||
         name == "copy" || name == "move" || name == "restrict" || name == "align_bytes" || name == "align_kbytes";
}

bool isSkippedField(const Expr &field) {
  for (const auto &transform : field.transforms()) {
    if (transform.name == "static" || transform.name == "ctor_only") {
      return true;
    }
  }
  return false;
}

std::optional<CScalar> scalarOf(const std::string &typeName) {
  if (typeName == "i8") {
    return CScalar::I8;
  }
  if (typeName == "u8") {
    return CScalar::U8;
  }
  if (typeName == "i16") {
    return CScalar::I16;
  }
  if (typeName == "u16") {
    return CScalar::U16;
  }
  if (typeName == "i32" || typeName == "int") {
    return CScalar::I32;
  }
  if (typeName == "u32") {
    return CScalar::U32;
  }
  if (typeName == "i64") {
    return CScalar::I64;
  }
  if (typeName == "u64") {
    return CScalar::U64;
  }
  if (typeName == "f32") {
    return CScalar::F32;
  }
  if (typeName == "f64") {
    return CScalar::F64;
  }
  if (typeName == "bool") {
    return CScalar::Bool;
  }
  return std::nullopt;
}

bool isRawPointerName(const std::string &typeName) {
  return typeName == "RawPointer" || typeName == "/std/ffi/RawPointer";
}

bool layoutOf(const Definition &def,
              const CStructLookup &lookup,
              int depth,
              CDefinitionLayout &out,
              std::string &error) {
  if (depth > MaxNestingDepth) {
    error = "layout(c) struct nests too deeply";
    return false;
  }
  CStructLayoutOptions options;
  options.packed = findTransform(def.transforms, "packed") != nullptr;
  if (const Transform *align = findTransform(def.transforms, "align")) {
    const auto value = align->arguments.size() == 1 ? parseAlignArgument(align->arguments.front()) : std::nullopt;
    if (!value.has_value()) {
      error = "align requires a positive integer argument";
      return false;
    }
    options.alignBytes = *value;
  }
  std::vector<CLayoutField> fields;
  out.fieldNames.clear();
  for (const auto &stmt : def.statements) {
    if (!stmt.isBinding || isSkippedField(stmt)) {
      continue;
    }
    const Transform *type = nullptr;
    for (const auto &transform : stmt.transforms()) {
      if (!isBindingAuxName(transform.name)) {
        type = &transform;
        break;
      }
    }
    if (type == nullptr) {
      error = "layout(c) field " + stmt.name() + " needs an explicit C-ABI type";
      return false;
    }
    std::string typeText = type->name;
    if (!type->templateArgs.empty()) {
      typeText += "<" + type->templateArgs.front() + ">";
    }
    CLayoutField field;
    if (const auto scalar = scalarOf(type->name); scalar.has_value() && type->templateArgs.empty()) {
      field = cScalarField(stmt.name(), *scalar);
    } else if (isRawPointerName(type->name) && type->templateArgs.size() == 1) {
      field = cScalarField(stmt.name(), CScalar::Pointer);
    } else {
      const Definition *nested = type->templateArgs.empty() ? lookup(type->name, def.fullPath) : nullptr;
      if (nested == nullptr || !isCLayoutStruct(*nested)) {
        error = "layout(c) struct field of type " + typeText + " is not a C-ABI type (" + stmt.name() + ")";
        return false;
      }
      CDefinitionLayout inner;
      if (!layoutOf(*nested, lookup, depth + 1, inner, error)) {
        return false;
      }
      field = cNestedField(stmt.name(), inner.layout);
    }
    out.fieldNames.push_back(stmt.name());
    fields.push_back(std::move(field));
  }
  return computeCStructLayout(fields, options, out.layout, error);
}

} // namespace

bool hasCLayoutTransforms(const Definition &def) {
  return findTransform(def.transforms, "layout") != nullptr || findTransform(def.transforms, "packed") != nullptr ||
         findTransform(def.transforms, "align") != nullptr;
}

bool isCLayoutStruct(const Definition &def) {
  const Transform *layout = findTransform(def.transforms, "layout");
  return layout != nullptr && layout->arguments.size() == 1 && layout->arguments.front() == "c";
}

std::string cLayoutDeclarationProblem(const Definition &def) {
  if (!hasCLayoutTransforms(def)) {
    return "";
  }
  for (const char *name : {"layout", "packed", "align"}) {
    if (countTransforms(def.transforms, name) > 1) {
      return std::string("duplicate ") + name + " transform";
    }
  }
  if (const Transform *layout = findTransform(def.transforms, "layout")) {
    if (layout->arguments.size() != 1 || layout->arguments.front() != "c" || !layout->templateArgs.empty()) {
      return "layout takes c, as in layout(c)";
    }
  } else {
    return findTransform(def.transforms, "packed") != nullptr ? "packed requires layout(c)"
                                                               : "align requires layout(c)";
  }
  if (const Transform *packed = findTransform(def.transforms, "packed");
      packed != nullptr && (!packed->arguments.empty() || !packed->templateArgs.empty())) {
    return "packed takes no arguments";
  }
  if (const Transform *align = findTransform(def.transforms, "align")) {
    const auto value = align->arguments.size() == 1 ? parseAlignArgument(align->arguments.front()) : std::nullopt;
    if (!value.has_value()) {
      return "align requires a positive integer argument";
    }
    if ((*value & (*value - 1)) != 0) {
      return "align(" + std::to_string(*value) + ") must be a power of two";
    }
  }
  if (!def.parameters.empty() || findTransform(def.transforms, "return") != nullptr) {
    return "layout(c) must mark a struct";
  }
  return "";
}

CStructLookup programCStructLookup(const std::vector<Definition> &definitions) {
  auto byPath = std::make_shared<std::unordered_map<std::string, const Definition *>>();
  for (const auto &def : definitions) {
    byPath->emplace(def.fullPath, &def);
  }
  return [byPath](const std::string &typeName, const std::string &from) -> const Definition * {
    if (!typeName.empty() && typeName.front() == '/') {
      const auto found = byPath->find(typeName);
      return found == byPath->end() ? nullptr : found->second;
    }
    // `from` is the path of the struct that holds the field: look in its namespace, then each enclosing one.
    std::string scope = from;
    while (true) {
      const size_t slash = scope.find_last_of('/');
      scope = slash == std::string::npos ? std::string() : scope.substr(0, slash);
      const auto found = byPath->find(scope + "/" + typeName);
      if (found != byPath->end()) {
        return found->second;
      }
      if (scope.empty()) {
        return nullptr;
      }
    }
  };
}

bool computeDefinitionCLayout(const Definition &def,
                              const CStructLookup &lookup,
                              CDefinitionLayout &out,
                              std::string &error) {
  return layoutOf(def, lookup, 0, out, error);
}

} // namespace primec::semantics
