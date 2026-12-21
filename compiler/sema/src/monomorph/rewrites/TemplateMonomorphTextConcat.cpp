#include "monomorph/rewrites/TemplateMonomorphTextConcat.h"

#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "primec/support/StdlibModuleDemand.h"

#include <optional>
#include <utility>

namespace primec {

namespace {

constexpr const char *StringPath = "/std/text/String";
constexpr const char *StringViewPath = "/std/text/view/StringView";
constexpr const char *TextOfPath = "/std/text/view/textOf";
constexpr const char *ViewModule = "/std/text/view";

enum class TextKind { StringValue, ViewValue, Literal };

struct TextLeaf {
  Expr expr;
  TextKind kind = TextKind::StringValue;
  // Already a view (a part after the first of an inner `opPlusMany`): no `.view()` call is added.
  bool viewed = false;
};

struct ChainScope {
  const std::string &namespacePrefix;
  Context &ctx;
  const LocalTypeMap &locals;
  const std::vector<semantics::ParameterInfo> &params;
  bool allowMathBare;
};

bool isTextOfCall(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && !expr.isMethodCall && expr.name() == TextOfPath &&
         expr.args().size() == 1;
}

} // namespace

bool isNamedFieldChain(const Expr &operand) {
  if (operand.kind() != Expr::Kind::Call || !operand.isFieldAccess || operand.args().size() != 1) {
    return false;
  }
  const Expr &receiver = operand.args().front();
  return receiver.kind() == Expr::Kind::Name || isNamedFieldChain(receiver);
}

namespace {

// Only operands whose type the inference reports reliably take part, as for the other struct operators.
bool hasReliableShape(const Expr &operand) {
  if (operand.kind() == Expr::Kind::Name || isNamedFieldChain(operand)) {
    return true;
  }
  if (operand.kind() != Expr::Kind::Call || operand.isFieldAccess) {
    return false;
  }
  if (!operand.isMethodCall) {
    return true;
  }
  return !operand.args().empty() && operand.args().front().kind() == Expr::Kind::Name;
}

bool classifyLeaf(const Expr &operand, const ChainScope &scope, TextKind &kindOut) {
  if (operand.kind() == Expr::Kind::StringLiteral) {
    kindOut = TextKind::Literal;
    return true;
  }
  if (isTextOfCall(operand)) {
    kindOut = TextKind::ViewValue;
    return true;
  }
  const bool operatorResult = operand.kind() == Expr::Kind::Call && operand.isMethodCall &&
                              operand.name().rfind("op", 0) == 0;
  if (!operatorResult && !hasReliableShape(operand)) {
    return false;
  }
  semantics::BindingInfo info;
  if (!inferBindingTypeForMonomorph(operand, scope.params, scope.locals, scope.allowMathBare, scope.ctx, info)) {
    return false;
  }
  std::string base = semantics::normalizeBindingTypeName(info.typeName);
  if (!base.empty() && base.front() != '/') {
    base = resolveNameToPath(base,
                             scope.namespacePrefix,
                             scopedImportAliasesForNamespace(scope.namespacePrefix, scope.ctx),
                             scope.ctx.sourceDefs);
  }
  if (base == StringPath) {
    kindOut = TextKind::StringValue;
    return true;
  }
  if (base == StringViewPath) {
    kindOut = TextKind::ViewValue;
    return true;
  }
  return false;
}

// Flattens the chain (text `+` is associative), keeping the order the parts are written in. False when a part is not
// text.
bool collectLeaves(const Expr &part, const ChainScope &scope, std::vector<TextLeaf> &leaves) {
  if (part.kind() == Expr::Kind::Call && !part.hasBodyArguments && part.bodyArguments().empty() &&
      part.templateArgs().empty() && !hasNamedCallArguments(part)) {
    const bool plainPlus = !part.isMethodCall && !part.isBinding && !part.isFieldAccess &&
                           part.name() == "plus" && part.args().size() == 2;
    const bool opPlus = part.isMethodCall && part.name() == "opPlus" && part.args().size() == 2;
    if (plainPlus || opPlus) {
      return collectLeaves(part.args()[0], scope, leaves) &&
             collectLeaves(part.args()[1], scope, leaves);
    }
    if (part.isMethodCall && part.name() == "opPlusMany" && !part.args().empty()) {
      TextKind first = TextKind::StringValue;
      if (!classifyLeaf(part.args()[0], scope, first)) {
        return false;
      }
      leaves.push_back(TextLeaf{part.args()[0], first, false});
      for (size_t i = 1; i < part.args().size(); ++i) {
        // The parts after the first are already views: a textOf(...) call, `x.view()` or a StringView value.
        const bool viewCall = part.args()[i].kind() == Expr::Kind::Call &&
                              part.args()[i].isMethodCall && part.args()[i].name() == "view";
        TextKind partKind = TextKind::StringValue;
        if (!viewCall && !isTextOfCall(part.args()[i]) &&
            (!classifyLeaf(part.args()[i], scope, partKind) || partKind != TextKind::ViewValue)) {
          return false;
        }
        leaves.push_back(TextLeaf{part.args()[i], TextKind::ViewValue, true});
      }
      return true;
    }
  }
  TextKind kind = TextKind::StringValue;
  if (!classifyLeaf(part, scope, kind)) {
    return false;
  }
  leaves.push_back(TextLeaf{part, kind, false});
  return true;
}

Expr makeCall(const std::string &name, const Expr &at, bool method) {
  Expr call;
  call.setKind(Expr::Kind::Call);
  call.setName(name);
  call.setSourceName(name);
  call.setNamespacePrefix(at.namespacePrefix());
  call.isMethodCall = method;
  call.sourceIsMethodCall = method;
  call.sourceLine = at.sourceLine;
  call.sourceColumn = at.sourceColumn;
  return call;
}

Expr viewOf(const TextLeaf &leaf) {
  if (leaf.viewed || leaf.kind == TextKind::ViewValue) {
    return leaf.expr;
  }
  Expr call = makeCall(leaf.kind == TextKind::Literal ? TextOfPath : "view", leaf.expr, leaf.kind != TextKind::Literal);
  call.mutableArgs().push_back(leaf.expr);
  call.mutableArgNames().push_back(std::nullopt);
  return call;
}

bool hasDefinition(const Context &ctx, const std::string &path) {
  return ctx.sourceDefs.count(path) > 0 || ctx.helperOverloads.count(path) > 0;
}

} // namespace

bool rewriteTextConcatChain(Expr &expr,
                            const std::string &namespacePrefix,
                            Context &ctx,
                            const LocalTypeMap &locals,
                            const std::vector<semantics::ParameterInfo> &params,
                            bool allowMathBare) {
  const ChainScope scope{namespacePrefix, ctx, locals, params, allowMathBare};
  std::vector<TextLeaf> leaves;
  if (!collectLeaves(expr, scope, leaves) || leaves.size() < 2) {
    return false;
  }
  bool anyLiteral = false;
  bool anyView = false;
  bool anyText = false;
  for (const TextLeaf &leaf : leaves) {
    anyLiteral = anyLiteral || leaf.kind == TextKind::Literal;
    anyView = anyView || leaf.kind == TextKind::ViewValue;
    anyText = anyText || leaf.kind != TextKind::Literal;
  }
  // A chain of only literals folds at compile time; a chain of only Strings is the String operators' own rule.
  if (!anyText || (!anyLiteral && !anyView)) {
    return false;
  }
  // The members live in the view module: ask for it and compile again when the program does not import it.
  if (!hasDefinition(ctx, std::string(StringViewPath) + "/opPlusMany") ||
      !hasDefinition(ctx, std::string(StringPath) + "/opPlusMany")) {
    requestStdlibModule(ViewModule);
    return false;
  }
  std::vector<Expr> args;
  args.reserve(leaves.size());
  const TextLeaf &first = leaves.front();
  args.push_back(first.kind == TextKind::StringValue && !first.viewed ? first.expr : viewOf(first));
  for (size_t i = 1; i < leaves.size(); ++i) {
    args.push_back(viewOf(leaves[i]));
  }
  if (expr.sourceName().empty()) {
    expr.setSourceName(expr.name());
  }
  expr.mutableArgs() = std::move(args);
  expr.mutableArgNames().assign(expr.args().size(), std::nullopt);
  expr.setName("opPlusMany");
  expr.isMethodCall = true;
  return true;
}

} // namespace primec
