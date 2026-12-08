#include "TemplateMonomorphIntegerLiteralConversion.h"

#include <cstdint>
#include <string_view>

#include "TemplateMonomorphImplicitTemplateInference.h"
#include "TemplateMonomorphTypeResolution.h"
#include "primec/support/BitwiseOperatorNames.h"

namespace primec {

namespace {

constexpr int64_t MaxExactFloatInteger = int64_t{1} << 53;
constexpr int64_t MaxExactFloat32Integer = int64_t{1} << 24;

bool isLiteralTarget(const std::string &typeName) {
  return typeName == "i64" || typeName == "u64" || typeName == "u8" || typeName == "f64" ||
         typeName == "f32";
}

bool isBuiltinBinaryOperator(const Expr &expr) {
  static constexpr std::string_view names[] = {"equal",
                                               "not_equal",
                                               "less_than",
                                               "less_equal",
                                               "greater_than",
                                               "greater_equal",
                                               "plus",
                                               "minus",
                                               "multiply",
                                               "divide",
                                               "bit_and",
                                               "bit_or",
                                               "bit_xor",
                                               "shl",
                                               "shr"};
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isBraceConstructor || expr.args().size() != 2) {
    return false;
  }
  for (const std::optional<std::string> &argName : expr.argNames()) {
    if (argName.has_value()) {
      return false;
    }
  }
  for (std::string_view name : names) {
    if (expr.name() == name) {
      return true;
    }
  }
  return false;
}

bool isBitwiseOperatorCall(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && !expr.isMethodCall &&
         isBitwiseOperatorName(expr.name());
}

// The unsigned type (`u8` or `u64`) of an operand, or empty; with `includeI64` an `i64` too. A builtin arithmetic call
// of an unsigned operand and a plain literal (`n + 1`) has that operand's type: the literal is retyped when the call
// itself is visited. With `includeI64` (the operands of a bitwise operator, which take one integer type) a literal
// already retyped counts as well, so `(x << 40) >> 38` finds `x` through the inner call, and `~x` has the type of `x`.
std::string
unsignedOperandType(const Expr &operand, const ExpectedTypeScope &scope, bool includeI64 = false) {
  if (isBuiltinBinaryOperator(operand) && operand.name() != "equal" &&
      operand.name() != "not_equal" && operand.name().compare(0, 4, "less") != 0 &&
      operand.name().compare(0, 7, "greater") != 0) {
    for (size_t i = 0; i < 2; ++i) {
      const Expr &arg = operand.args()[i];
      if (isAdaptableIntegerLiteral(arg) || (includeI64 && arg.kind() == Expr::Kind::Literal)) {
        return unsignedOperandType(operand.args()[1 - i], scope, includeI64);
      }
    }
  }
  if (includeI64 && isBitwiseOperatorCall(operand) && operand.args().size() == 1) {
    return unsignedOperandType(operand.args().front(), scope, includeI64);
  }
  semantics::BindingInfo info;
  if (!inferBindingTypeForMonomorph(operand, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info) ||
      !info.typeTemplateArg.empty()) {
    return {};
  }
  const std::string type = semantics::normalizeBindingTypeName(info.typeName);
  return type == "u8" || type == "u64" || (includeI64 && type == "i64") ? type : std::string();
}

// Whether `operand` has the type `f64`. A builtin arithmetic call of an `f64` operand and a plain float literal
// (`r * 10.0`) has that type: the literal is retyped when the call itself is visited.
bool isF64Operand(const Expr &operand, const ExpectedTypeScope &scope) {
  if (isBuiltinBinaryOperator(operand) && operand.name() != "equal" &&
      operand.name() != "not_equal" && operand.name().compare(0, 4, "less") != 0 &&
      operand.name().compare(0, 7, "greater") != 0) {
    for (size_t i = 0; i < 2; ++i) {
      if (isAdaptableFloatLiteral(operand.args()[i])) {
        return isF64Operand(operand.args()[1 - i], scope);
      }
    }
  }
  semantics::BindingInfo info;
  if (!inferBindingTypeForMonomorph(
          operand, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info) ||
      !info.typeTemplateArg.empty()) {
    return false;
  }
  return semantics::normalizeBindingTypeName(info.typeName) == "f64";
}

} // namespace

bool isAdaptableFloatLiteral(const Expr &expr) {
  return expr.kind() == Expr::Kind::FloatLiteral && expr.hasImplicitSuffix && expr.floatWidth == 32;
}

bool isAdaptableIntegerLiteral(const Expr &expr) {
  return expr.kind() == Expr::Kind::Literal && expr.hasImplicitSuffix && !expr.isUnsigned &&
         expr.intWidth == 32;
}

bool retypeIntegerLiteral(Expr &literal, const std::string &typeName, std::string &error) {
  const int64_t value = static_cast<int64_t>(literal.literalValue());
  const bool beyondI64 = literal.wideLiteral == Expr::WideLiteral::BeyondI64;
  const std::string text =
      beyondI64 ? std::to_string(literal.literalValue()) : std::to_string(value);
  if (typeName == "i64") {
    if (beyondI64) {
      error = "integer literal " + text + " does not fit i64";
      return false;
    }
    literal.intWidth = 64;
    literal.wideLiteral = Expr::WideLiteral::None;
    return true;
  }
  if (typeName == "u64" || typeName == "u8") {
    const int64_t limit = typeName == "u8" ? 255 : INT64_MAX;
    const bool fits = typeName == "u64" ? (beyondI64 || value >= 0)
                                        : (!beyondI64 && value >= 0 && value <= limit);
    if (!fits) {
      error = "integer literal " + text + " does not fit " + typeName;
      return false;
    }
    literal.isUnsigned = true;
    literal.intWidth = typeName == "u8" ? 8 : 64;
    literal.wideLiteral = Expr::WideLiteral::None;
    return true;
  }
  if (typeName == "f64" || typeName == "f32") {
    const int64_t exactLimit = typeName == "f64" ? MaxExactFloatInteger : MaxExactFloat32Integer;
    if (beyondI64 || value > exactLimit || value < -exactLimit) {
      error = "integer literal " + text + " is not exactly representable as " + typeName;
      return false;
    }
    literal.setKind(Expr::Kind::FloatLiteral);
    literal.setFloatValue(text + ".0");
    literal.floatWidth = typeName == "f64" ? 64 : 32;
    literal.intWidth = 32;
    literal.wideLiteral = Expr::WideLiteral::None;
    return true;
  }
  return true;
}

bool IntegerLiteralConversion::enabled(const Context &) const {
  return true;
}

bool IntegerLiteralConversion::mayBeTarget(const std::string &typeName) const {
  return isLiteralTarget(semantics::normalizeBindingTypeName(typeName));
}

bool IntegerLiteralConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &) const {
  return !arg.isSpread && isAdaptableIntegerLiteral(arg);
}

bool IntegerLiteralConversion::convert(Expr &arg,
                                       const std::vector<const ExpectedType *> &expected,
                                       const ExpectedTypeScope &,
                                       std::string &error) const {
  if (expected.empty() || !isAdaptableIntegerLiteral(arg)) {
    return true;
  }
  std::string target;
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty()) {
      return true;
    }
    const std::string name = semantics::normalizeBindingTypeName(type->type.name);
    if (!isLiteralTarget(name) || (!target.empty() && target != name)) {
      return true;
    }
    target = name;
  }
  return retypeIntegerLiteral(arg, target, error);
}

bool FloatLiteralConversion::enabled(const Context &) const {
  return true;
}

bool FloatLiteralConversion::mayBeTarget(const std::string &typeName) const {
  return semantics::normalizeBindingTypeName(typeName) == "f64";
}

bool FloatLiteralConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &) const {
  return !arg.isSpread && isAdaptableFloatLiteral(arg);
}

bool FloatLiteralConversion::convert(Expr &arg,
                                     const std::vector<const ExpectedType *> &expected,
                                     const ExpectedTypeScope &,
                                     std::string &) const {
  if (expected.empty() || !isAdaptableFloatLiteral(arg)) {
    return true;
  }
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty() ||
        semantics::normalizeBindingTypeName(type->type.name) != "f64") {
      return true;
    }
  }
  arg.floatWidth = 64;
  return true;
}

bool rewriteOperandLiterals(Expr &expr, const ExpectedTypeScope &scope, std::string &error) {
  if (!isBuiltinBinaryOperator(expr)) {
    return true;
  }
  for (size_t literalIndex = 0; literalIndex < 2; ++literalIndex) {
    Expr &literal = expr.mutableArgs()[literalIndex];
    const Expr &other = expr.args()[1 - literalIndex];
    if (isAdaptableFloatLiteral(literal) && !isAdaptableFloatLiteral(other)) {
      if (scope.ctx.sourceDefs.count(resolveCalleePath(expr, scope.namespacePrefix, scope.ctx)) >
          0) {
        return true;
      }
      if (isF64Operand(other, scope)) {
        literal.floatWidth = 64;
      }
      continue;
    }
    if (!isAdaptableIntegerLiteral(literal) || isAdaptableIntegerLiteral(other)) {
      continue;
    }
    // A user definition of the operator's name is an ordinary call, handled at its parameters.
    if (scope.ctx.sourceDefs.count(resolveCalleePath(expr, scope.namespacePrefix, scope.ctx)) > 0) {
      return true;
    }
    const std::string otherType = unsignedOperandType(other, scope, isBitwiseOperatorCall(expr));
    if (!otherType.empty() && !retypeIntegerLiteral(literal, otherType, error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
