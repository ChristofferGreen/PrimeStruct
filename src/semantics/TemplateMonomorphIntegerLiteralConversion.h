#pragma once

#include <string>
#include <vector>

#include "TemplateMonomorphExpectedTypeSites.h"

namespace primec {

// A plain integer literal takes the type a declared site expects of it: `i64`, `u64`, `u8` or `f64`
// (docs/spec/literals-and-composite-construction.md, Expected-type literals). A plain literal reads as `i32`, so
// this runs at the sites `rewriteExpectedTypeSites` finds (a binding initializer, a return value, a call or
// constructor argument, an assignment) and retypes the literal in place when its value fits the target. A value that
// does not fit is a diagnostic. At a call with overloads the literal is retyped only when every candidate expects
// the same target there, so an overload that takes an `i32` still wins.
class IntegerLiteralConversion final : public ExpectedTypeConversion {
public:
  bool enabled(const Context &ctx) const override;
  bool mayBeTarget(const std::string &typeName) const override;
  bool mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const override;
  bool convert(Expr &arg,
               const std::vector<const ExpectedType *> &expected,
               const ExpectedTypeScope &scope,
               std::string &error) const override;
};

// Whether `expr` is a literal written without a width of its own (an `i32` literal): the only literal that adapts.
bool isAdaptableIntegerLiteral(const Expr &expr);

// Retypes the `i32` literal `literal` as `typeName` (`i64`, `u64`, `u8` or `f64`). Returns false with `error` set when
// the value does not fit.
bool retypeIntegerLiteral(Expr &literal, const std::string &typeName, std::string &error);

// A plain integer literal next to an operand of an unsigned type in a builtin comparison or arithmetic call
// (`bytes.byteAt(i) == 110`) takes that operand's type (`u8` or `u64`) when its value fits; a value that does not fit
// is a diagnostic. Only the unsigned types are retyped: a literal next to a signed operand already widens.
bool rewriteOperandLiterals(Expr &expr, const ExpectedTypeScope &scope, std::string &error);

} // namespace primec
