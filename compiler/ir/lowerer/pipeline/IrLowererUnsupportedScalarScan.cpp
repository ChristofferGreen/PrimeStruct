#include "pipeline/IrLowererUnsupportedScalarScan.h"

#include <cctype>
#include <string_view>

namespace primec::ir_lowerer {

namespace {

bool isUnsupportedScalarName(std::string_view name) {
  return name == "i8" || name == "i16" || name == "u16" || name == "u32";
}

bool mentionsUnsupportedScalar(std::string_view text) {
  // A type text such as `i16` or `Pointer<u32>`: look at each identifier in it.
  size_t i = 0;
  while (i < text.size()) {
    const auto isIdent = [](char c) {
      return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
    };
    if (!isIdent(text[i])) {
      ++i;
      continue;
    }
    size_t j = i;
    while (j < text.size() && isIdent(text[j])) {
      ++j;
    }
    if (isUnsupportedScalarName(text.substr(i, j - i))) {
      return true;
    }
    i = j;
  }
  return false;
}

// The builtins a fixed-width scalar operand or result may meet: they only move, compare, print or convert the slot.
bool isSlotMovingBuiltin(std::string_view name) {
  if (!name.empty() && name.front() == '/') {
    name.remove_prefix(1);
  }
  static constexpr std::string_view allowed[] = {
      "convert",    "assign",        "equal",    "not_equal",  "less_than",   "greater_than",
      "less_equal", "greater_equal", "print",    "print_line", "print_error", "print_line_error",
      "plus",       "minus",         "multiply", "divide",     "mod",         "negate",
      "increment",  "decrement",     "bit_and",  "bit_or",     "bit_xor",     "bit_not",
      "shl",        "shr",           "array",    "at",         "at_unsafe",   "dereference",
      "location",   "count"};
  for (const std::string_view &entry : allowed) {
    if (name == entry) {
      return true;
    }
  }
  return false;
}

// `array<T>`, `Pointer<T>` and `Reference<T>` of one narrow scalar: the elements and targets are stored in slots like
// the locals of that type, so loading and storing them needs nothing beyond what a local needs.
bool isSlotContainerOfNarrowScalar(std::string_view text) {
  for (const std::string_view head :
       {std::string_view("array<"), std::string_view("Pointer<"), std::string_view("Reference<")}) {
    if (text.size() > head.size() + 1 && text.substr(0, head.size()) == head &&
        text.back() == '>') {
      const std::string_view inner = text.substr(head.size(), text.size() - head.size() - 1);
      return isUnsupportedScalarName(inner);
    }
  }
  return false;
}

std::optional<std::string> scanHirModule(const HirModule &module) {
  const auto typeTextOf = [&](TypeId typeId) {
    return typeId == InvalidTypeId ? std::string()
                                   : std::string(module.types.canonicalText(typeId));
  };
  const auto isNarrowScalarType = [&](TypeId typeId) {
    return isUnsupportedScalarName(typeTextOf(typeId));
  };
  for (const HirExpr &expr : module.exprs) {
    const std::string text = typeTextOf(expr.typeId);
    const bool exact = isUnsupportedScalarName(text);
    if (!exact && mentionsUnsupportedScalar(text) && !isSlotContainerOfNarrowScalar(text)) {
      return text;
    }
    if (const auto *builtin = std::get_if<HirBuiltinCallExpr>(&expr.payload)) {
      bool narrowArg = false;
      for (const HirExprId argId : builtin->args) {
        if (argId != InvalidHirExprId && argId <= module.exprs.size() &&
            isNarrowScalarType(module.exprs[argId - 1].typeId)) {
          narrowArg = true;
        }
      }
      bool narrowTypeArg = false;
      for (const TypeId typeId : builtin->explicitTypeArgs) {
        narrowTypeArg = narrowTypeArg || mentionsUnsupportedScalar(typeTextOf(typeId));
      }
      const std::string name(module.symbols.resolve(builtin->builtinNameId));
      if ((exact || narrowArg || narrowTypeArg) && !isSlotMovingBuiltin(name)) {
        return text.empty() ? name : text;
      }
      continue;
    }
    if (exact && (std::holds_alternative<HirLambdaExpr>(expr.payload) ||
                  std::holds_alternative<HirMatchExpr>(expr.payload) ||
                  std::holds_alternative<HirPickExpr>(expr.payload))) {
      return text;
    }
  }
  return std::nullopt;
}

} // namespace

std::optional<std::string> findUnsupportedFixedWidthScalar(const HirModule &hirModule) {
  return scanHirModule(hirModule);
}

} // namespace primec::ir_lowerer
