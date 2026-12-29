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
// also takes a `Maybe<StringView>` (docs/spec/transforms.md, extern declarations). An argument that already is a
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

// A `u64` function address (a call of a `[function_address("/name")]` definition) passed where a `CFn0<R>` .. `CFn3<..>`
// of /std/ffi is expected (a parameter of an `[extern]` function) converts as if written `CFn2<R, A0, A1>{[address] value}`.
// A lambda there is rejected: a C callback has no state, so it must be a named function (docs/spec/
// transforms.md, C callbacks).
class CFunctionConversion final : public ExpectedTypeConversion {
public:
  bool enabled(const Context &ctx) const override;
  bool mayBeTarget(const std::string &typeName) const override;
  bool mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const override;
  bool convert(Expr &arg,
               const std::vector<const ExpectedType *> &expected,
               const ExpectedTypeScope &scope,
               std::string &error) const override;
};

// A named `[shader(vertex)]` or `[shader(fragment)]` function passed where `VertexShader` or
// `FragmentShader` of `/std/gfx` is expected converts to a synthesized `[function_address]` lookup
// wrapped in `VertexShader{[handle] ...}` / `FragmentShader{[handle] ...}`.
class ShaderConversion final : public ExpectedTypeConversion {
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
