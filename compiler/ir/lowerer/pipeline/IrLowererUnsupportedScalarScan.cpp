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

} // namespace

std::optional<std::string> findUnsupportedFixedWidthScalar(const Program &program) {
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
