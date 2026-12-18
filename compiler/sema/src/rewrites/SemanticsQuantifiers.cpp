#include "rewrites/SemanticsQuantifiers.h"

#include "helpers/SemanticsAstBuilders.h"

#include <string>
#include <utility>
#include <vector>

namespace primec::semantics {

namespace {

bool isQuantifierName(const std::string &name) {
  return name == "forall" || name == "exists";
}

Expr callAt(const std::string &name, std::vector<Expr> args, const Expr &at) {
  Expr expr;
  expr.setKind(Expr::Kind::Call);
  expr.setName(name);
  expr.setNamespacePrefix(at.namespacePrefix());
  expr.sourceLine = at.sourceLine;
  expr.sourceColumn = at.sourceColumn;
  expr.mutableArgNames().resize(args.size());
  expr.mutableArgs() = std::move(args);
  return expr;
}

Expr nameAt(const std::string &name, const Expr &at) {
  Expr expr = makeNameExpr(name);
  expr.sourceLine = at.sourceLine;
  expr.sourceColumn = at.sourceColumn;
  return expr;
}

// `[type mut] name{value}` at the position of `at`.
Expr bindingAt(
    const std::string &name, const std::string &type, bool isMutable, Expr value, const Expr &at) {
  Expr binding = makeTypeBinding(name, type, at.namespacePrefix(), isMutable);
  if (type == "auto") {
    // A binding without a type takes the type of its initializer.
    binding.mutableTransforms().erase(binding.mutableTransforms().begin());
  }
  binding.sourceLine = at.sourceLine;
  binding.sourceColumn = at.sourceColumn;
  binding.mutableArgs().push_back(std::move(value));
  binding.mutableArgNames().push_back(std::nullopt);
  return binding;
}

class QuantifierRewriter {
public:
  QuantifierRewriter(std::string &error, int &errorLine, int &errorColumn)
      : error_(error), errorLine_(errorLine), errorColumn_(errorColumn) {
  }

  bool rewriteAll(std::vector<Expr> &exprs) {
    for (Expr &expr : exprs) {
      if (!rewrite(expr)) {
        return false;
      }
    }
    return true;
  }

  bool rewrite(Expr &expr) {
    if (expr.kind() != Expr::Kind::Call) {
      return true;
    }
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (!rewrite(arg)) {
        return false;
      }
    }
    for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
      if (!rewrite(arg)) {
        return false;
      }
    }
    if (expr.name() == "__implies" && !expr.isMethodCall && !expr.isBinding &&
        expr.args().size() == 2) {
      // `a -> b` is `!a || b`; `b` runs only when `a` holds.
      Expr premise = std::move(expr.mutableArgs()[0]);
      Expr conclusion = std::move(expr.mutableArgs()[1]);
      Expr negated = callAt("not", {std::move(premise)}, expr);
      expr = callAt("or", {std::move(negated), std::move(conclusion)}, expr);
      return true;
    }
    if (!isQuantifierName(expr.name()) || expr.isMethodCall || expr.isBinding) {
      return true;
    }
    return rewriteQuantifier(expr);
  }

private:
  bool fail(const Expr &at, std::string message) {
    error_ = std::move(message);
    errorLine_ = at.sourceLine;
    errorColumn_ = at.sourceColumn;
    return false;
  }

  bool rewriteQuantifier(Expr &quantifier) {
    const std::string word = quantifier.name();
    if (quantifier.args().size() != 3 || quantifier.args()[0].kind() != Expr::Kind::Name ||
        !quantifier.hasBodyArguments || quantifier.bodyArguments().size() != 1) {
      return fail(quantifier,
                  word + " takes a range and one predicate: " + word +
                      "(k in low..high) { predicate }");
    }
    const std::string variable = quantifier.args()[0].name();
    Expr low = std::move(quantifier.mutableArgs()[1]);
    Expr high = std::move(quantifier.mutableArgs()[2]);
    Expr predicate = std::move(quantifier.mutableBodyArguments()[0]);
    const bool every = word == "forall";

    const size_t id = nextId_++;
    const std::string answer = "__quantifier_answer_" + std::to_string(id);
    const std::string end = "__quantifier_end_" + std::to_string(id);

    Expr stepBinding = bindingAt(variable, "auto", true, std::move(low), quantifier);
    Expr keepGoing =
        callAt("less_than", {nameAt(variable, quantifier), nameAt(end, quantifier)}, quantifier);
    Expr undecided = every ? nameAt(answer, quantifier)
                           : callAt("not", {nameAt(answer, quantifier)}, quantifier);
    Expr condition = callAt("and", {std::move(undecided), std::move(keepGoing)}, quantifier);
    Expr step = callAt("increment", {nameAt(variable, quantifier)}, quantifier);
    std::vector<Expr> bodyStatements;
    bodyStatements.push_back(
        callAt("assign", {nameAt(answer, quantifier), std::move(predicate)}, quantifier));
    Expr body = makeEnvelopeExpr("block", std::move(bodyStatements));
    body.setNamespacePrefix(quantifier.namespacePrefix());

    Expr loop = callAt("for", {}, quantifier);
    loop.mutableArgs().push_back(std::move(stepBinding));
    loop.mutableArgs().push_back(std::move(condition));
    loop.mutableArgs().push_back(std::move(step));
    loop.mutableArgs().push_back(std::move(body));
    loop.mutableArgNames().resize(4);

    std::vector<Expr> statements;
    statements.push_back(bindingAt(end, "auto", false, std::move(high), quantifier));
    statements.push_back(bindingAt(answer, "bool", true, makeBoolLiteralExpr(every), quantifier));
    statements.push_back(std::move(loop));
    statements.push_back(nameAt(answer, quantifier));
    Expr block = makeEnvelopeExpr("block", std::move(statements));
    block.setNamespacePrefix(quantifier.namespacePrefix());
    block.sourceLine = quantifier.sourceLine;
    block.sourceColumn = quantifier.sourceColumn;
    quantifier = std::move(block);
    return true;
  }

  std::string &error_;
  int &errorLine_;
  int &errorColumn_;
  size_t nextId_ = 0;
};

} // namespace

bool rewriteQuantifiers(Program &program, std::string &error, int &errorLine, int &errorColumn) {
  QuantifierRewriter rewriter(error, errorLine, errorColumn);
  for (Definition &def : program.definitions) {
    if (!rewriter.rewriteAll(def.statements)) {
      return false;
    }
    if (def.returnExpr.has_value() && !rewriter.rewrite(*def.returnExpr)) {
      return false;
    }
  }
  for (Execution &exec : program.executions) {
    if (!rewriter.rewriteAll(exec.bodyArguments)) {
      return false;
    }
  }
  return true;
}

} // namespace primec::semantics
