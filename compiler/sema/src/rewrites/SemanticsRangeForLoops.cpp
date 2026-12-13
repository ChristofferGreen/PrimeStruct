#include "rewrites/SemanticsRangeForLoops.h"

#include "helpers/SemanticsAstBuilders.h"
#include "helpers/SemanticsHelpers.h"

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace primec::semantics {

namespace {

// The parser's shape for `for([T] item : items) { ... }`: the element binding, the collection and the
// body, where the index loop has three slots and the body.
bool isRangeForCall(const Expr &expr) {
  return expr.name() == "for" && !expr.isMethodCall && expr.args().size() == 3 &&
         expr.args()[0].isBinding && expr.args()[0].args().empty() &&
         expr.args()[2].kind() == Expr::Kind::Call && expr.args()[2].hasBodyArguments;
}

// A name or a field path (`items`, `this.todos`): reading it again has no effect, so the loop reads it in
// place instead of copying the collection.
bool isPlace(const Expr &expr) {
  if (expr.kind() == Expr::Kind::Name) {
    return true;
  }
  return expr.kind() == Expr::Kind::Call && expr.isFieldAccess && expr.args().size() == 1 &&
         isPlace(expr.args()[0]);
}

bool samePlace(const Expr &left, const Expr &right) {
  if (left.kind() != right.kind() || left.name() != right.name()) {
    return false;
  }
  if (left.kind() == Expr::Kind::Name) {
    return true;
  }
  return left.isFieldAccess && right.isFieldAccess && left.args().size() == 1 &&
         right.args().size() == 1 && samePlace(left.args()[0], right.args()[0]);
}

std::string placeText(const Expr &place) {
  if (place.kind() == Expr::Kind::Name) {
    return place.name();
  }
  return placeText(place.args()[0]) + "." + place.name();
}

bool changesCount(std::string_view name) {
  return name == "push" || name == "pop" || name == "clear" || name == "insert" ||
         name == "remove_at" || name == "remove_swap" || name == "erase" || name == "resize" ||
         name == "reserve" || name == "append" || name == "assign";
}

// The first call in `expr` that changes the count of `place`: a count-changing method or call whose
// receiver is the place, or an assignment to it.
bool findCountChange(const Expr &expr, const Expr &place, std::string &callName) {
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  if (changesCount(expr.name()) && !expr.args().empty() && isPlace(expr.args()[0]) &&
      samePlace(expr.args()[0], place)) {
    callName = expr.name();
    return true;
  }
  for (const auto &arg : expr.args()) {
    if (findCountChange(arg, place, callName)) {
      return true;
    }
  }
  for (const auto &arg : expr.bodyArguments()) {
    if (findCountChange(arg, place, callName)) {
      return true;
    }
  }
  return false;
}

void substituteElementIn(Expr &expr, const std::string &name, const Expr &element);

// True when `expr` names `name` or a field, element or method result reached from it (`item`, `item.done`).
bool isRootedAt(const Expr &expr, const std::string &name) {
  if (expr.kind() == Expr::Kind::Name) {
    return expr.name() == name;
  }
  return expr.kind() == Expr::Kind::Call && (expr.isFieldAccess || expr.name() == "at") &&
         !expr.args().empty() && isRootedAt(expr.args()[0], name);
}

// The first assignment, increment or decrement in `expr` whose target is reached from `name`, up to a binding
// of the same name, which hides it.
bool findElementWrite(const Expr &expr, const std::string &name, std::string &callName) {
  if (expr.kind() != Expr::Kind::Call) {
    return false;
  }
  if (expr.isBinding && expr.name() == name) {
    return false;
  }
  if ((expr.name() == "assign" || expr.name() == "increment" || expr.name() == "decrement") &&
      !expr.args().empty() && isRootedAt(expr.args()[0], name)) {
    callName = expr.name();
    return true;
  }
  for (const auto &arg : expr.args()) {
    if (findElementWrite(arg, name, callName)) {
      return true;
    }
  }
  for (const auto &arg : expr.bodyArguments()) {
    if (findElementWrite(arg, name, callName)) {
      return true;
    }
  }
  return false;
}

// Replaces each read of `name` with `element`, up to a binding of the same name, which hides it for the
// statements after it.
void substituteElement(std::vector<Expr> &statements,
                       const std::string &name,
                       const Expr &element) {
  for (auto &statement : statements) {
    if (statement.isBinding && statement.name() == name) {
      for (auto &arg : statement.mutableArgsSpan()) {
        substituteElementIn(arg, name, element);
      }
      return;
    }
    substituteElementIn(statement, name, element);
  }
}

void substituteElementIn(Expr &expr, const std::string &name, const Expr &element) {
  if (expr.kind() == Expr::Kind::Name) {
    if (expr.name() == name) {
      const int line = expr.sourceLine;
      const int column = expr.sourceColumn;
      expr = element;
      expr.sourceLine = line;
      expr.sourceColumn = column;
    }
    return;
  }
  if (expr.kind() != Expr::Kind::Call) {
    return;
  }
  for (auto &arg : expr.mutableArgsSpan()) {
    substituteElementIn(arg, name, element);
  }
  if (expr.hasBodyArguments) {
    substituteElement(expr.mutableBodyArguments(), name, element);
  }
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

class RangeForRewriter {
public:
  RangeForRewriter(std::string &error, int &errorLine, int &errorColumn)
      : error_(error), errorLine_(errorLine), errorColumn_(errorColumn) {
  }

  bool rewriteAll(std::vector<Expr> &exprs) {
    for (auto &expr : exprs) {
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
    for (auto &arg : expr.mutableArgsSpan()) {
      if (!rewrite(arg)) {
        return false;
      }
    }
    for (auto &arg : expr.mutableBodyArgumentsSpan()) {
      if (!rewrite(arg)) {
        return false;
      }
    }
    if (!isRangeForCall(expr)) {
      return true;
    }
    return rewriteLoop(expr);
  }

private:
  bool fail(const Expr &loop, std::string message) {
    error_ = std::move(message);
    errorLine_ = loop.sourceLine;
    errorColumn_ = loop.sourceColumn;
    return false;
  }

  // Checks the element binding: it needs a type, and it names the element itself, so a reference or
  // pointer type is refused.
  bool checkElement(const Expr &loop, const Expr &element, bool &isMutable, std::string &typeText) {
    bool hasType = false;
    for (const auto &transform : element.transforms()) {
      if (transform.name == "mut") {
        isMutable = true;
      } else if (!isBindingAuxTransformName(transform.name)) {
        hasType = true;
        typeText = transform.name;
        if (!transform.templateArgs.empty()) {
          typeText += "<" + joinTemplateArgs(transform.templateArgs) + ">";
        }
        if (transform.name == "Reference" || transform.name == "Pointer") {
          return fail(
              loop,
              "range for element `" + element.name() +
                  "` takes the element type; write [T mut] to write through to the element");
        }
      }
    }
    if (!hasType) {
      return fail(loop,
                  "range for element `" + element.name() + "` requires an element type: for([T] " +
                      element.name() + " : items)");
    }
    return true;
  }

  bool rewriteLoop(Expr &loop) {
    Expr element = std::move(loop.mutableArgs()[0]);
    Expr collection = std::move(loop.mutableArgs()[1]);
    Expr body = std::move(loop.mutableArgs()[2]);

    bool isMutable = false;
    std::string elementType;
    if (!checkElement(loop, element, isMutable, elementType)) {
      return false;
    }

    const size_t loopId = nextLoopId_++;
    const std::string indexName = "__range_for_index_" + std::to_string(loopId);
    std::optional<Expr> hiddenRange;
    Expr range;
    Transform elementFact;
    elementFact.name = RangeForElementTransformName;
    elementFact.templateArgs.push_back(elementType);
    elementFact.arguments.push_back(element.name());
    elementFact.arguments.push_back(isPlace(collection) ? placeText(collection)
                                                        : std::string("the collection"));
    elementFact.sourceLine = loop.sourceLine;
    elementFact.sourceColumn = loop.sourceColumn;
    if (isPlace(collection)) {
      std::string callName;
      for (const auto &statement : body.bodyArguments()) {
        if (findCountChange(statement, collection, callName)) {
          return fail(loop,
                      "range for body changes the count of `" + placeText(collection) + "` with `" +
                          callName + "`; walk it with an index loop instead");
        }
      }
      range = std::move(collection);
    } else {
      // Any other expression is evaluated once, into a hidden local.
      const std::string rangeName = "__range_for_items_" + std::to_string(loopId);
      Expr rangeBinding;
      rangeBinding.setKind(Expr::Kind::Call);
      rangeBinding.isBinding = true;
      rangeBinding.setName(rangeName);
      rangeBinding.setNamespacePrefix(loop.namespacePrefix());
      // The local-auto facts are keyed by the position of the binding in its scope, and the index binding sits at the
      // position of the loop: the hidden range takes the position of the expression it holds.
      const bool collectionHasPosition = collection.sourceLine > 0 && collection.sourceColumn > 0;
      rangeBinding.sourceLine = collectionHasPosition ? collection.sourceLine : loop.sourceLine;
      rangeBinding.sourceColumn =
          collectionHasPosition ? collection.sourceColumn : loop.sourceColumn;
      rangeBinding.mutableArgs().push_back(std::move(collection));
      rangeBinding.mutableArgNames().push_back(std::nullopt);
      hiddenRange = std::move(rangeBinding);
      range = nameAt(rangeName, loop);
    }

    if (!isMutable) {
      std::string writeName;
      for (const auto &statement : body.bodyArguments()) {
        if (findElementWrite(statement, element.name(), writeName)) {
          return fail(loop,
                      "range for element `" + element.name() + "` is not mutable (`" + writeName +
                          "`); write [T mut] " + element.name() + " to write the element");
        }
      }
    }
    // The element is read in place, so the body copies nothing it only reads.
    Expr elementRead = callAt("at", {range, nameAt(indexName, loop)}, loop);
    std::vector<Expr> statements = std::move(body.mutableBodyArguments());
    substituteElement(statements, element.name(), elementRead);
    body.mutableBodyArguments() = std::move(statements);

    Expr index = makeTypeBinding(indexName, "i32", loop.namespacePrefix(), true);
    index.sourceLine = loop.sourceLine;
    index.sourceColumn = loop.sourceColumn;
    index.mutableArgs().push_back(makeI32LiteralExpr(0));
    index.mutableArgNames().push_back(std::nullopt);
    Expr count = callAt("count", {range}, loop);
    count.isMethodCall = true;
    Expr condition = callAt("less_than", {nameAt(indexName, loop), std::move(count)}, loop);
    Expr step = callAt("increment", {nameAt(indexName, loop)}, loop);

    Expr indexLoop = callAt("for", {}, loop);
    indexLoop.mutableTransforms() = std::move(loop.mutableTransforms());
    indexLoop.mutableTransforms().push_back(std::move(elementFact));
    indexLoop.mutableArgs().push_back(std::move(index));
    indexLoop.mutableArgs().push_back(std::move(condition));
    indexLoop.mutableArgs().push_back(std::move(step));
    indexLoop.mutableArgs().push_back(std::move(body));
    indexLoop.mutableArgNames().resize(4);

    if (!hiddenRange.has_value()) {
      loop = std::move(indexLoop);
      return true;
    }
    std::vector<Expr> blockStatements;
    blockStatements.push_back(std::move(*hiddenRange));
    blockStatements.push_back(std::move(indexLoop));
    Expr block = makeEnvelopeExpr("block", std::move(blockStatements));
    block.setNamespacePrefix(loop.namespacePrefix());
    block.sourceLine = loop.sourceLine;
    block.sourceColumn = loop.sourceColumn;
    loop = std::move(block);
    return true;
  }

  std::string &error_;
  int &errorLine_;
  int &errorColumn_;
  size_t nextLoopId_ = 0;
};

} // namespace

bool rewriteRangeForLoops(Program &program, std::string &error, int &errorLine, int &errorColumn) {
  RangeForRewriter rewriter(error, errorLine, errorColumn);
  for (auto &def : program.definitions) {
    if (!rewriter.rewriteAll(def.statements)) {
      return false;
    }
    if (def.returnExpr.has_value() && !rewriter.rewrite(*def.returnExpr)) {
      return false;
    }
  }
  for (auto &exec : program.executions) {
    if (!rewriter.rewriteAll(exec.bodyArguments)) {
      return false;
    }
  }
  return true;
}

} // namespace primec::semantics
