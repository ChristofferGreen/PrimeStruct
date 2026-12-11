#include "monomorph/rewrites/TemplateMonomorphPrintTextRewrite.h"

#include "helpers/SemanticsHelpers.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"

#include <optional>
#include <utility>

namespace primec {

namespace {

constexpr const char *StringPath = "/std/text/String";
constexpr const char *StringViewPath = "/std/text/view/StringView";

enum class TextKind { None, String, View };

// The struct a type name declared in `typeNamespace` resolves to, by its path.
TextKind
textKindOfType(const std::string &typeName, const std::string &typeNamespace, Context &ctx) {
  const std::string name = semantics::normalizeBindingTypeName(typeName);
  if (name.empty() || name.find('<') != std::string::npos) {
    return TextKind::None;
  }
  std::string path = name;
  if (name.front() != '/') {
    const size_t slash = name.rfind('/');
    const std::string leaf = slash == std::string::npos ? name : name.substr(slash + 1);
    if (leaf != "String" && leaf != "StringView") {
      return TextKind::None;
    }
    path = resolveStructLikeTypePathForTemplatedVectorFallback(name, typeNamespace, ctx);
  }
  if (path == StringPath) {
    return TextKind::String;
  }
  if (path == StringViewPath) {
    return TextKind::View;
  }
  return TextKind::None;
}

TextKind textKindOfArgument(const Expr &arg, const ExpectedTypeScope &scope) {
  if (arg.kind() != Expr::Kind::Name && arg.kind() != Expr::Kind::Call) {
    return TextKind::None;
  }
  semantics::BindingInfo info;
  if (!inferBindingTypeForMonomorph(
          arg, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info)) {
    return TextKind::None;
  }
  const bool reference = info.typeName == "Reference" || info.typeName == "Ref";
  const std::string &typeName = reference ? info.typeTemplateArg : info.typeName;
  if (!reference && !info.typeTemplateArg.empty()) {
    return TextKind::None;
  }
  return textKindOfType(typeName, scope.namespacePrefix, scope.ctx);
}

} // namespace

void rewritePrintOfText(Expr &expr, const ExpectedTypeScope &scope) {
  if (expr.kind() != Expr::Kind::Call || expr.isMethodCall || expr.isBinding ||
      expr.args().size() != 1 || expr.hasBodyArguments || !expr.templateArgs().empty()) {
    return;
  }
  semantics::PrintBuiltin builtin;
  if (!semantics::getPrintBuiltin(expr, builtin)) {
    return;
  }
  const Expr &arg = expr.args().front();
  if (arg.isSpread || (!expr.argNames().empty() && expr.argNames().front().has_value())) {
    return;
  }
  const TextKind kind = textKindOfArgument(arg, scope);
  if (kind == TextKind::None) {
    return;
  }
  const bool error = builtin.target == semantics::PrintTarget::Err;
  std::string target;
  if (kind == TextKind::String) {
    target = error ? "/std/text/printStringError" : "/std/text/printString";
  } else {
    target = error ? "/std/text/view/printViewError" : "/std/text/view/printView";
  }
  if (scope.ctx.sourceDefs.count(target) == 0) {
    return;
  }
  Expr newline;
  newline.setKind(Expr::Kind::BoolLiteral);
  newline.boolValue = builtin.newline;
  newline.setNamespacePrefix(scope.namespacePrefix);
  newline.sourceLine = expr.sourceLine;
  newline.sourceColumn = expr.sourceColumn;
  const size_t slash = target.rfind('/');
  expr.setName(target);
  expr.setSourceName(target.substr(slash + 1));
  expr.mutableArgs().push_back(std::move(newline));
  expr.mutableArgNames().resize(expr.args().size());
}

} // namespace primec
