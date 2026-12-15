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

std::optional<std::string> scanTransforms(const std::vector<Transform> &transforms) {
  for (const Transform &transform : transforms) {
    if (isUnsupportedScalarName(transform.name)) {
      return transform.name;
    }
    for (const std::string &arg : transform.templateArgs) {
      if (mentionsUnsupportedScalar(arg)) {
        return arg;
      }
    }
  }
  return std::nullopt;
}

std::optional<std::string> scanExpr(const Expr &expr) {
  if (expr.kind() == Expr::Kind::Literal && isUnsupportedScalarName(expr.integerTypeName())) {
    return std::string(expr.integerTypeName());
  }
  if (std::optional<std::string> found = scanTransforms(expr.transforms())) {
    return found;
  }
  for (const std::string &arg : expr.templateArgs()) {
    if (mentionsUnsupportedScalar(arg)) {
      return arg;
    }
  }
  for (const Expr &arg : expr.args()) {
    if (std::optional<std::string> found = scanExpr(arg)) {
      return found;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (std::optional<std::string> found = scanExpr(arg)) {
      return found;
    }
  }
  return std::nullopt;
}

std::optional<std::string> scanExprs(const std::vector<Expr> &exprs) {
  for (const Expr &expr : exprs) {
    if (std::optional<std::string> found = scanExpr(expr)) {
      return found;
    }
  }
  return std::nullopt;
}

// The builtins a fixed-width scalar operand or result may meet: they only move, compare, print or convert the slot.
bool isSlotMovingBuiltin(std::string_view name) {
  if (!name.empty() && name.front() == '/') {
    name.remove_prefix(1);
  }
  static constexpr std::string_view allowed[] = {"convert",
                                                 "assign",
                                                 "equal",
                                                 "not_equal",
                                                 "less_than",
                                                 "greater_than",
                                                 "less_equal",
                                                 "greater_equal",
                                                 "print",
                                                 "print_line",
                                                 "print_error",
                                                 "print_line_error"};
  for (const std::string_view &entry : allowed) {
    if (name == entry) {
      return true;
    }
  }
  return false;
}

std::optional<std::string> scanHirModule(const HirModule &module) {
  for (const HirStruct &hirStruct : module.structs) {
    for (const HirStructField &field : hirStruct.fields) {
      const std::string text(module.types.canonicalText(field.typeId));
      if (mentionsUnsupportedScalar(text)) {
        return text;
      }
    }
  }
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
    if (!exact && mentionsUnsupportedScalar(text)) {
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
    if (exact && (std::holds_alternative<HirConstructExpr>(expr.payload) ||
                  std::holds_alternative<HirFieldAccessExpr>(expr.payload) ||
                  std::holds_alternative<HirLambdaExpr>(expr.payload) ||
                  std::holds_alternative<HirMatchExpr>(expr.payload) ||
                  std::holds_alternative<HirPickExpr>(expr.payload))) {
      return text;
    }
  }
  return std::nullopt;
}

} // namespace

std::optional<std::string> findUnsupportedFixedWidthScalar(const Program &program,
                                                           const HirModule *hirModule) {
  if (hirModule != nullptr) {
    return scanHirModule(*hirModule);
  }
  for (const Definition &def : program.definitions) {
    if (std::optional<std::string> found = scanTransforms(def.transforms)) {
      return found;
    }
    if (std::optional<std::string> found = scanExprs(def.parameters)) {
      return found;
    }
    if (std::optional<std::string> found = scanExprs(def.statements)) {
      return found;
    }
    if (def.returnExpr.has_value()) {
      if (std::optional<std::string> found = scanExpr(*def.returnExpr)) {
        return found;
      }
    }
  }
  for (const Execution &exec : program.executions) {
    if (std::optional<std::string> found = scanTransforms(exec.transforms)) {
      return found;
    }
    if (std::optional<std::string> found = scanExprs(exec.arguments)) {
      return found;
    }
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
