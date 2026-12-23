#include "rewrites/SemanticsProofFrame.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"

#include <algorithm>
#include <string_view>

namespace primec::semantics {

bool hasTransformNamed(const std::vector<Transform> &transforms, std::string_view name) {
  return std::any_of(transforms.begin(), transforms.end(), [&](const Transform &transform) {
    return transform.name == name;
  });
}

const Transform *findTransformNamed(const std::vector<Transform> &transforms,
                                    std::string_view name) {
  for (const Transform &transform : transforms) {
    if (transform.name == name) {
      return &transform;
    }
  }
  return nullptr;
}

size_t countTransformsNamed(const std::vector<Transform> &transforms, std::string_view name) {
  return static_cast<size_t>(
      std::count_if(transforms.begin(), transforms.end(), [&](const Transform &transform) {
        return transform.name == name;
      }));
}

bool isGhostBinding(const Expr &expr) {
  return expr.isCall() && expr.isBinding && hasTransformNamed(expr.transforms(), "ghost");
}

bool isAssignmentName(const std::string &name) {
  return name == "assign" || name == "increment" || name == "decrement";
}

// The name a place is rooted at: `n`, `n.field`, `n[i]`; empty for anything else.
std::string placeRoot(const Expr &place) {
  if (place.isName()) {
    return place.name();
  }
  if (!place.isCall() || place.args().empty()) {
    return std::string();
  }
  if (place.isFieldAccess || place.name() == "at" || place.name() == "at_unsafe") {
    return placeRoot(place.args().front());
  }
  return std::string();
}

namespace {

bool hasTransform(const std::vector<Transform> &transforms, std::string_view name) {
  return std::any_of(transforms.begin(), transforms.end(), [&](const Transform &transform) {
    return transform.name == name;
  });
}

bool isVoidReturn(const Definition &def) {
  for (const Transform &transform : def.transforms) {
    if (transform.name == "void") {
      return true;
    }
    if (transform.name == "return" && transform.templateArgs.size() == 1 &&
        transform.templateArgs.front() == "void") {
      return true;
    }
  }
  return false;
}

std::string modifiesRoot(const Expr &place) {
  if (place.isName()) {
    return place.name();
  }
  if (!place.isCall() || place.args().empty()) {
    return std::string();
  }
  if (place.isFieldAccess || place.name() == "at" || place.name() == "at_unsafe" ||
      place.name() == "dereference") {
    return modifiesRoot(place.args().front());
  }
  return std::string();
}

bool isValidModifiesPlace(const Expr &place) {
  if (place.isName()) {
    return true;
  }
  if (!place.isCall() || place.args().empty()) {
    return false;
  }
  if (place.isFieldAccess) {
    return isValidModifiesPlace(place.args().front());
  }
  if (place.name() == "dereference" && place.args().size() == 1) {
    return isValidModifiesPlace(place.args().front());
  }
  if ((place.name() == "at" || place.name() == "at_unsafe") && place.args().size() == 2) {
    return isValidModifiesPlace(place.args().front());
  }
  return false;
}

bool failAt(int line,
            int column,
            std::string message,
            std::string &error,
            int &errorLine,
            int &errorColumn) {
  error = std::move(message);
  errorLine = line;
  errorColumn = column;
  return false;
}

bool parseClauseExpr(const std::string &text, const std::string &prefix, Expr &out) {
  Lexer lexer(text);
  Parser parser(lexer.tokenize());
  std::string parseError;
  return parser.parseExpression(out, prefix, parseError);
}

} // namespace

bool isExclusiveMutRefParam(const Expr &parameter) {
  return hasTransform(parameter.transforms(), "Reference") &&
         hasTransform(parameter.transforms(), "mut");
}

bool hasExclusiveMutRefParam(const Definition &def) {
  return std::any_of(def.parameters.begin(), def.parameters.end(), isExclusiveMutRefParam);
}

bool mentionsOldCall(const Expr &expr) {
  if (!expr.isCall()) {
    return false;
  }
  if (!expr.isBinding && !expr.isMethodCall && !expr.isFieldAccess && expr.name() == "old") {
    return true;
  }
  for (const Expr &arg : expr.args()) {
    if (mentionsOldCall(arg)) {
      return true;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (mentionsOldCall(arg)) {
      return true;
    }
  }
  return false;
}

bool validateOldUsage(const Expr &expr,
                      bool allowed,
                      const std::string &context,
                      std::string &error,
                      int &errorLine,
                      int &errorColumn) {
  if (!expr.isCall()) {
    return true;
  }
  if (!expr.isBinding && !expr.isMethodCall && !expr.isFieldAccess && expr.name() == "old") {
    if (!allowed) {
      return failAt(expr.sourceLine,
                    expr.sourceColumn,
                    "old(...) is not allowed in " + context +
                        "; use old(...) in ensure, invariant, or assert",
                    error,
                    errorLine,
                    errorColumn);
    }
    if (expr.args().size() != 1 || !expr.templateArgs().empty() || expr.hasBodyArguments ||
        !expr.bodyArguments().empty()) {
      return failAt(expr.sourceLine,
                    expr.sourceColumn,
                    "old takes exactly one expression: old(expr)",
                    error,
                    errorLine,
                    errorColumn);
    }
    return validateOldUsage(expr.args().front(), false, "old(...)", error, errorLine, errorColumn);
  }
  for (const Expr &arg : expr.args()) {
    if (!validateOldUsage(arg, allowed, context, error, errorLine, errorColumn)) {
      return false;
    }
  }
  for (const Expr &arg : expr.bodyArguments()) {
    if (!validateOldUsage(arg, allowed, context, error, errorLine, errorColumn)) {
      return false;
    }
  }
  return true;
}

void stripOldCalls(Expr &expr) {
  if (!expr.isCall()) {
    return;
  }
  if (!expr.isBinding && !expr.isMethodCall && !expr.isFieldAccess && expr.name() == "old" &&
      expr.args().size() == 1) {
    Expr inner = std::move(expr.mutableArgs().front());
    stripOldCalls(inner);
    expr = std::move(inner);
    return;
  }
  for (Expr &arg : expr.mutableArgsSpan()) {
    stripOldCalls(arg);
  }
  for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
    stripOldCalls(arg);
  }
}

bool lowerModifiesAndContracts(
    Definition &def,
    const std::vector<Transform> &modifiesTransforms,
    bool hasProve,
    const std::function<void(const std::string &, const std::string &, int, int)> &recordFn,
    std::string &error,
    int &errorLine,
    int &errorColumn) {
  for (const Transform &modifies : modifiesTransforms) {
    if (!modifies.templateArgs.empty() || modifies.arguments.empty()) {
      return failAt(modifies.sourceLine,
                    modifies.sourceColumn,
                    "modifies takes one or more target places: modifies(...)",
                    error,
                    errorLine,
                    errorColumn);
    }
    for (const std::string &argument : modifies.arguments) {
      Expr parsed;
      if (!parseClauseExpr(argument, def.namespacePrefix, parsed)) {
        return failAt(modifies.sourceLine,
                      modifies.sourceColumn,
                      "modifies argument is not an expression: " + argument,
                      error,
                      errorLine,
                      errorColumn);
      }
      if (!isValidModifiesPlace(parsed)) {
        return failAt(modifies.sourceLine,
                      modifies.sourceColumn,
                      "modifies target must be a parameter, field, element, or range: " + argument,
                      error,
                      errorLine,
                      errorColumn);
      }
      const std::string root = modifiesRoot(parsed);
      const auto paramIt = std::find_if(def.parameters.begin(),
                                        def.parameters.end(),
                                        [&](const Expr &p) { return p.name() == root; });
      if (paramIt == def.parameters.end() && root != "this") {
        return failAt(modifies.sourceLine,
                      modifies.sourceColumn,
                      "modifies target must refer to a parameter of " + def.fullPath + ": " +
                          argument,
                      error,
                      errorLine,
                      errorColumn);
      }
      if (paramIt != def.parameters.end() && !isExclusiveMutRefParam(*paramIt)) {
        return failAt(modifies.sourceLine,
                      modifies.sourceColumn,
                      "modifies target must be an exclusive Reference<T> mut parameter: " +
                          argument,
                      error,
                      errorLine,
                      errorColumn);
      }
      recordFn("modifies", argument, modifies.sourceLine, modifies.sourceColumn);
    }
  }

  const bool framedVoidEnsure = isVoidReturn(def) && (!modifiesTransforms.empty() ||
                                                      (hasProve && hasExclusiveMutRefParam(def)));
  std::vector<Transform> kept;
  kept.reserve(def.transforms.size());
  for (Transform &transform : def.transforms) {
    if (transform.name == "require") {
      for (const std::string &argument : transform.arguments) {
        Expr parsed;
        if (parseClauseExpr(argument, def.namespacePrefix, parsed) && mentionsOldCall(parsed)) {
          return failAt(transform.sourceLine,
                        transform.sourceColumn,
                        "old(...) is not allowed in require; require already refers to entry state",
                        error,
                        errorLine,
                        errorColumn);
        }
      }
      kept.push_back(std::move(transform));
      continue;
    }
    if (transform.name == "ensure") {
      std::vector<std::string> runtimeArgs;
      for (const std::string &argument : transform.arguments) {
        Expr parsed;
        const bool parsedOk = parseClauseExpr(argument, def.namespacePrefix, parsed);
        const bool hasOld = parsedOk && mentionsOldCall(parsed);
        if (hasOld) {
          parsed.sourceLine = transform.sourceLine;
          parsed.sourceColumn = transform.sourceColumn;
          if (!validateOldUsage(parsed, true, "ensure", error, errorLine, errorColumn)) {
            return false;
          }
        }
        if (hasOld || framedVoidEnsure) {
          recordFn("ensure", argument, transform.sourceLine, transform.sourceColumn);
          continue;
        }
        runtimeArgs.push_back(argument);
      }
      if (!runtimeArgs.empty()) {
        transform.arguments = std::move(runtimeArgs);
        kept.push_back(std::move(transform));
      }
      continue;
    }
    kept.push_back(std::move(transform));
  }
  def.transforms = std::move(kept);
  return true;
}

} // namespace primec::semantics
