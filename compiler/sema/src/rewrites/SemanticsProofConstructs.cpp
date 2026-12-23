#include "rewrites/SemanticsProofConstructs.h"
#include "rewrites/SemanticsProofFrame.h"

#include "helpers/SemanticsHelpers.h"
#include "rewrites/SemanticsProofSites.h"

#include "helpers/SemanticsAstBuilders.h"
#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/frontend/StringLiteral.h"
#include "primec/semantics/PurityAssertions.h"
#include "primec/semantics/StructLikeDefinition.h"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace primec::semantics {

namespace {

constexpr int ImpureLevel = 2; // PurityLevel::MutatesArguments and worse

std::string trimmed(const std::string &text) {
  size_t begin = 0;
  size_t end = text.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
    ++begin;
  }
  while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
    --end;
  }
  return text.substr(begin, end - begin);
}

// Canonical call form of an expression, for `Program::proofAnnotations`.
void appendText(std::string &out, const Expr &expr);

void appendArgs(std::string &out, const Expr &expr, size_t first) {
  for (size_t i = first; i < expr.args().size(); ++i) {
    if (i > first) {
      out += ", ";
    }
    appendText(out, expr.args()[i]);
  }
}

void appendText(std::string &out, const Expr &expr) {
  switch (expr.kind()) {
  case Expr::Kind::Literal:
    out += expr.isUnsigned ? std::to_string(expr.literalValue())
                           : std::to_string(static_cast<int64_t>(expr.literalValue()));
    if (!expr.hasImplicitSuffix) {
      out += expr.integerTypeName();
    }
    return;
  case Expr::Kind::BoolLiteral:
    out += expr.boolValue ? "true" : "false";
    return;
  case Expr::Kind::FloatLiteral:
    out += expr.floatValue();
    return;
  case Expr::Kind::StringLiteral:
    out += expr.stringValue();
    return;
  case Expr::Kind::Name:
    out += expr.name();
    return;
  case Expr::Kind::Call:
    break;
  }
  if ((expr.isMethodCall || expr.isFieldAccess) && !expr.args().empty()) {
    appendText(out, expr.args().front());
    out += "." + expr.name();
    if (expr.isFieldAccess) {
      return;
    }
    out += "(";
    appendArgs(out, expr, 1);
    out += ")";
  } else {
    out += expr.name();
    if (!expr.templateArgs().empty()) {
      out += "<";
      for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
        out += (i > 0 ? ", " : "") + expr.templateArgs()[i];
      }
      out += ">";
    }
    out += expr.isBinding ? "{" : "(";
    appendArgs(out, expr, 0);
    out += expr.isBinding ? "}" : ")";
  }
  if (expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    out += " { ";
    for (size_t i = 0; i < expr.bodyArguments().size(); ++i) {
      if (i > 0) {
        out += "; ";
      }
      appendText(out, expr.bodyArguments()[i]);
    }
    out += " }";
  }
}

std::string exprText(const Expr &expr) {
  std::string out;
  appendText(out, expr);
  return out;
}

// Gives every node of a predicate parsed from the text of a transform argument the position of that transform, so a
// diagnostic about it points at the `invariant` or `decreases` that holds it; an integer literal takes the type its
// context asks for (the text printer wrote the `i32` suffix that the source did not).
void relocate(Expr &expr, int line, int column) {
  expr.sourceLine = line;
  expr.sourceColumn = column;
  if (expr.isLiteral() && expr.intWidth == 32 && !expr.isUnsigned) {
    expr.hasImplicitSuffix = true;
  }
  for (Expr &arg : expr.mutableArgsSpan()) {
    relocate(arg, line, column);
  }
  for (Expr &arg : expr.mutableBodyArgumentsSpan()) {
    relocate(arg, line, column);
  }
}

// `[ghost bool] name{predicate}`.
Expr makeGhostPredicate(const std::string &name,
                        Expr predicate,
                        const std::string &namespacePrefix,
                        int line,
                        int column) {
  Expr binding = makeTypeBinding(name, "bool", namespacePrefix, false);
  Transform ghost;
  ghost.name = "ghost";
  ghost.phase = TransformPhase::Semantic;
  ghost.sourceLine = line;
  ghost.sourceColumn = column;
  binding.mutableTransforms().insert(binding.mutableTransforms().begin(), std::move(ghost));
  binding.sourceLine = line;
  binding.sourceColumn = column;
  binding.mutableArgs().push_back(std::move(predicate));
  binding.mutableArgNames().push_back(std::nullopt);
  return binding;
}

class Lowerer {
public:
  Lowerer(Program &program, std::string &error, int &errorLine, int &errorColumn)
      : program_(program), error_(error), errorLine_(errorLine), errorColumn_(errorColumn) {
  }

  bool run() {
    for (const Definition &def : program_.definitions) {
      if (def.name == "assert" || def.name == "assume") {
        userDefined_.insert(def.name);
      }
    }
    propagateNamespacePolicy();
    for (Definition &def : program_.definitions) {
      if (!lowerDefinition(def)) {
        return false;
      }
    }
    for (Execution &exec : program_.executions) {
      if (!checkTransforms(exec.transforms, "execution")) {
        return false;
      }
    }
    return true;
  }

private:
  bool fail(int line, int column, std::string message) {
    error_ = std::move(message);
    errorLine_ = line;
    errorColumn_ = column;
    return false;
  }

  bool failAt(const Expr &at, std::string message) {
    return fail(at.sourceLine, at.sourceColumn, std::move(message));
  }

  bool failAt(const Transform &at, std::string message) {
    return fail(at.sourceLine, at.sourceColumn, std::move(message));
  }

  bool isFunctionLike(const Definition &def) const {
    return !hasTransformNamed(def.transforms, "namespace") && !isStructLikeDefinition(def) &&
           !hasTransformNamed(def.transforms, "sum") &&
           !hasTransformNamed(def.transforms, "test") &&
           !hasTransformNamed(def.transforms, "extern") && !def.isGeneratedLambdaClosure;
  }

  // `[namespace pure prove]` puts `[pure prove]` on every function of the namespace and of the namespaces below it;
  // the namespace itself keeps neither (a namespace is not a function).
  void propagateNamespacePolicy() {
    for (size_t index = 0; index < program_.definitions.size(); ++index) {
      Definition &space = program_.definitions[index];
      if (!hasTransformNamed(space.transforms, "namespace")) {
        continue;
      }
      const Transform *prove = findTransformNamed(space.transforms, "prove");
      if (prove == nullptr) {
        continue;
      }
      const Transform proveCopy = *prove;
      const std::optional<Transform> pureCopy = [&]() -> std::optional<Transform> {
        const Transform *pure = findTransformNamed(space.transforms, "pure");
        return pure != nullptr ? std::optional<Transform>(*pure) : std::nullopt;
      }();
      space.transforms.erase(std::remove_if(space.transforms.begin(),
                                            space.transforms.end(),
                                            [](const Transform &transform) {
                                              return transform.name == "prove" ||
                                                     transform.name == "pure";
                                            }),
                             space.transforms.end());
      const std::string prefix = space.fullPath + "/";
      for (Definition &def : program_.definitions) {
        if (def.fullPath.compare(0, prefix.size(), prefix) != 0 || !isFunctionLike(def)) {
          continue;
        }
        if (!hasTransformNamed(def.transforms, "prove")) {
          def.transforms.push_back(proveCopy);
        }
        if (pureCopy.has_value() && !hasTransformNamed(def.transforms, "pure")) {
          def.transforms.push_back(*pureCopy);
        }
      }
    }
  }

  // `invariant` and `decreases` belong to `for` and `while` loops; the transforms of any other node must not hold them.
  bool checkTransforms(const std::vector<Transform> &transforms, const std::string &what) {
    for (const Transform &transform : transforms) {
      if (transform.name == "invariant" || transform.name == "decreases") {
        return failAt(transform,
                      transform.name + " is only valid on a for or while loop, not on a " + what);
      }
      if (transform.name == "prove") {
        return failAt(transform,
                      "prove is only valid on a function or namespace, not on a " + what);
      }
      if (transform.name == "modifies") {
        return failAt(transform, "modifies is only valid on a function, not on a " + what);
      }
    }
    return true;
  }

  void record(const std::string &kind,
              const Definition &def,
              std::string text,
              std::string reason,
              int line,
              int column) {
    if (!recording_) {
      return;
    }
    ProofAnnotation annotation;
    annotation.kind = kind;
    annotation.definitionPath = def.fullPath;
    annotation.text = std::move(text);
    annotation.reason = std::move(reason);
    annotation.sourceLine = line;
    annotation.sourceColumn = column;
    program_.proofAnnotations.push_back(std::move(annotation));
  }

  bool lowerDefinition(Definition &def) {
    current_ = &def;
    if (!lowerDefinitionTransforms(def)) {
      return false;
    }
    for (Expr &parameter : def.parameters) {
      if (!checkTransforms(parameter.transforms(), "parameter")) {
        return false;
      }
      const Transform *ghost = findTransformNamed(parameter.transforms(), "ghost");
      if (ghost == nullptr) {
        continue;
      }
      if (!ghost->arguments.empty() || !ghost->templateArgs.empty()) {
        return failAt(*ghost, "ghost does not accept arguments");
      }
      if (hasTransformNamed(def.transforms, "extern")) {
        return failAt(*ghost,
                      "ghost parameters are not supported on extern declarations, the foreign "
                      "function has no ghost "
                      "argument: " +
                          def.fullPath);
      }
      record("ghost", def, parameter.name(), "", ghost->sourceLine, ghost->sourceColumn);
    }
    if (isStructLikeDefinition(def)) {
      for (const Expr &field : def.statements) {
        if (const Transform *ghost = findTransformNamed(field.transforms(), "ghost")) {
          if (!ghost->arguments.empty() || !ghost->templateArgs.empty()) {
            return failAt(*ghost, "ghost does not accept arguments");
          }
          record("ghost", def, field.name(), "", ghost->sourceLine, ghost->sourceColumn);
        }
      }
    }
    recording_ = true;
    if (!processStatements(def.statements)) {
      return false;
    }
    // The returned expression repeats the `return(...)` statement: its constructs are lowered, not recorded again.
    if (def.returnExpr.has_value()) {
      recording_ = false;
      const bool ok = walk(*def.returnExpr);
      recording_ = true;
      if (!ok) {
        return false;
      }
    }
    return true;
  }

  bool lowerDefinitionTransforms(Definition &def) {
    const size_t proveCount = countTransformsNamed(def.transforms, "prove");
    bool sawDecreases = false;
    std::vector<Transform> modifiesTransforms;
    std::vector<Expr> decreasesMarkers;
    std::vector<Transform> kept;
    kept.reserve(def.transforms.size());
    for (Transform &transform : def.transforms) {
      if (transform.name == "modifies") {
        if (hasTransformNamed(def.transforms, "namespace") || isStructLikeDefinition(def) ||
            hasTransformNamed(def.transforms, "sum")) {
          return failAt(transform, "modifies is only valid on a function, not on " + def.fullPath);
        }
        modifiesTransforms.push_back(std::move(transform));
        continue;
      }
      if (transform.name == "invariant") {
        return failAt(transform,
                      transform.name + " is only valid on a for or while loop, not on " +
                          def.fullPath);
      }
      if (transform.name == "decreases") {
        if (proveCount == 0 || hasTransformNamed(def.transforms, "namespace") ||
            isStructLikeDefinition(def) || hasTransformNamed(def.transforms, "sum")) {
          return failAt(transform,
                        transform.name + " is only valid on a for or while loop, not on " +
                            def.fullPath);
        }
        if (!transform.templateArgs.empty() || transform.arguments.empty()) {
          return failAt(transform, "decreases takes one or more terms: decreases(...)");
        }
        if (sawDecreases) {
          return failAt(transform, "duplicate decreases on " + def.fullPath);
        }
        sawDecreases = true;
        for (const std::string &argument : transform.arguments) {
          Lexer lexer(argument);
          Parser parser(lexer.tokenize());
          Expr parsed;
          std::string parseError;
          if (!parser.parseExpression(parsed, def.namespacePrefix, parseError)) {
            return failAt(transform, "decreases argument is not an expression: " + argument);
          }
          relocate(parsed, transform.sourceLine, transform.sourceColumn);
          record(
              "decreases", def, exprText(parsed), "", transform.sourceLine, transform.sourceColumn);
          Expr zero = makeI32LiteralExpr(0);
          zero.hasImplicitSuffix = true;
          zero.sourceLine = transform.sourceLine;
          zero.sourceColumn = transform.sourceColumn;
          Expr predicate = makeBinaryCallExpr("greater_equal", std::move(parsed), std::move(zero));
          predicate.setNamespacePrefix(def.namespacePrefix);
          predicate.sourceLine = transform.sourceLine;
          predicate.sourceColumn = transform.sourceColumn;
          decreasesMarkers.push_back(
              makeGhostPredicate("__proof_decreases_" + std::to_string(nextId_++),
                                 std::move(predicate),
                                 def.namespacePrefix,
                                 transform.sourceLine,
                                 transform.sourceColumn));
        }
        continue;
      }
      if (transform.name == "ghost") {
        return failAt(transform,
                      "ghost is only valid on a local or a parameter, not on " + def.fullPath);
      }
      kept.push_back(std::move(transform));
    }
    def.transforms = std::move(kept);
    if (!modifiesTransforms.empty() || proveCount > 0) {
      auto recordFn = [&](const std::string &kind, const std::string &text, int line, int column) {
        record(kind, def, text, "", line, column);
      };
      if (!lowerModifiesAndContracts(def,
                                     modifiesTransforms,
                                     proveCount > 0,
                                     recordFn,
                                     error_,
                                     errorLine_,
                                     errorColumn_)) {
        return false;
      }
    }
    if (!decreasesMarkers.empty()) {
      def.statements.insert(def.statements.begin(),
                            std::make_move_iterator(decreasesMarkers.begin()),
                            std::make_move_iterator(decreasesMarkers.end()));
    }
    if (proveCount == 0) {
      return true;
    }
    const Transform &prove = *findTransformNamed(def.transforms, "prove");
    if (proveCount > 1) {
      return failAt(prove, "duplicate prove transform on " + def.fullPath);
    }
    if (hasTransformNamed(def.transforms, "namespace") || isStructLikeDefinition(def) ||
        hasTransformNamed(def.transforms, "sum")) {
      return failAt(prove, "prove is only valid on functions and namespaces: " + def.fullPath);
    }
    if (!prove.templateArgs.empty()) {
      return failAt(prove, "prove does not accept template arguments on " + def.fullPath);
    }
    std::string bound;
    if (!prove.arguments.empty()) {
      bound = boundedArgument(prove);
      if (bound.empty()) {
        return failAt(
            prove,
            "prove accepts no arguments or bounded(N) with a positive integer literal N on " +
                def.fullPath);
      }
    }
    const bool isTestProve = hasTransformNamed(def.transforms, "test");
    const bool isFramedMutation = !modifiesTransforms.empty() || hasExclusiveMutRefParam(def);
    if (!isDeclaredPure(def) && !isTestProve && !isFramedMutation) {
      return failAt(prove, "prove requires a pure definition: add [pure] to " + def.fullPath);
    }
    record("prove", def, "", "", prove.sourceLine, prove.sourceColumn);
    if (!bound.empty()) {
      record("bounded", def, bound, "", prove.sourceLine, prove.sourceColumn);
    }
    return true;
  }

  // The `N` of `bounded(N)`, or empty when the argument is anything else.
  static std::string boundedArgument(const Transform &prove) {
    if (prove.arguments.size() != 1) {
      return std::string();
    }
    const std::string &text = prove.arguments.front();
    constexpr std::string_view Prefix = "bounded(";
    if (text.size() <= Prefix.size() + 1 || text.compare(0, Prefix.size(), Prefix) != 0 ||
        text.back() != ')') {
      return std::string();
    }
    std::string digits = text.substr(Prefix.size(), text.size() - Prefix.size() - 1);
    // The printer writes the type of an integer literal after it.
    for (const char *suffix : {"i32", "i64", "u64", "u32", "i16", "u16", "i8", "u8"}) {
      const std::string_view tail(suffix);
      if (digits.size() > tail.size() &&
          digits.compare(digits.size() - tail.size(), tail.size(), tail) == 0) {
        digits.resize(digits.size() - tail.size());
        break;
      }
    }
    if (digits.empty() || digits.size() > 9 ||
        !std::all_of(digits.begin(), digits.end(), [](char c) { return c >= '0' && c <= '9'; })) {
      return std::string();
    }
    if (std::stoul(digits) == 0) {
      return std::string();
    }
    return digits;
  }

  bool processStatements(std::vector<Expr> &statements) {
    for (Expr &statement : statements) {
      if (isProofStatement(statement)) {
        std::optional<Expr> replacement;
        if (!lowerProofStatement(statement, replacement)) {
          return false;
        }
        statement = std::move(*replacement);
        // The predicate may hold quantifiers whose bodies hold loops.
        if (!walkArguments(statement)) {
          return false;
        }
        continue;
      }
      if (!walk(statement)) {
        return false;
      }
    }
    return true;
  }

  bool isProofStatement(const Expr &expr) const {
    return expr.isCall() && !expr.isBinding && !expr.isMethodCall && !expr.isFieldAccess &&
           (expr.name() == "assert" || expr.name() == "assume") &&
           userDefined_.count(expr.name()) == 0;
  }

  bool lowerProofStatement(Expr &statement, std::optional<Expr> &replacement) {
    const bool isAssume = statement.name() == "assume";
    const std::string word = isAssume ? "assume" : "assert";
    const size_t expected = isAssume ? 2 : 1;
    if (statement.args().size() != expected || statement.hasBodyArguments ||
        !statement.bodyArguments().empty() || !statement.templateArgs().empty()) {
      return failAt(statement,
                    isAssume
                        ? "assume takes a reason and a predicate: assume(\"reason\", predicate)"
                        : "assert takes one predicate: assert(predicate)");
    }
    std::string reason;
    if (isAssume) {
      const Expr &reasonExpr = statement.args().front();
      ParsedStringLiteral parsedReason;
      std::string reasonError;
      if (!reasonExpr.isStringLiteral() ||
          !parseStringLiteralToken(reasonExpr.stringValue(), parsedReason, reasonError) ||
          trimmed(parsedReason.decoded).empty()) {
        return failAt(statement,
                      "assume requires a non-empty reason string: assume(\"reason\", predicate)");
      }
      reason = parsedReason.decoded;
    }
    Expr predicate = std::move(statement.mutableArgs()[expected - 1]);
    if (!validateOldUsage(predicate, true, word, error_, errorLine_, errorColumn_)) {
      return false;
    }
    record(
        word, *current_, exprText(predicate), reason, statement.sourceLine, statement.sourceColumn);
    stripOldCalls(predicate);
    replacement = makeGhostPredicate("__proof_" + word + "_" + std::to_string(nextId_++),
                                     std::move(predicate),
                                     statement.namespacePrefix(),
                                     statement.sourceLine,
                                     statement.sourceColumn);
    return true;
  }

  // Visits the arguments and bodies of a node (not the node itself).
  bool walkArguments(Expr &expr) {
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (!walk(arg)) {
        return false;
      }
    }
    if (!expr.bodyArguments().empty() && !processStatements(expr.mutableBodyArguments())) {
      return false;
    }
    return true;
  }

  bool walk(Expr &expr) {
    if (!expr.isCall()) {
      return true;
    }
    if (const Transform *ghost = findTransformNamed(expr.transforms(), "ghost")) {
      if (!expr.isBinding) {
        return failAt(*ghost, "ghost is only valid on a local or a parameter");
      }
      if (!ghost->arguments.empty() || !ghost->templateArgs.empty()) {
        return failAt(*ghost, "ghost does not accept arguments");
      }
      if (expr.name().compare(0, 8, "__proof_") != 0) {
        record("ghost", *current_, expr.name(), "", ghost->sourceLine, ghost->sourceColumn);
      }
    }
    const bool isLoop =
        !expr.isMethodCall && !expr.isBinding && (expr.name() == "for" || expr.name() == "while");
    if (expr.isLambda) {
      for (const Expr &parameter : expr.args()) {
        if (const Transform *ghost = findTransformNamed(parameter.transforms(), "ghost")) {
          if (!ghost->arguments.empty() || !ghost->templateArgs.empty()) {
            return failAt(*ghost, "ghost does not accept arguments");
          }
          record("ghost", *current_, parameter.name(), "", ghost->sourceLine, ghost->sourceColumn);
        }
      }
    }
    if (isLoop) {
      if (!lowerLoop(expr)) {
        return false;
      }
    } else if (!checkTransforms(expr.transforms(),
                                expr.isBinding
                                    ? "binding"
                                    : (expr.name() == "loop" ? "loop statement" : "call"))) {
      return false;
    }
    return walkArguments(expr);
  }

  // Takes `[invariant(...)]` and `[decreases(...)]` off a loop and puts a ghost predicate for each at the top of its body.
  bool lowerLoop(Expr &loop) {
    std::vector<Transform> kept;
    std::vector<Expr> markers;
    bool sawDecreases = false;
    for (Transform &transform : loop.mutableTransforms()) {
      if (transform.name == "prove") {
        return failAt(transform, "prove is only valid on a function or namespace, not on a loop");
      }
      if (transform.name != "invariant" && transform.name != "decreases") {
        kept.push_back(std::move(transform));
        continue;
      }
      const bool isInvariant = transform.name == "invariant";
      if (!transform.templateArgs.empty() || transform.arguments.empty()) {
        return failAt(transform,
                      transform.name + " takes one or more predicates" +
                          (isInvariant ? "" : " or terms") + ": " + transform.name + "(...)");
      }
      if (!isInvariant) {
        if (sawDecreases) {
          return failAt(transform, "duplicate decreases on one loop");
        }
        sawDecreases = true;
      }
      for (const std::string &argument : transform.arguments) {
        Lexer lexer(argument);
        Parser parser(lexer.tokenize());
        Expr parsed;
        std::string parseError;
        if (!parser.parseExpression(parsed, loop.namespacePrefix(), parseError)) {
          return failAt(transform, transform.name + " argument is not an expression: " + argument);
        }
        relocate(parsed, transform.sourceLine, transform.sourceColumn);
        if (!validateOldUsage(
                parsed, isInvariant, transform.name, error_, errorLine_, errorColumn_)) {
          return false;
        }
        record(transform.name,
               *current_,
               exprText(parsed),
               "",
               transform.sourceLine,
               transform.sourceColumn);
        Expr predicate = std::move(parsed);
        stripOldCalls(predicate);
        if (!isInvariant) {
          // A termination measure is a non-negative integer: `e >= 0` type-checks it as a number.
          Expr zero = makeI32LiteralExpr(0);
          zero.hasImplicitSuffix = true;
          zero.sourceLine = transform.sourceLine;
          zero.sourceColumn = transform.sourceColumn;
          predicate = makeBinaryCallExpr("greater_equal", std::move(predicate), std::move(zero));
          predicate.setNamespacePrefix(loop.namespacePrefix());
          predicate.sourceLine = transform.sourceLine;
          predicate.sourceColumn = transform.sourceColumn;
        }
        markers.push_back(
            makeGhostPredicate("__proof_" + transform.name + "_" + std::to_string(nextId_++),
                               std::move(predicate),
                               loop.namespacePrefix(),
                               transform.sourceLine,
                               transform.sourceColumn));
      }
    }
    loop.mutableTransforms() = std::move(kept);
    if (markers.empty()) {
      return true;
    }
    if (loop.args().empty() || !loop.args().back().isCall() ||
        !loop.args().back().hasBodyArguments) {
      return failAt(loop,
                    "a loop with invariant or decreases needs a body: " + loop.name() +
                        "(...) [...] { ... }");
    }
    std::vector<Expr> &body = loop.mutableArgs().back().mutableBodyArguments();
    body.insert(body.begin(),
                std::make_move_iterator(markers.begin()),
                std::make_move_iterator(markers.end()));
    return true;
  }

  Program &program_;
  std::string &error_;
  int &errorLine_;
  int &errorColumn_;
  const Definition *current_ = nullptr;
  bool recording_ = true;
  size_t nextId_ = 0;
  std::unordered_set<std::string> userDefined_;
};

// ---------------------------------------------------------------------------------------------------------------
// Erasure

bool mentionsIdentifier(const std::string &text, const std::string &name) {
  size_t at = 0;
  while ((at = text.find(name, at)) != std::string::npos) {
    const bool startsWord =
        at == 0 ||
        !(std::isalnum(static_cast<unsigned char>(text[at - 1])) != 0 || text[at - 1] == '_');
    const size_t end = at + name.size();
    const bool endsWord =
        end >= text.size() ||
        !(std::isalnum(static_cast<unsigned char>(text[end])) != 0 || text[end] == '_');
    if (startsWord && endsWord) {
      return true;
    }
    at = end;
  }
  return false;
}

void collectBindingNames(const Expr &expr, std::unordered_set<std::string> &names) {
  if (!expr.isCall()) {
    return;
  }
  if (expr.isBinding) {
    names.insert(expr.name());
  }
  for (const Expr &arg : expr.args()) {
    collectBindingNames(arg, names);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectBindingNames(arg, names);
  }
}

bool isEffectfulBuiltinName(const std::string &name) {
  return name == "print" || name == "print_line" || name == "print_error" ||
         name == "print_line_error" || name == "push" || name == "pop" || name == "reserve" ||
         name == "clear" || name == "remove_at" || name == "remove_swap" || name == "insert" ||
         name == "take";
}

class Eraser {
public:
  Eraser(Program &program,
         const ProofSites &sites,
         std::string &error,
         int &errorLine,
         int &errorColumn)
      : program_(program), sites_(sites), error_(error), errorLine_(errorLine),
        errorColumn_(errorColumn) {
  }

  bool run() {
    for (const Definition &def : program_.definitions) {
      Slots slots;
      bool any = false;
      if (isStructLikeDefinition(def)) {
        // The slots of a construction are the fields a brace maps its arguments to.
        for (const Expr &field : def.statements) {
          if (!field.isBinding || isCompileTimeTypeBinding(field) ||
              hasTransformNamed(field.transforms(), "static")) {
            continue;
          }
          slots.names.push_back(field.name());
          slots.ghost.push_back(isGhostField(field));
          any = any || slots.ghost.back();
        }
      } else {
        for (const Expr &parameter : def.parameters) {
          slots.names.push_back(parameter.name());
          slots.ghost.push_back(hasTransformNamed(parameter.transforms(), "ghost"));
          any = any || slots.ghost.back();
        }
      }
      if (any) {
        slots_[def.fullPath] = std::move(slots);
      }
    }
    publishInstanceAnnotations();
    for (Definition &def : program_.definitions) {
      if (!eraseDefinition(def)) {
        return false;
      }
    }
    for (Execution &exec : program_.executions) {
      scopes_.clear();
      scopes_.emplace_back();
      for (Expr &argument : exec.arguments) {
        if (!visit(argument)) {
          return false;
        }
      }
      if (!processBody(exec.bodyArguments)) {
        return false;
      }
    }
    for (Definition &def : program_.definitions) {
      auto &parameters = def.parameters;
      parameters.erase(std::remove_if(parameters.begin(),
                                      parameters.end(),
                                      [](const Expr &parameter) {
                                        return hasTransformNamed(parameter.transforms(), "ghost");
                                      }),
                       parameters.end());
      if (isStructLikeDefinition(def)) {
        def.statements.erase(
            std::remove_if(def.statements.begin(), def.statements.end(), isGhostField),
            def.statements.end());
      }
    }
    return true;
  }

private:
  // The places a call or a construction binds its arguments to, in order: the parameters of a function and the fields
  // of a struct.
  struct Slots {
    std::vector<std::string> names;
    std::vector<bool> ghost;
  };

  // Monomorphization wrote the proof constructs of a template once, under the template; the definitions a prover reads
  // are its instances, so each instance carries a copy under its own path and the template's own entries go.
  void publishInstanceAnnotations() {
    std::unordered_map<std::string, std::vector<const Definition *>> instances;
    for (const Definition &def : program_.definitions) {
      if (!def.instanceOfTemplate.empty()) {
        instances[def.instanceOfTemplate].push_back(&def);
      }
    }
    if (instances.empty()) {
      return;
    }
    std::vector<ProofAnnotation> published;
    published.reserve(program_.proofAnnotations.size());
    for (const ProofAnnotation &annotation : program_.proofAnnotations) {
      const auto found = instances.find(annotation.definitionPath);
      if (found == instances.end()) {
        published.push_back(annotation);
        continue;
      }
      for (const Definition *instance : found->second) {
        published.push_back(annotation);
        published.back().definitionPath = instance->fullPath;
      }
    }
    program_.proofAnnotations = std::move(published);
  }

  bool fail(int line, int column, std::string message) {
    error_ = std::move(message);
    errorLine_ = line;
    errorColumn_ = column;
    return false;
  }

  bool failAt(const Expr &at, std::string message) {
    return fail(at.sourceLine, at.sourceColumn, std::move(message));
  }

  bool isGhostName(const std::string &name) const {
    for (auto scope = scopes_.rbegin(); scope != scopes_.rend(); ++scope) {
      const auto found = scope->find(name);
      if (found != scope->end()) {
        return found->second;
      }
    }
    return false;
  }

  void declare(const std::string &name, bool ghost) {
    scopes_.back()[name] = ghost;
  }

  bool eraseDefinition(Definition &def) {
    currentDefinition_ = def.fullPath;
    scopes_.clear();
    scopes_.emplace_back();
    std::vector<std::string> ghostNames;
    for (const Expr &parameter : def.parameters) {
      const bool ghost = hasTransformNamed(parameter.transforms(), "ghost");
      declare(parameter.name(), ghost);
      if (ghost) {
        ghostNames.push_back(parameter.name());
      }
    }
    // A contract clause is checked at run time, where a ghost parameter does not exist.
    for (const std::string &ghostName : ghostNames) {
      for (const Transform &transform : def.transforms) {
        if (transform.name != "require" && transform.name != "ensure") {
          continue;
        }
        for (const std::string &argument : transform.arguments) {
          if (mentionsIdentifier(argument, ghostName)) {
            return fail(transform.sourceLine,
                        transform.sourceColumn,
                        "ghost parameter " + ghostName + " cannot appear in a " + transform.name +
                            " clause, which is checked at run time: " + argument);
          }
        }
      }
      for (const ContractClause &clause : def.contractClauses) {
        if (mentionsIdentifier(clause.text, ghostName)) {
          return fail(clause.sourceLine,
                      clause.sourceColumn,
                      "ghost parameter " + ghostName + " cannot appear in a " +
                          (clause.postcondition ? "ensure" : "require") +
                          " clause, which is checked at run time: " + clause.text);
        }
      }
    }
    if (!processBody(def.statements)) {
      return false;
    }
    if (def.returnExpr.has_value() && !visit(*def.returnExpr)) {
      return false;
    }
    return true;
  }

  bool isGhostAssignment(const Expr &statement) const {
    if (!statement.isCall() || statement.isBinding || statement.isMethodCall ||
        !isAssignmentName(statement.name()) || statement.args().empty()) {
      return false;
    }
    // A ghost field is ghost wherever its struct lives: writing it is ghost code, like writing a ghost local.
    if (isGhostFieldAccess(statement.args().front())) {
      return true;
    }
    const std::string root = placeRoot(statement.args().front());
    return !root.empty() && isGhostName(root);
  }

  bool isGhostFieldAccess(const Expr &expr) const {
    return expr.isCall() && expr.isFieldAccess &&
           sites_.isGhostFieldAccess(currentDefinition_, expr);
  }

  bool processBody(std::vector<Expr> &statements) {
    scopes_.emplace_back();
    std::vector<Expr> kept;
    kept.reserve(statements.size());
    for (Expr &statement : statements) {
      if (isGhostBinding(statement)) {
        if (!checkPure(statement.args())) {
          return false;
        }
        declare(statement.name(), true);
        continue;
      }
      if (isGhostAssignment(statement)) {
        if (!checkPure(statement.args())) {
          return false;
        }
        continue;
      }
      if (!visit(statement)) {
        return false;
      }
      kept.push_back(std::move(statement));
    }
    statements = std::move(kept);
    scopes_.pop_back();
    return true;
  }

  // Drops the arguments a call passes to ghost parameters, and a construction passes to ghost fields.
  bool dropGhostArguments(Expr &call) {
    std::string path;
    size_t receivers = 0;
    if (const ProofSites::Callee *callee = sites_.calleeOf(currentDefinition_, call)) {
      path = callee->path;
      receivers = callee->implicitThis ? 1 : 0;
    } else if (!call.isMethodCall) {
      path = call.resolvedCallPath();
    }
    const auto slots = slots_.find(path);
    if (slots == slots_.end()) {
      return true;
    }
    // `Type{a, b}` is written `Type(block() { a b })`: the values are the statements of the block.
    std::vector<Expr> *args = &call.mutableArgs();
    std::vector<std::optional<std::string>> *argNames = &call.mutableArgNames();
    std::vector<std::optional<std::string>> blockNames;
    if (args->size() == 1 && (*args)[0].isCall() && (*args)[0].name() == "block" &&
        (*args)[0].hasBodyArguments && (*args)[0].args().empty() &&
        !(argNames->size() == 1 && (*argNames)[0].has_value())) {
      Expr &block = (*args)[0];
      const bool plainValues = std::none_of(block.bodyArguments().begin(),
                                            block.bodyArguments().end(),
                                            [](const Expr &e) { return e.isBinding; });
      if (plainValues) {
        args = &block.mutableBodyArguments();
        blockNames.assign(args->size(), std::nullopt);
        argNames = &blockNames;
      }
    }
    std::vector<Expr> kept;
    std::vector<std::optional<std::string>> keptNames;
    size_t positional = 0;
    for (size_t i = 0; i < args->size(); ++i) {
      const std::optional<std::string> name = i < argNames->size() ? (*argNames)[i] : std::nullopt;
      bool drop = false;
      if (i >= receivers) {
        size_t slot = positional;
        if (name.has_value()) {
          slot = slots->second.names.size();
          for (size_t s = 0; s < slots->second.names.size(); ++s) {
            if (slots->second.names[s] == *name) {
              slot = s;
              break;
            }
          }
        } else {
          ++positional;
        }
        drop = slot < slots->second.ghost.size() && slots->second.ghost[slot];
      }
      if (drop) {
        if (!checkPure((*args)[i])) {
          return false;
        }
        continue;
      }
      kept.push_back(std::move((*args)[i]));
      keptNames.push_back(name);
    }
    if (kept.size() == args->size()) {
      args->swap(kept);
      return true;
    }
    *args = std::move(kept);
    if (argNames != &blockNames) {
      *argNames = std::move(keptNames);
    }
    return true;
  }

  // A run-time expression: it may not read a ghost value.
  bool visit(Expr &expr) {
    if (expr.isName()) {
      if (isGhostName(expr.name())) {
        return failAt(expr,
                      "ghost value " + expr.name() +
                          " is used in a run-time expression; a ghost value may appear only in "
                          "ghost code, assert, "
                          "assume, invariant and decreases");
      }
      return true;
    }
    if (!expr.isCall()) {
      return true;
    }
    if (isGhostFieldAccess(expr)) {
      return failAt(expr,
                    "ghost field " + expr.name() +
                        " is used in a run-time expression; a ghost field may appear only in ghost "
                        "code, assert, "
                        "assume, invariant and decreases");
    }
    if (expr.isBinding) {
      if (hasTransformNamed(expr.transforms(), "ghost")) {
        return failAt(expr, "a ghost binding must be a statement of a body: " + expr.name());
      }
      for (Expr &arg : expr.mutableArgsSpan()) {
        if (!visit(arg)) {
          return false;
        }
      }
      declare(expr.name(), false);
      return true;
    }
    if (!dropGhostArguments(expr)) {
      return false;
    }
    for (Expr &arg : expr.mutableArgsSpan()) {
      if (!visit(arg)) {
        return false;
      }
    }
    if (!expr.bodyArguments().empty() && !processBody(expr.mutableBodyArguments())) {
      return false;
    }
    return true;
  }

  bool checkPure(const std::vector<Expr> &exprs) {
    for (const Expr &expr : exprs) {
      if (!checkPure(expr)) {
        return false;
      }
    }
    return true;
  }

  // A ghost expression is never run, so what it does must not matter: it calls no definition that mutates arguments
  // or touches the world and assigns only to locals it declares itself (the loops of a quantifier).
  bool checkPure(const Expr &expr) {
    std::unordered_set<std::string> locals;
    collectBindingNames(expr, locals);
    return checkPure(expr, locals);
  }

  bool checkPure(const Expr &expr, const std::unordered_set<std::string> &locals) {
    if (!expr.isCall()) {
      return true;
    }
    if (!expr.isBinding) {
      const std::string &path = expr.resolvedCallPath();
      bool userCall = false;
      if (!path.empty()) {
        const auto purity = program_.purity.find(path);
        if (purity != program_.purity.end()) {
          userCall = true;
          if (purity->second.level >= ImpureLevel) {
            return failAt(
                expr,
                "a ghost expression calls " + path +
                    ", which is not pure: a ghost expression is erased and must have no effects");
          }
        }
      }
      if (!userCall && isEffectfulBuiltinName(expr.name())) {
        return failAt(expr,
                      "a ghost expression calls " + expr.name() +
                          ", which has effects and would be erased");
      }
      if (!expr.isMethodCall && isAssignmentName(expr.name()) && !expr.args().empty()) {
        const std::string root = placeRoot(expr.args().front());
        if (locals.count(root) == 0) {
          return failAt(expr,
                        "a ghost expression assigns to " +
                            (root.empty() ? std::string("a place") : root) +
                            ", which it does not declare: a ghost expression is erased and must "
                            "have no effects");
        }
      }
    }
    for (const Expr &arg : expr.args()) {
      if (!checkPure(arg, locals)) {
        return false;
      }
    }
    for (const Expr &arg : expr.bodyArguments()) {
      if (!checkPure(arg, locals)) {
        return false;
      }
    }
    return true;
  }

  Program &program_;
  const ProofSites &sites_;
  std::string &error_;
  int &errorLine_;
  int &errorColumn_;
  std::string currentDefinition_;
  std::unordered_map<std::string, Slots> slots_;
  std::vector<std::unordered_map<std::string, bool>> scopes_;
};

} // namespace

bool lowerProofConstructs(Program &program, std::string &error, int &errorLine, int &errorColumn) {
  Lowerer lowerer(program, error, errorLine, errorColumn);
  return lowerer.run();
}

bool eraseProofConstructs(Program &program,
                          const ProofSites &sites,
                          std::string &error,
                          int &errorLine,
                          int &errorColumn) {
  if (program.proofAnnotations.empty()) {
    return true;
  }
  Eraser eraser(program, sites, error, errorLine, errorColumn);
  return eraser.run();
}

} // namespace primec::semantics
