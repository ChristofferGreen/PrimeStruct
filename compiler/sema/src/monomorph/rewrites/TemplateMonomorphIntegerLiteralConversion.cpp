#include "monomorph/rewrites/TemplateMonomorphIntegerLiteralConversion.h"

#include <cstdint>
#include <string_view>

#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "primec/support/BitwiseOperatorNames.h"

namespace primec {

namespace {

constexpr int64_t MaxExactFloatInteger = int64_t{1} << 53;
constexpr int64_t MaxExactFloat32Integer = int64_t{1} << 24;

bool isLiteralTarget(const std::string &typeName) {
  return typeName == "i64" || typeName == "u64" || typeName == "u8" || typeName == "i8" ||
         typeName == "i16" || typeName == "u16" || typeName == "u32" || typeName == "f64" ||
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

bool isArithmeticOperatorName(const std::string &name) {
  return name == "plus" || name == "minus" || name == "multiply" || name == "divide";
}

// Whether the type of a builtin call is the type of whichever of its two operands is typed (the operators of one
// operand type): arithmetic and the bitwise operators, not comparisons and not shifts.
bool takesOperandType(const Expr &expr) {
  return isBuiltinBinaryOperator(expr) &&
         (isArithmeticOperatorName(expr.name()) || expr.name() == "bit_and" ||
          expr.name() == "bit_or" || expr.name() == "bit_xor");
}

// Whether `expr` calls a `/std/math` builtin whose arguments all have one type (`pow(x, 0.5)`, `max(x, 1)`),
// bare or by its path.
bool isOneTypeMathCall(const Expr &expr) {
  static constexpr std::string_view names[] = {
      "pow", "min", "max", "clamp", "lerp", "atan2", "hypot", "copysign", "fma"};
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isBraceConstructor || expr.args().size() < 2 || expr.args().size() > 3) {
    return false;
  }
  for (const std::optional<std::string> &argName : expr.argNames()) {
    if (argName.has_value()) {
      return false;
    }
  }
  std::string_view name = expr.name();
  constexpr std::string_view mathPrefix = "/std/math/";
  if (name.compare(0, mathPrefix.size(), mathPrefix) == 0) {
    name.remove_prefix(mathPrefix.size());
  }
  for (std::string_view candidate : names) {
    if (name == candidate) {
      return true;
    }
  }
  return false;
}

// Whether `expr` calls a `/std/math` builtin that returns the type of its arguments: a one-type call (`pow`, `max`) or a
// one-argument function (`exp(x)`, `abs(x)`, `sqrt(x)`), not a predicate and not a user definition of that name.
bool isTypePreservingMathCall(const Expr &expr, const ExpectedTypeScope &scope) {
  if (scope.ctx.sourceDefs.count(resolveCalleePath(expr, scope.namespacePrefix, scope.ctx)) > 0) {
    return false;
  }
  if (isOneTypeMathCall(expr)) {
    return true;
  }
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isMethodCall ||
      expr.isBraceConstructor || expr.args().size() != 1 || expr.argNames().front().has_value()) {
    return false;
  }
  std::string name;
  if (semantics::getBuiltinMathName(expr, name, scope.allowMathBare)) {
    return name != "is_nan" && name != "is_inf" && name != "is_finite";
  }
  return semantics::getBuiltinAbsSignName(expr, name, scope.allowMathBare) ||
         semantics::getBuiltinSaturateName(expr, name, scope.allowMathBare);
}

// `type` when it is an integer type a plain literal adopts, else empty.
std::string integerTypeName(const std::string &type) {
  return type == "u8" || type == "u64" || type == "i64" || type == "i8" || type == "i16" ||
                 type == "u16" || type == "u32"
             ? type
             : std::string();
}

// The integer type (`u8`, `u64` or `i64`) of an operand, or empty. A builtin arithmetic call of such an operand and a
// plain literal (`n + 1`) has that operand's type: the literal is retyped when the call itself is visited. A
// literal already retyped counts as well, so `(x << 40) >> 38` finds `x` through the inner call, and `~x` has the
// type of `x`.
std::string integerOperandType(const Expr &operand, const ExpectedTypeScope &scope) {
  if (isBuiltinBinaryOperator(operand) && operand.name() != "equal" &&
      operand.name() != "not_equal" && operand.name().compare(0, 4, "less") != 0 &&
      operand.name().compare(0, 7, "greater") != 0) {
    for (size_t i = 0; i < 2; ++i) {
      const Expr &arg = operand.args()[i];
      if (isAdaptableIntegerLiteral(arg) || arg.kind() == Expr::Kind::Literal) {
        return integerOperandType(operand.args()[1 - i], scope);
      }
    }
    if (takesOperandType(operand)) {
      for (const Expr &arg : operand.args()) {
        std::string type = integerOperandType(arg, scope);
        if (!type.empty()) {
          return type;
        }
      }
    }
  }
  if (isBitwiseOperatorCall(operand) && operand.args().size() == 1) {
    return integerOperandType(operand.args().front(), scope);
  }
  if (isTypePreservingMathCall(operand, scope)) {
    for (const Expr &arg : operand.args()) {
      std::string type = integerOperandType(arg, scope);
      if (!type.empty()) {
        return type;
      }
    }
  }
  semantics::BindingInfo info;
  // An element of an `array<T>` or `vector<T>` (`values[0]`) has the type T.
  if (operand.kind() == Expr::Kind::Call && !operand.isBinding && !operand.isMethodCall &&
      operand.args().size() == 2 && (operand.name() == "at" || operand.name() == "at_unsafe") &&
      inferBindingTypeForMonomorph(operand.args().front(),
                                   scope.params,
                                   scope.locals,
                                   scope.allowMathBare,
                                   scope.ctx,
                                   info) &&
      (info.typeName == "array" || info.typeName == "vector")) {
    return integerTypeName(semantics::normalizeBindingTypeName(info.typeTemplateArg));
  }
  if (!inferBindingTypeForMonomorph(
          operand, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info) ||
      !info.typeTemplateArg.empty()) {
    return {};
  }
  return integerTypeName(semantics::normalizeBindingTypeName(info.typeName));
}

// Whether `operand` has the type `f64`. A builtin arithmetic call of an `f64` operand and a plain float literal
// (`r * 10.0`) has that type: the literal is retyped when the call itself is visited. So has one whose either
// operand is an `f64`, however deep (`factor() * d / d`).
bool isF64Operand(const Expr &operand, const ExpectedTypeScope &scope) {
  if (isBuiltinBinaryOperator(operand) && operand.name() != "equal" &&
      operand.name() != "not_equal" && operand.name().compare(0, 4, "less") != 0 &&
      operand.name().compare(0, 7, "greater") != 0) {
    for (size_t i = 0; i < 2; ++i) {
      if (isAdaptableFloatLiteral(operand.args()[i])) {
        return isF64Operand(operand.args()[1 - i], scope);
      }
    }
    if (takesOperandType(operand) &&
        (isF64Operand(operand.args()[0], scope) || isF64Operand(operand.args()[1], scope))) {
      return true;
    }
  }
  if (isTypePreservingMathCall(operand, scope)) {
    for (const Expr &arg : operand.args()) {
      if (!isAdaptableFloatLiteral(arg) && isF64Operand(arg, scope)) {
        return true;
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

// The value an `if` branch (`then() { ... }`, `else() { ... }`) yields: its last statement; null when it has none.
Expr *branchValue(Expr &branch) {
  if (branch.kind() != Expr::Kind::Call || !branch.hasBodyArguments ||
      branch.bodyArguments().empty()) {
    return nullptr;
  }
  Expr &last = branch.mutableBodyArguments().back();
  return last.isBinding ? nullptr : &last;
}

const Expr *branchValue(const Expr &branch) {
  return branchValue(const_cast<Expr &>(branch));
}

bool isIfCall(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.isMethodCall &&
         !expr.isBraceConstructor && expr.name() == "if" && expr.args().size() == 3;
}

// Whether `expr` is a plain literal that `isLeaf` accepts, or arithmetic of such literals only (`19.0 / 81.0`).
template <typename IsLeaf> bool isLiteralOnlyTree(const Expr &expr, IsLeaf isLeaf) {
  if (isLeaf(expr)) {
    return true;
  }
  return expr.kind() == Expr::Kind::Call && isBuiltinBinaryOperator(expr) &&
         isArithmeticOperatorName(expr.name()) && isLiteralOnlyTree(expr.args()[0], isLeaf) &&
         isLiteralOnlyTree(expr.args()[1], isLeaf);
}

// Whether the value `expr` has a plain literal the expected type may retype: a literal, arithmetic of literals, or an
// `if` one of whose branches yields such a value.
template <typename IsLeaf> bool hasAdaptableValue(const Expr &expr, IsLeaf isLeaf) {
  if (isLiteralOnlyTree(expr, isLeaf)) {
    return true;
  }
  if (!isIfCall(expr)) {
    return false;
  }
  for (size_t i = 1; i < 3; ++i) {
    const Expr *value = branchValue(expr.args()[i]);
    if (value != nullptr && hasAdaptableValue(*value, isLeaf)) {
      return true;
    }
  }
  return false;
}

// Retypes the plain literals of the value `expr` with `retype`: the literal itself, the literals of an arithmetic
// expression made of literals only, and the value of each branch of an `if`. A user definition of an operator's
// name is an ordinary call and is left alone.
template <typename IsLeaf, typename Retype>
bool adaptValue(
    Expr &expr, const ExpectedTypeScope &scope, IsLeaf isLeaf, Retype retype, std::string &error) {
  if (isLeaf(expr)) {
    return retype(expr, error);
  }
  if (isIfCall(expr)) {
    for (size_t i = 1; i < 3; ++i) {
      Expr *value = branchValue(expr.mutableArgs()[i]);
      if (value != nullptr && !adaptValue(*value, scope, isLeaf, retype, error)) {
        return false;
      }
    }
    return true;
  }
  if (!isLiteralOnlyTree(expr, isLeaf) ||
      scope.ctx.sourceDefs.count(resolveCalleePath(expr, scope.namespacePrefix, scope.ctx)) > 0) {
    return true;
  }
  return adaptValue(expr.mutableArgs()[0], scope, isLeaf, retype, error) &&
         adaptValue(expr.mutableArgs()[1], scope, isLeaf, retype, error);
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
  if (typeName == "i8" || typeName == "i16") {
    const int64_t low = typeName == "i8" ? -128 : -32768;
    const int64_t high = typeName == "i8" ? 127 : 32767;
    if (beyondI64 || value < low || value > high) {
      error = "integer literal " + text + " does not fit " + typeName;
      return false;
    }
    literal.intWidth = typeName == "i8" ? 8 : 16;
    literal.wideLiteral = Expr::WideLiteral::None;
    return true;
  }
  if (typeName == "u64" || typeName == "u8" || typeName == "u16" || typeName == "u32") {
    const int64_t limit = typeName == "u8"    ? 255
                          : typeName == "u16" ? 65535
                          : typeName == "u32" ? 4294967295LL
                                              : INT64_MAX;
    const bool fits = typeName == "u64" ? (beyondI64 || value >= 0)
                                        : (!beyondI64 && value >= 0 && value <= limit);
    if (!fits) {
      error = "integer literal " + text + " does not fit " + typeName;
      return false;
    }
    literal.isUnsigned = true;
    literal.intWidth = typeName == "u8" ? 8 : typeName == "u16" ? 16 : typeName == "u32" ? 32 : 64;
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
  return !arg.isSpread && hasAdaptableValue(arg, isAdaptableIntegerLiteral);
}

bool IntegerLiteralConversion::convert(Expr &arg,
                                       const std::vector<const ExpectedType *> &expected,
                                       const ExpectedTypeScope &scope,
                                       std::string &error) const {
  if (expected.empty() || !hasAdaptableValue(arg, isAdaptableIntegerLiteral)) {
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
  return adaptValue(
      arg,
      scope,
      isAdaptableIntegerLiteral,
      [&target](Expr &literal, std::string &message) {
        return retypeIntegerLiteral(literal, target, message);
      },
      error);
}

bool FloatLiteralConversion::enabled(const Context &) const {
  return true;
}

bool FloatLiteralConversion::mayBeTarget(const std::string &typeName) const {
  return semantics::normalizeBindingTypeName(typeName) == "f64";
}

bool FloatLiteralConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &) const {
  return !arg.isSpread && hasAdaptableValue(arg, isAdaptableFloatLiteral);
}

bool FloatLiteralConversion::convert(Expr &arg,
                                     const std::vector<const ExpectedType *> &expected,
                                     const ExpectedTypeScope &scope,
                                     std::string &error) const {
  if (expected.empty() || !hasAdaptableValue(arg, isAdaptableFloatLiteral)) {
    return true;
  }
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty() ||
        semantics::normalizeBindingTypeName(type->type.name) != "f64") {
      return true;
    }
  }
  return adaptValue(
      arg,
      scope,
      isAdaptableFloatLiteral,
      [](Expr &literal, std::string &) {
        literal.floatWidth = 64;
        return true;
      },
      error);
}

// The plain literal arguments of a one-type math call take the type of the typed argument beside them.
bool rewriteMathCallLiterals(Expr &expr, const ExpectedTypeScope &scope, std::string &error) {
  bool anyLiteral = false;
  for (const Expr &arg : expr.args()) {
    anyLiteral = anyLiteral || isAdaptableFloatLiteral(arg) || isAdaptableIntegerLiteral(arg);
  }
  if (!anyLiteral ||
      scope.ctx.sourceDefs.count(resolveCalleePath(expr, scope.namespacePrefix, scope.ctx)) > 0) {
    return true;
  }
  for (size_t i = 0; i < expr.args().size(); ++i) {
    Expr &literal = expr.mutableArgs()[i];
    const bool isFloat = isAdaptableFloatLiteral(literal);
    if (!isFloat && !isAdaptableIntegerLiteral(literal)) {
      continue;
    }
    for (size_t j = 0; j < expr.args().size(); ++j) {
      const Expr &other = expr.args()[j];
      if (j == i || isAdaptableFloatLiteral(other) || isAdaptableIntegerLiteral(other)) {
        continue;
      }
      if (isFloat) {
        if (isF64Operand(other, scope)) {
          literal.floatWidth = 64;
          break;
        }
        continue;
      }
      const std::string otherType = integerOperandType(other, scope);
      if (!otherType.empty()) {
        if (!retypeIntegerLiteral(literal, otherType, error)) {
          return false;
        }
        break;
      }
    }
  }
  return true;
}

// The branches of an `if` that is an operand of a builtin operator take the type of the typed operand beside it
// (`n + if(c, then() { 1 }, else() { 0 })` for an `i64` `n`), as a plain literal in that place does.
bool retypeIfOperand(Expr &expr,
                     size_t ifIndex,
                     const ExpectedTypeScope &scope,
                     std::string &error) {
  Expr &operand = expr.mutableArgs()[ifIndex];
  const Expr &other = expr.args()[1 - ifIndex];
  if (!isIfCall(operand)) {
    return true;
  }
  if (hasAdaptableValue(operand, isAdaptableFloatLiteral) && isF64Operand(other, scope)) {
    return adaptValue(
        operand,
        scope,
        isAdaptableFloatLiteral,
        [](Expr &literal, std::string &) {
          literal.floatWidth = 64;
          return true;
        },
        error);
  }
  if (!hasAdaptableValue(operand, isAdaptableIntegerLiteral)) {
    return true;
  }
  const std::string otherType = integerOperandType(other, scope);
  if (otherType.empty()) {
    return true;
  }
  return adaptValue(
      operand,
      scope,
      isAdaptableIntegerLiteral,
      [&otherType](Expr &literal, std::string &message) {
        return retypeIntegerLiteral(literal, otherType, message);
      },
      error);
}

bool rewriteOperandLiterals(Expr &expr, const ExpectedTypeScope &scope, std::string &error) {
  if (isOneTypeMathCall(expr)) {
    return rewriteMathCallLiterals(expr, scope, error);
  }
  if (!isBuiltinBinaryOperator(expr)) {
    return true;
  }
  // A user definition of the operator's name is an ordinary call, handled at its parameters.
  const bool userOperator =
      scope.ctx.sourceDefs.count(resolveCalleePath(expr, scope.namespacePrefix, scope.ctx)) > 0;
  for (size_t ifIndex = 0; ifIndex < 2 && !userOperator; ++ifIndex) {
    if (!retypeIfOperand(expr, ifIndex, scope, error)) {
      return false;
    }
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
    const std::string otherType = integerOperandType(other, scope);
    if (!otherType.empty() && !retypeIntegerLiteral(literal, otherType, error)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
