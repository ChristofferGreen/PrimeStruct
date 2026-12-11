#include "monomorph/rewrites/TemplateMonomorphTextViewConversions.h"

#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"

#include "primec/support/StdlibModuleDemand.h"

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace primec {

namespace {

constexpr const char *StringViewPath = "/std/text/view/StringView";
constexpr const char *TextOfPath = "/std/text/view/textOf";
constexpr const char *StringPath = "/std/text/String";
constexpr const char *StringFromPath = "/std/text/stringFrom";

// The type name without its template arguments.
std::string baseTypeName(const std::string &typeName) {
  const std::string normalized = semantics::normalizeBindingTypeName(typeName);
  const size_t angle = normalized.find('<');
  return angle == std::string::npos ? normalized : normalized.substr(0, angle);
}

// Whether `typeName`, declared in `typeNamespace`, names the stdlib type at `path` whose short name is `leaf` (and not
// a user type of that name).
bool namesStdlibTextType(const std::string &typeName,
                         const std::string &typeNamespace,
                         const Context &ctx,
                         const char *path,
                         const char *leaf) {
  const std::string name = baseTypeName(typeName);
  if (name == path) {
    return true;
  }
  if (name != leaf) {
    return false;
  }
  // A type of that name in the declaring namespace or one around it comes first: a user's `/app/StringView`, or the
  // text module's own when one of its members names it by its short name.
  std::string scope = typeNamespace;
  while (!scope.empty()) {
    if (ctx.sourceDefs.count(scope + "/" + name) > 0) {
      return scope + "/" + name == path;
    }
    const size_t slash = scope.rfind('/');
    scope = slash == std::string::npos ? std::string() : scope.substr(0, slash);
  }
  // Otherwise the name comes from an import (`import /std/text/view/*`) or is a root type.
  return resolveStructLikeTypePathForTemplatedVectorFallback(name, typeNamespace, ctx) == path;
}

bool namesStringView(const std::string &typeName,
                     const std::string &typeNamespace,
                     const Context &ctx) {
  return namesStdlibTextType(typeName, typeNamespace, ctx, StringViewPath, "StringView");
}

bool isStringTyped(const semantics::BindingInfo &binding) {
  return binding.typeName == "string" && binding.typeTemplateArg.empty();
}

// The binding a name refers to, if it is a local or a parameter.
const semantics::BindingInfo *nameBinding(const Expr &arg, const ExpectedTypeScope &scope) {
  if (auto localIt = scope.locals.find(arg.name()); localIt != scope.locals.end()) {
    return &localIt->second;
  }
  for (const semantics::ParameterInfo &param : scope.params) {
    if (param.name == arg.name()) {
      return &param.binding;
    }
  }
  return nullptr;
}

// Whether `arg` is a `string`: a literal, a `string` local or parameter, or an expression whose type is `string`.
bool isStringValue(const Expr &arg, const ExpectedTypeScope &scope) {
  if (arg.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (arg.kind() == Expr::Kind::Name) {
    const semantics::BindingInfo *binding = nameBinding(arg, scope);
    return binding != nullptr && isStringTyped(*binding);
  }
  if (arg.kind() != Expr::Kind::Call || arg.isBinding || arg.isLambda || arg.isBraceConstructor ||
      arg.isSpread) {
    return false;
  }
  semantics::BindingInfo info;
  const bool inferred =
      inferBindingTypeForMonomorph(
          arg, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info) ||
      resolveIndexedElementBinding(arg,
                                   scope.params,
                                   scope.locals,
                                   scope.allowMathBare,
                                   scope.namespacePrefix,
                                   scope.ctx,
                                   info);
  return inferred && isStringTyped(info);
}

} // namespace

bool TextViewConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count(StringViewPath) > 0 && ctx.sourceDefs.count(TextOfPath) > 0;
}

bool TextViewConversion::mayBeTarget(const std::string &typeName) const {
  return expectedTypePathLeaf(baseTypeName(typeName)) == "StringView";
}

bool TextViewConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const {
  if (arg.isSpread) {
    return false;
  }
  if (arg.kind() == Expr::Kind::StringLiteral) {
    return true;
  }
  if (arg.kind() == Expr::Kind::Name) {
    const semantics::BindingInfo *binding = nameBinding(arg, scope);
    return binding != nullptr && isStringTyped(*binding);
  }
  // A call may return a `string`; its type is inferred once the callee is known to expect a StringView.
  return arg.kind() == Expr::Kind::Call && !arg.isBinding && !arg.isLambda &&
         !arg.isBraceConstructor;
}

bool TextViewConversion::convert(Expr &arg,
                                 const std::vector<const ExpectedType *> &expected,
                                 const ExpectedTypeScope &scope,
                                 std::string &) const {
  if (expected.empty()) {
    return true;
  }
  // Every candidate callee must be known. A same-arity overload that takes the `string` as it is keeps the argument
  // unconverted: the exact match wins, and overload selection, which cannot type a nested `textOf(...)` call by a
  // `string` parameter, is not changed. Otherwise the argument converts when some candidate takes a StringView
  // there, and the overloads that take another type drop out of the call.
  bool takesStringView = false;
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty()) {
      return true;
    }
    if (baseTypeName(type->type.name) == "string") {
      return true;
    }
    if (namesStringView(type->type.name, type->typeNamespace, scope.ctx)) {
      takesStringView = true;
    }
  }
  if (!takesStringView) {
    return true;
  }
  if (!isStringValue(arg, scope)) {
    return true;
  }
  Expr view;
  view.setKind(Expr::Kind::Call);
  view.setName(TextOfPath);
  view.setSourceName("textOf");
  view.setNamespacePrefix(scope.namespacePrefix);
  view.sourceLine = arg.sourceLine;
  view.sourceColumn = arg.sourceColumn;
  view.mutableArgs().push_back(std::move(arg));
  view.mutableArgNames().push_back(std::nullopt);
  arg = std::move(view);
  return true;
}

bool OwnedTextConversion::enabled(const Context &ctx) const {
  return ctx.sourceDefs.count(StringPath) > 0;
}

bool OwnedTextConversion::mayBeTarget(const std::string &typeName) const {
  return expectedTypePathLeaf(baseTypeName(typeName)) == "String";
}

bool OwnedTextConversion::skipsConstructor(const std::string &structName) const {
  return structName == StringPath;
}

bool OwnedTextConversion::mayConvert(const Expr &arg, const ExpectedTypeScope &scope) const {
  return !arg.isSpread && (arg.kind() == Expr::Kind::StringLiteral ||
                           (arg.kind() == Expr::Kind::Name && nameBinding(arg, scope) != nullptr &&
                            isStringTyped(*nameBinding(arg, scope))));
}

bool OwnedTextConversion::convert(Expr &arg,
                                  const std::vector<const ExpectedType *> &expected,
                                  const ExpectedTypeScope &scope,
                                  std::string &error) const {
  if (expected.empty() || !mayConvert(arg, scope)) {
    return true;
  }
  // Every candidate must take a String there; an overload that takes the `string` as it is wins.
  for (const ExpectedType *type : expected) {
    if (type == nullptr || !type->type.templateArgs.empty() ||
        !namesStdlibTextType(
            type->type.name, type->typeNamespace, scope.ctx, StringPath, "String")) {
      return true;
    }
  }
  if (scope.ctx.sourceDefs.count(StringFromPath) == 0) {
    requestStdlibModule(StringFromPath);
    error = "String from text needs " + std::string(StringFromPath) + "; import /std/text/*";
    return false;
  }
  Expr copy;
  copy.setKind(Expr::Kind::Call);
  copy.setName(StringFromPath);
  copy.setSourceName("stringFrom");
  copy.setNamespacePrefix(scope.namespacePrefix);
  copy.sourceLine = arg.sourceLine;
  copy.sourceColumn = arg.sourceColumn;
  copy.mutableArgs().push_back(std::move(arg));
  copy.mutableArgNames().push_back(std::nullopt);
  arg = std::move(copy);
  return true;
}

} // namespace primec
