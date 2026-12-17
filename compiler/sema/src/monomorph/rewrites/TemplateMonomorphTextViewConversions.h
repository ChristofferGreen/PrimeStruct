#pragma once

#include <string>
#include <vector>

#include "monomorph/rewrites/TemplateMonomorphExpectedTypeSites.h"

namespace primec {

// A `string` (a literal or a `string` value) passed where a `/std/text/view/StringView` is expected converts as if
// written `textOf(value)` (docs/spec/strings-and-views.md, Current surface of the text view), at every site
// `rewriteExpectedTypeSites` finds. At a call with same-arity overloads the conversion applies only when every
// candidate takes a StringView there, so an overload that takes the `string` as it is still wins.
class TextViewConversion final : public ExpectedTypeConversion {
public:
  bool enabled(const Context &ctx) const override;
  bool mayBeTarget(const std::string &typeName) const override;
  bool mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const override;
  bool convert(Expr &arg,
               const std::vector<const ExpectedType *> &expected,
               const ExpectedTypeScope &scope,
               std::string &error) const override;
};

// A `string` passed where a `/std/text/String` is expected (a binding, a parameter, a field, an assignment or a
// return) copies the text, as if written `stringFrom(value)` (docs/spec/strings-and-views.md, `String`: owned text).
// Like a written `stringFrom`, it needs `heap_alloc`. When the program has `String` but not `stringFrom` (lazy stdlib
// imports), the compilation asks for `stringFrom` and is repeated.
class OwnedTextConversion final : public ExpectedTypeConversion {
public:
  bool enabled(const Context &ctx) const override;
  bool mayBeTarget(const std::string &typeName) const override;
  bool skipsConstructor(const std::string &structName) const override;
  bool mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const override;
  bool convert(Expr &arg,
               const std::vector<const ExpectedType *> &expected,
               const ExpectedTypeScope &scope,
               std::string &error) const override;
};

// A text passed where a `c_str` or `c_str_opt` of /std/ffi is expected (a parameter of an `[extern]` function)
// converts as if written `cStr(text)` or `cStrOpt(text)`: a `string` goes through `textOf` first, and a `c_str_opt`
// also takes a `Maybe<StringView>` (docs/spec/host-and-core-library.md, C strings). An argument that already is a
// `cStr(...)` or `cStrOpt(...)` call stays.
class CStringConversion final : public ExpectedTypeConversion {
public:
  bool enabled(const Context &ctx) const override;
  bool mayBeTarget(const std::string &typeName) const override;
  bool mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const override;
  bool convert(Expr &arg,
               const std::vector<const ExpectedType *> &expected,
               const ExpectedTypeScope &scope,
               std::string &error) const override;
};

} // namespace primec
