#include "rewrites/SemanticsQuantifiers.h"

#include "helpers/SemanticsAstBuilders.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/semantics/SemanticsValidateTransforms.h"

#include <algorithm>
#include <memory>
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

// True when the expression holds a quantifier or an implication, the two things that make a contract clause an
// expression and not one comparison.
bool holdsQuantifierOrImplication(const Expr &expr) {
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  if (!expr.isMethodCall && !expr.isBinding &&
      (isQuantifierName(expr.name()) || expr.name() == "__implies")) {
    return true;
  }
  for (const Expr &arg : expr.args()) {
    if (holdsQuantifierOrImplication(arg)) {
      return true;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (holdsQuantifierOrImplication(arg)) {
      return true;
    }
  }
  return false;
}

// The type a definition names in `return<T>` or as its single type transform (`[i32]`), or empty. The contract
// rewrite runs before `single_type_to_return`, so the short spelling is read through the same rule here.
std::string returnTypeText(const Definition &def) {
  std::vector<Transform> transforms = def.transforms;
  std::string ignored;
  if (!applySingleTypeToReturn(transforms, true, def.fullPath, ignored)) {
    transforms = def.transforms;
  }
  for (const Transform &transform : transforms) {
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      return transform.templateArgs.front();
    }
  }
  return {};
}

// The function a clause becomes: it takes the parameters of `def` (without `copy` and `move`, so the check only
// borrows them) and `result` for an `ensure`, has no effects and returns the clause as a `bool`.
Definition
makeContractCheckDefinition(const Definition &def, const ContractClause &clause, Expr body) {
  Definition check;
  check.name = clause.checkPath.substr(clause.checkPath.rfind('/') + 1);
  check.fullPath = clause.checkPath;
  check.namespacePrefix = def.namespacePrefix;
  check.sourceLine = clause.sourceLine;
  check.sourceColumn = clause.sourceColumn;
  Transform returnsBool;
  returnsBool.name = "return";
  returnsBool.templateArgs = {"bool"};
  Transform noEffects;
  noEffects.name = "effects";
  // `effects(none)` is an `effects` transform with an empty set.
  check.transforms = {returnsBool, noEffects};
  for (const Expr &parameter : def.parameters) {
    Expr copy = parameter;
    auto &transforms = copy.mutableTransforms();
    transforms.erase(
        std::remove_if(transforms.begin(),
                       transforms.end(),
                       [](const Transform &t) { return t.name == "copy" || t.name == "move"; }),
        transforms.end());
    check.parameters.push_back(std::move(copy));
  }
  if (clause.postcondition) {
    check.parameters.push_back(
        makeTypeBinding("result", returnTypeText(def), def.namespacePrefix, false));
  }
  Expr returned = callAt("return", {body}, body);
  check.statements.push_back(std::move(returned));
  check.returnExpr = std::move(body);
  check.hasReturnStatement = true;
  return check;
}

// A clause that is a boolean combination (`a && b`, `a || b`, `!a`) is an expression too: the comparison grammar of
// `require` and `ensure` takes one comparison, and the combination is checked by a generated function.
bool isBooleanCombination(const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && !expr.isMethodCall && !expr.isBinding &&
         (expr.name() == "and" || expr.name() == "or" || expr.name() == "not");
}

// Moves the `require(...)` and `ensure(...)` arguments that are expressions out of the transforms of a definition:
// each is parsed, its quantifiers and implications are rewritten, and it becomes a generated check function
// (`ContractClause`) that every later pass and backend sees as a plain definition. A comparison stays text in the
// transform. The generated definitions go to `generated`.
bool extractContractClauses(Definition &def,
                            QuantifierRewriter &rewriter,
                            std::vector<Definition> &generated,
                            std::string &error,
                            int &errorLine,
                            int &errorColumn) {
  for (Transform &transform : def.transforms) {
    if (transform.name != "require" && transform.name != "ensure") {
      continue;
    }
    std::vector<std::string> kept;
    for (const std::string &argument : transform.arguments) {
      Lexer lexer(argument);
      Parser parser(lexer.tokenize());
      Expr parsed;
      std::string parseError;
      if (!parser.parseExpression(parsed, def.namespacePrefix, parseError) ||
          !(holdsQuantifierOrImplication(parsed) || isBooleanCombination(parsed))) {
        kept.push_back(argument);
        continue;
      }
      ContractClause clause;
      clause.postcondition = transform.name == "ensure";
      clause.text = argument;
      clause.sourceLine = transform.sourceLine > 0 ? transform.sourceLine : def.sourceLine;
      clause.sourceColumn = transform.sourceColumn > 0 ? transform.sourceColumn : def.sourceColumn;
      errorLine = clause.sourceLine;
      errorColumn = clause.sourceColumn;
      if (clause.postcondition && returnTypeText(def).empty()) {
        error = "ensure clause with a quantifier or `->` needs a return type on " + def.fullPath +
                ": " + argument;
        return false;
      }
      clause.checkPath =
          def.fullPath + "__" + transform.name + "_clause_" + std::to_string(generated.size());
      parsed.sourceLine = clause.sourceLine;
      parsed.sourceColumn = clause.sourceColumn;
      if (!rewriter.rewrite(parsed)) {
        return false;
      }
      for (const Expr &parameter : def.parameters) {
        clause.argumentNames.push_back(parameter.name());
      }
      if (clause.postcondition) {
        clause.argumentNames.push_back("result");
      }
      generated.push_back(makeContractCheckDefinition(def, clause, std::move(parsed)));
      def.contractClauses.push_back(std::move(clause));
    }
    transform.arguments = std::move(kept);
  }
  return true;
}

} // namespace

bool rewriteQuantifiers(Program &program, std::string &error, int &errorLine, int &errorColumn) {
  QuantifierRewriter rewriter(error, errorLine, errorColumn);
  std::vector<Definition> generated;
  for (Definition &def : program.definitions) {
    // A template keeps its clause text: each instance takes it after monomorphization, with the template arguments
    // substituted (rewriteInstanceContractClauses).
    if (def.templateArgs.empty() &&
        !extractContractClauses(def, rewriter, generated, error, errorLine, errorColumn)) {
      return false;
    }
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
  for (Definition &check : generated) {
    program.definitions.push_back(std::move(check));
  }
  return true;
}

bool rewriteInstanceContractClauses(Program &program,
                                    std::string &error,
                                    int &errorLine,
                                    int &errorColumn) {
  QuantifierRewriter rewriter(error, errorLine, errorColumn);
  std::vector<Definition> generated;
  for (Definition &def : program.definitions) {
    if (def.templateArgs.empty() && !def.instanceOfTemplate.empty() &&
        !extractContractClauses(def, rewriter, generated, error, errorLine, errorColumn)) {
      return false;
    }
  }
  for (Definition &check : generated) {
    program.definitions.push_back(std::move(check));
  }
  return true;
}

} // namespace primec::semantics
