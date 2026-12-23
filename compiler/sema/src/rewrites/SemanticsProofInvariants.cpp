#include "rewrites/SemanticsProofInvariants.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"
#include "primec/semantics/PurityAssertions.h"
#include "primec/semantics/StructLikeDefinition.h"
#include "rewrites/SemanticsProofFrame.h"

#include <algorithm>
#include <cctype>
#include <string>
#include <utility>
#include <vector>

namespace primec::semantics {

namespace {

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

bool parsePredicateExpr(const std::string &text, const std::string &prefix, Expr &out) {
  Lexer lexer(text);
  Parser parser(lexer.tokenize());
  std::string parseError;
  return parser.parseExpression(out, prefix, parseError);
}

std::string formatBaseTypeExpr(const Expr &expr) {
  if (expr.isName()) {
    return expr.name();
  }
  if (!expr.isCall() || expr.isBinding || expr.isMethodCall || expr.isFieldAccess ||
      !expr.args().empty() || expr.hasBodyArguments || !expr.bodyArguments().empty()) {
    return std::string();
  }
  std::string out = expr.name();
  if (!expr.templateArgs().empty()) {
    out += "<";
    for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
      if (i > 0) {
        out += ", ";
      }
      out += expr.templateArgs()[i];
    }
    out += ">";
  }
  return out;
}

bool isLemmaModifierTransform(const std::string &name) {
  return name == "lemma" || name == "pure" || name == "prove" || name == "require" ||
         name == "ensure" || name == "decreases" || name == "modifies" || name == "public" ||
         name == "private" || name == "effects" || name == "capabilities" ||
         name == "single_type_to_return";
}

} // namespace

bool desugarRefinementTypeAliases(Program &program,
                                  std::string &error,
                                  int &errorLine,
                                  int &errorColumn) {
  for (Definition &def : program.definitions) {
    const Transform *whereTransform = findTransformNamed(def.transforms, "where");
    if (whereTransform == nullptr) {
      continue;
    }
    const Transform *typeTransform = findTransformNamed(def.transforms, "type");
    if (typeTransform == nullptr) {
      return failAt(whereTransform->sourceLine,
                    whereTransform->sourceColumn,
                    "where is only valid on a [type where(...)] refinement alias: " + def.fullPath,
                    error,
                    errorLine,
                    errorColumn);
    }
    if (!def.parameters.empty()) {
      return failAt(def.sourceLine,
                    def.sourceColumn,
                    "refinement alias " + def.fullPath + " has no parameters: [type where(pred)] " +
                        def.name + " { Base }",
                    error,
                    errorLine,
                    errorColumn);
    }
    if (def.statements.size() != 1) {
      return failAt(def.sourceLine,
                    def.sourceColumn,
                    "refinement alias " + def.fullPath +
                        " requires a single base type in braces: [type where(pred)] " + def.name +
                        " { Base }",
                    error,
                    errorLine,
                    errorColumn);
    }
    const std::string baseType = formatBaseTypeExpr(def.statements.front());
    if (baseType.empty()) {
      return failAt(def.statements.front().sourceLine,
                    def.statements.front().sourceColumn,
                    "refinement alias " + def.fullPath + " body must be a base type name",
                    error,
                    errorLine,
                    errorColumn);
    }
    const bool isPublic = hasTransformNamed(def.transforms, "public");
    for (const Transform &transform : def.transforms) {
      if (transform.name != "where") {
        continue;
      }
      if (!transform.templateArgs.empty() || transform.arguments.empty()) {
        return failAt(transform.sourceLine,
                      transform.sourceColumn,
                      "where takes one or more predicates: where(...)",
                      error,
                      errorLine,
                      errorColumn);
      }
      for (const std::string &argument : transform.arguments) {
        Expr parsed;
        if (!parsePredicateExpr(argument, def.namespacePrefix, parsed)) {
          return failAt(transform.sourceLine,
                        transform.sourceColumn,
                        "where argument is not an expression: " + argument,
                        error,
                        errorLine,
                        errorColumn);
        }
        if (!validateOldUsage(parsed, false, "refinement where", error, errorLine, errorColumn)) {
          return false;
        }
        ProofAnnotation annotation;
        annotation.kind = "refinement";
        annotation.definitionPath = def.fullPath;
        annotation.text = argument;
        annotation.reason = baseType;
        annotation.sourceLine = transform.sourceLine;
        annotation.sourceColumn = transform.sourceColumn;
        program.proofAnnotations.push_back(std::move(annotation));
      }
    }
    // Rewrite into `[alias<Base>] Alias() {}` so `rewriteTypeAliases` erases it at runtime.
    std::vector<Transform> rewritten;
    if (isPublic) {
      Transform pub;
      pub.name = "public";
      pub.phase = TransformPhase::Semantic;
      pub.sourceLine = typeTransform->sourceLine;
      pub.sourceColumn = typeTransform->sourceColumn;
      rewritten.push_back(std::move(pub));
    }
    Transform aliasTransform;
    aliasTransform.name = "alias";
    aliasTransform.phase = TransformPhase::Semantic;
    aliasTransform.templateArgs.push_back(baseType);
    aliasTransform.templateArgDetails.push_back(TemplateArgument::type(baseType));
    aliasTransform.sourceLine = typeTransform->sourceLine;
    aliasTransform.sourceColumn = typeTransform->sourceColumn;
    rewritten.push_back(std::move(aliasTransform));
    def.transforms = std::move(rewritten);
    def.statements.clear();
    def.hasReturnStatement = false;
    def.returnExpr.reset();
  }
  return true;
}

bool lowerStructInvariants(Definition &def,
                           const ProofRecordFn &recordFn,
                           std::string &error,
                           int &errorLine,
                           int &errorColumn) {
  std::vector<Transform> kept;
  kept.reserve(def.transforms.size());
  for (Transform &transform : def.transforms) {
    if (transform.name != "invariant") {
      kept.push_back(std::move(transform));
      continue;
    }
    if (!transform.templateArgs.empty() || transform.arguments.empty()) {
      return failAt(transform.sourceLine,
                    transform.sourceColumn,
                    "invariant takes one or more predicates: invariant(...)",
                    error,
                    errorLine,
                    errorColumn);
    }
    for (const std::string &argument : transform.arguments) {
      Expr parsed;
      if (!parsePredicateExpr(argument, def.namespacePrefix, parsed)) {
        return failAt(transform.sourceLine,
                      transform.sourceColumn,
                      "invariant argument is not an expression: " + argument,
                      error,
                      errorLine,
                      errorColumn);
      }
      if (!validateOldUsage(parsed, false, "struct invariant", error, errorLine, errorColumn)) {
        return false;
      }
      recordFn("invariant", argument, transform.sourceLine, transform.sourceColumn);
    }
  }
  def.transforms = std::move(kept);
  return true;
}

bool lowerLemmaTransforms(Definition &def,
                          const ProofRecordFn &recordFn,
                          std::string &error,
                          int &errorLine,
                          int &errorColumn) {
  const Transform *lemma = findTransformNamed(def.transforms, "lemma");
  if (lemma == nullptr) {
    return true;
  }
  if (countTransformsNamed(def.transforms, "lemma") > 1) {
    return failAt(lemma->sourceLine,
                  lemma->sourceColumn,
                  "duplicate lemma transform on " + def.fullPath,
                  error,
                  errorLine,
                  errorColumn);
  }
  if (!lemma->arguments.empty() || !lemma->templateArgs.empty()) {
    return failAt(lemma->sourceLine,
                  lemma->sourceColumn,
                  "lemma does not accept arguments on " + def.fullPath,
                  error,
                  errorLine,
                  errorColumn);
  }
  if (hasTransformNamed(def.transforms, "namespace") ||
      hasTransformNamed(def.transforms, "struct") || hasTransformNamed(def.transforms, "enum") ||
      hasTransformNamed(def.transforms, "sum") || hasTransformNamed(def.transforms, "extern") ||
      hasTransformNamed(def.transforms, "test")) {
    return failAt(lemma->sourceLine,
                  lemma->sourceColumn,
                  "lemma is only valid on a function: " + def.fullPath,
                  error,
                  errorLine,
                  errorColumn);
  }
  if (!isDeclaredPure(def)) {
    return failAt(lemma->sourceLine,
                  lemma->sourceColumn,
                  "lemma requires [pure]: add [pure] to " + def.fullPath,
                  error,
                  errorLine,
                  errorColumn);
  }
  if (!hasTransformNamed(def.transforms, "prove")) {
    return failAt(lemma->sourceLine,
                  lemma->sourceColumn,
                  "lemma requires [prove]: add [prove] to " + def.fullPath,
                  error,
                  errorLine,
                  errorColumn);
  }
  bool hasReturnType = false;
  for (const Transform &transform : def.transforms) {
    if (transform.name == "void") {
      hasReturnType = true;
      continue;
    }
    if (transform.name == "return") {
      hasReturnType = true;
      if (transform.templateArgs.size() != 1 || transform.templateArgs.front() != "void") {
        return failAt(transform.sourceLine,
                      transform.sourceColumn,
                      "lemma must return void: " + def.fullPath,
                      error,
                      errorLine,
                      errorColumn);
      }
      continue;
    }
    if (!isLemmaModifierTransform(transform.name)) {
      return failAt(transform.sourceLine,
                    transform.sourceColumn,
                    "lemma must return void: " + def.fullPath,
                    error,
                    errorLine,
                    errorColumn);
    }
  }
  if (!hasReturnType) {
    Transform retVoid;
    retVoid.name = "return";
    retVoid.phase = TransformPhase::Semantic;
    retVoid.templateArgs.push_back("void");
    retVoid.templateArgDetails.push_back(TemplateArgument::type("void"));
    retVoid.sourceLine = lemma->sourceLine;
    retVoid.sourceColumn = lemma->sourceColumn;
    def.transforms.push_back(std::move(retVoid));
  }
  // Remove proof-only `ensure(...)` transforms so the void lemma does not emit runtime checks.
  std::vector<Transform> kept;
  kept.reserve(def.transforms.size());
  for (Transform &transform : def.transforms) {
    if (transform.name == "ensure") {
      for (const std::string &argument : transform.arguments) {
        recordFn("ensure", argument, transform.sourceLine, transform.sourceColumn);
      }
      continue;
    }
    kept.push_back(std::move(transform));
  }
  def.transforms = std::move(kept);
  recordFn("lemma", def.name, lemma->sourceLine, lemma->sourceColumn);
  return true;
}

std::unordered_set<std::string> collectLemmaPaths(const Program &program) {
  std::unordered_set<std::string> paths;
  for (const ProofAnnotation &annotation : program.proofAnnotations) {
    if (annotation.kind == "lemma") {
      paths.insert(annotation.definitionPath);
    }
  }
  return paths;
}

void eraseLemmaDefinitions(Program &program, const std::unordered_set<std::string> &lemmaPaths) {
  if (lemmaPaths.empty()) {
    return;
  }
  std::erase_if(program.definitions,
                [&](const Definition &def) { return lemmaPaths.count(def.fullPath) != 0; });
}

std::string boundedArgumentOf(const Transform &prove) {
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

} // namespace primec::semantics
