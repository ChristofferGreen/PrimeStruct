#include "primec/pipeline/CanonicalProgramText.h"

#include "primec/ast/AstPrinter.h"
#include "primec/frontend/SemanticProduct.h"

#include <algorithm>
#include <array>
#include <span>
#include <string_view>
#include <unordered_map>

namespace primec {
namespace {

constexpr std::array<std::string_view, 5> BindingQualifiers = {
    "public", "private", "static", "mut", "ctor_only"};

bool isQualifier(const Transform &transform) {
  if (!transform.arguments.empty() || !transform.templateArgs.empty() ||
      transform.name == "effects" || transform.name == "capabilities") {
    return true;
  }
  return std::find(BindingQualifiers.begin(), BindingQualifiers.end(), transform.name) !=
         BindingQualifiers.end();
}

// The definitions whose body statements are fields: their bindings keep the written type.
bool declaresFields(const Definition &definition) {
  for (const Transform &transform : definition.transforms) {
    if (transform.name == "struct" || transform.name == "pod" || transform.name == "handle" ||
        transform.name == "gpu_lane" || transform.name == "enum" || transform.name == "sum") {
      return true;
    }
  }
  return false;
}

// Removes the first transform of a binding that names its type (the one that is not a qualifier).
void dropWrittenType(Expr &binding) {
  const std::span<Transform> transforms = binding.mutableTransformsSpan();
  size_t found = transforms.size();
  for (size_t i = 0; i < transforms.size(); ++i) {
    if (!isQualifier(transforms[i])) {
      found = i;
      break;
    }
  }
  if (found == transforms.size()) {
    return;
  }
  binding.mutableTransforms().erase(binding.mutableTransforms().begin() +
                                    static_cast<std::ptrdiff_t>(found));
}

void dropWrittenTypes(Expr &expr, bool dropTemplateArguments) {
  if (expr.isBinding && !expr.name().empty()) {
    dropWrittenType(expr);
  } else if (dropTemplateArguments && !expr.templateArgs().empty()) {
    expr.mutableTemplateArgs().clear();
    expr.mutableTemplateArgDetails().clear();
  }
  for (Expr &argument : expr.mutableArgsSpan()) {
    dropWrittenTypes(argument, dropTemplateArguments);
  }
  for (Expr &statement : expr.mutableBodyArgumentsSpan()) {
    dropWrittenTypes(statement, dropTemplateArguments);
  }
}

std::string aliasFreeType(const std::string &text,
                          const std::unordered_map<std::string, std::string> &uniqueShortTypes) {
  if (text == "int") {
    return "i32";
  }
  if (text == "float") {
    return "f32";
  }
  if (!text.empty() && text.front() != '/' && text.find('<') == std::string::npos) {
    const auto found = uniqueShortTypes.find(text);
    if (found != uniqueShortTypes.end()) {
      return found->second;
    }
  }
  return text;
}

// Maps unqualified type names to their full path when exactly one type definition in `definitions` has that leaf name,
// so `[String] x{...}` (`"String"`) and `x{...}` (`"/std/text/String"`) compare equal without conflating ambiguous names.
std::unordered_map<std::string, std::string>
buildUniqueShortTypeMap(const std::vector<Definition> &definitions) {
  std::unordered_map<std::string, std::string> map;
  std::unordered_map<std::string, bool> ambiguous;
  for (const Definition &definition : definitions) {
    if (!declaresFields(definition) || definition.fullPath.empty()) {
      continue;
    }
    const size_t slash = definition.fullPath.rfind('/');
    const std::string leaf =
        slash == std::string::npos ? definition.fullPath : definition.fullPath.substr(slash + 1);
    if (leaf.empty()) {
      continue;
    }
    const auto [it, inserted] = map.emplace(leaf, definition.fullPath);
    if (!inserted && it->second != definition.fullPath) {
      ambiguous[leaf] = true;
    }
  }
  for (const auto &[leaf, ignored] : ambiguous) {
    map.erase(leaf);
  }
  return map;
}

// The written type of every local binding of the definitions that are not generic and declare no fields, and with
// `dropTemplateArguments` the template arguments of their calls.
void dropWrittenTypes(std::vector<Definition> &definitions, bool dropTemplateArguments) {
  for (Definition &definition : definitions) {
    if (declaresFields(definition) || !definition.templateArgs.empty()) {
      continue;
    }
    for (Expr &statement : definition.statements) {
      dropWrittenTypes(statement, dropTemplateArguments);
    }
    if (definition.returnExpr.has_value()) {
      dropWrittenTypes(*definition.returnExpr, dropTemplateArguments);
    }
  }
}

// Reads a method call `x.f(a)` as the free call `f(x, a)` in every definition that is not generic: the validated
// definitions say which target each call resolved to, so the parsed ones only need to agree on the shape.
void unifyMethodCalls(Expr &expr) {
  if (expr.isMethodCall && !expr.isFieldAccess && !expr.args().empty()) {
    expr.isMethodCall = false;
  }
  for (Expr &argument : expr.mutableArgsSpan()) {
    unifyMethodCalls(argument);
  }
  for (Expr &statement : expr.mutableBodyArgumentsSpan()) {
    unifyMethodCalls(statement);
  }
}

// The text of a published string: the field when the fact holds it, else the interned one.
std::string factText(const SemanticProgram &program, const std::string &text, SymbolId id) {
  if (!text.empty() || id == InvalidSymbolId) {
    return text;
  }
  return std::string(semanticProgramResolveCallTargetString(program, id));
}

} // namespace

std::string callCanonicalProgramText(const CompilePipelineOutput &output) {
  const AstPrinter printer;
  std::string text;
  // The definitions with every call printed through the path it resolved to, so `count(v)` and `v.count()` agree when
  // they reach the same target and differ when they do not.
  for (const Definition &definition : output.program.definitions) {
    text += definition.fullPath + printer.printDefinitionSignature(definition) + "\n" +
            printer.printDefinitionBody(definition) + "\n";
  }
  Program executions;
  executions.executions = output.program.executions;
  text += printer.print(executions);
  Program generics;
  generics.definitions = output.parsedDefinitions;
  for (Definition &definition : generics.definitions) {
    if (!definition.templateArgs.empty()) {
      continue;
    }
    for (Expr &statement : definition.statements) {
      unifyMethodCalls(statement);
    }
    if (definition.returnExpr.has_value()) {
      unifyMethodCalls(*definition.returnExpr);
    }
  }
  return text + std::string(1, '\0') + printer.print(generics);
}

std::string canonicalProgramText(const CompilePipelineOutput &output) {
  const AstPrinter printer;
  Program generics;
  generics.definitions = output.parsedDefinitions;
  return printer.print(output.program) + std::string(1, '\0') + printer.print(generics);
}

std::string inferredCanonicalProgramText(const CompilePipelineOutput &output) {
  const AstPrinter printer;
  Program program = output.program;
  dropWrittenTypes(program.definitions, false);
  Program generics;
  generics.definitions = output.parsedDefinitions;
  // The definitions as parsed hold every body as written, so the types and the template arguments of the calls are left
  // out there too (the validated definitions above hold what they resolved to), except in generics.
  dropWrittenTypes(generics.definitions, true);
  std::string text = printer.print(program) + std::string(1, '\0') + printer.print(generics);
  text += std::string(1, '\0');
  const std::unordered_map<std::string, std::string> uniqueShortTypes =
      buildUniqueShortTypeMap(output.program.definitions);
  const SemanticProgram &product = output.semanticProgram;
  for (const SemanticProgramBindingFact *fact : semanticProgramBindingFactView(product)) {
    if (factText(product, fact->siteKind, fact->siteKindId) != "local") {
      continue;
    }
    text += factText(product, fact->scopePath, fact->scopePathId) + "|" +
            factText(product, fact->name, fact->nameId) + "|" +
            aliasFreeType(factText(product, fact->bindingTypeText, fact->bindingTypeTextId),
                          uniqueShortTypes) +
            "|" + (fact->isMutable ? "mut" : "") + "\n";
  }
  return text;
}

bool isIncrementallyLintableDefinition(const Definition &definition) {
  return !declaresFields(definition) && definition.templateArgs.empty();
}

std::string printNormalizedParsedDefinition(const Definition &definition, int mode) {
  const AstPrinter printer;
  if (mode == 0) {
    Program single;
    single.definitions.push_back(definition);
    return printer.print(single);
  }
  Program single;
  single.definitions.push_back(definition);
  if (mode == 1) {
    dropWrittenTypes(single.definitions, true);
  } else if (mode == 2) {
    for (Definition &def : single.definitions) {
      if (!def.templateArgs.empty()) {
        continue;
      }
      for (Expr &statement : def.statements) {
        unifyMethodCalls(statement);
      }
      if (def.returnExpr.has_value()) {
        unifyMethodCalls(*def.returnExpr);
      }
    }
  }
  return printer.print(single);
}

std::string canonicalSubsetText(const CompilePipelineOutput &output,
                                const std::unordered_set<std::string> &defPaths) {
  const AstPrinter printer;
  Program subset;
  Program parsedSubset;
  for (const Definition &def : output.program.definitions) {
    if (defPaths.count(def.fullPath) != 0) {
      subset.definitions.push_back(def);
    }
  }
  for (const Definition &def : output.parsedDefinitions) {
    if (defPaths.count(def.fullPath) != 0) {
      parsedSubset.definitions.push_back(def);
    }
  }
  return printer.print(subset) + std::string(1, '\0') + printer.print(parsedSubset);
}

std::string callCanonicalSubsetText(const CompilePipelineOutput &output,
                                    const std::unordered_set<std::string> &defPaths) {
  const AstPrinter printer;
  std::string text;
  for (const Definition &definition : output.program.definitions) {
    if (defPaths.count(definition.fullPath) == 0) {
      continue;
    }
    text += definition.fullPath + printer.printDefinitionSignature(definition) + "\n" +
            printer.printDefinitionBody(definition) + "\n";
  }
  Program generics;
  for (const Definition &def : output.parsedDefinitions) {
    if (defPaths.count(def.fullPath) != 0) {
      generics.definitions.push_back(def);
    }
  }
  for (Definition &definition : generics.definitions) {
    if (!definition.templateArgs.empty()) {
      continue;
    }
    for (Expr &statement : definition.statements) {
      unifyMethodCalls(statement);
    }
    if (definition.returnExpr.has_value()) {
      unifyMethodCalls(*definition.returnExpr);
    }
  }
  return text + std::string(1, '\0') + printer.print(generics);
}

std::unordered_map<std::string, std::string>
buildCanonicalUniqueShortTypeMap(const std::vector<Definition> &definitions) {
  return buildUniqueShortTypeMap(definitions);
}

std::string inferredCanonicalSubsetText(
    const CompilePipelineOutput &output,
    const std::unordered_set<std::string> &defPaths,
    const std::unordered_map<std::string, std::string> *precomputedUniqueShortTypes) {
  const AstPrinter printer;
  Program program;
  Program generics;
  for (const Definition &def : output.program.definitions) {
    if (defPaths.count(def.fullPath) != 0) {
      program.definitions.push_back(def);
    }
  }
  dropWrittenTypes(program.definitions, false);
  for (const Definition &def : output.parsedDefinitions) {
    if (defPaths.count(def.fullPath) != 0) {
      generics.definitions.push_back(def);
    }
  }
  dropWrittenTypes(generics.definitions, true);
  std::string text = printer.print(program) + std::string(1, '\0') + printer.print(generics);
  text += std::string(1, '\0');
  std::unordered_map<std::string, std::string> ownedUniqueShortTypes;
  const std::unordered_map<std::string, std::string> *uniqueShortTypesPtr =
      precomputedUniqueShortTypes;
  if (uniqueShortTypesPtr == nullptr) {
    ownedUniqueShortTypes = buildUniqueShortTypeMap(output.program.definitions);
    uniqueShortTypesPtr = &ownedUniqueShortTypes;
  }
  const std::unordered_map<std::string, std::string> &uniqueShortTypes = *uniqueShortTypesPtr;
  const SemanticProgram &product = output.semanticProgram;
  for (const SemanticProgramBindingFact *fact : semanticProgramBindingFactView(product)) {
    if (factText(product, fact->siteKind, fact->siteKindId) != "local") {
      continue;
    }
    const std::string scope = factText(product, fact->scopePath, fact->scopePathId);
    if (defPaths.count(scope) == 0) {
      continue;
    }
    text += scope + "|" + factText(product, fact->name, fact->nameId) + "|" +
            aliasFreeType(factText(product, fact->bindingTypeText, fact->bindingTypeTextId),
                          uniqueShortTypes) +
            "|" + (fact->isMutable ? "mut" : "") + "\n";
  }
  return text;
}

namespace {

bool templateArgEqual(const TemplateArgument &a, const TemplateArgument &b) {
  return a.kind == b.kind && a.text == b.text && a.integerValue == b.integerValue;
}

bool templateArgsEqual(const std::vector<TemplateArgument> &a,
                       const std::vector<TemplateArgument> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (!templateArgEqual(a[i], b[i])) {
      return false;
    }
  }
  return true;
}

bool transformEqual(const Transform &a, const Transform &b) {
  return a.name == b.name && a.phase == b.phase && a.isPackExpansion == b.isPackExpansion &&
         a.isAstTransformHook == b.isAstTransformHook && a.templateArgs == b.templateArgs &&
         a.arguments == b.arguments &&
         templateArgsEqual(a.templateArgDetails, b.templateArgDetails) &&
         a.requirementPredicates.size() == b.requirementPredicates.size();
}

bool transformsEqual(const std::vector<Transform> &a, const std::vector<Transform> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (!transformEqual(a[i], b[i])) {
      return false;
    }
  }
  return true;
}

bool exprEqual(const Expr &a, const Expr &b);

bool exprSpanEqual(std::span<const Expr> a, std::span<const Expr> b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    if (!exprEqual(a[i], b[i])) {
      return false;
    }
  }
  return true;
}

bool exprEqual(const Expr &a, const Expr &b) {
  if (a.kind() != b.kind() || a.isBinding != b.isBinding ||
      a.isBraceConstructor != b.isBraceConstructor || a.isMethodCall != b.isMethodCall ||
      a.isFieldAccess != b.isFieldAccess || a.isLambda != b.isLambda || a.isSpread != b.isSpread ||
      a.hasBodyArguments != b.hasBodyArguments || a.isUnsigned != b.isUnsigned ||
      a.hasImplicitSuffix != b.hasImplicitSuffix || a.intWidth != b.intWidth ||
      a.floatWidth != b.floatWidth || a.wideLiteral != b.wideLiteral ||
      a.boolValue != b.boolValue) {
    return false;
  }
  switch (a.kind()) {
  case Expr::Kind::Literal:
    return a.literalValue() == b.literalValue() && transformsEqual(a.transforms(), b.transforms());
  case Expr::Kind::BoolLiteral:
    return a.boolValue == b.boolValue && transformsEqual(a.transforms(), b.transforms());
  case Expr::Kind::FloatLiteral:
    return a.floatValue() == b.floatValue() && transformsEqual(a.transforms(), b.transforms());
  case Expr::Kind::StringLiteral:
    return a.stringValue() == b.stringValue() && transformsEqual(a.transforms(), b.transforms());
  case Expr::Kind::Name:
    return a.name() == b.name() && a.namespacePrefix() == b.namespacePrefix() &&
           transformsEqual(a.transforms(), b.transforms());
  case Expr::Kind::Call:
    return a.name() == b.name() && a.namespacePrefix() == b.namespacePrefix() &&
           a.templateArgs() == b.templateArgs() &&
           templateArgsEqual(a.templateArgDetails(), b.templateArgDetails()) &&
           a.argNames() == b.argNames() && a.lambdaCaptures() == b.lambdaCaptures() &&
           transformsEqual(a.transforms(), b.transforms()) && exprSpanEqual(a.args(), b.args()) &&
           exprSpanEqual(a.bodyArguments(), b.bodyArguments());
  }
  return false;
}

} // namespace

bool parsedDefinitionsStructurallyEqual(const Definition &a, const Definition &b) {
  if (a.name != b.name || a.fullPath != b.fullPath || a.namespacePrefix != b.namespacePrefix ||
      a.hasReturnStatement != b.hasReturnStatement || a.isNested != b.isNested ||
      a.isGeneratedLambdaClosure != b.isGeneratedLambdaClosure ||
      a.lambdaDeclaresEffects != b.lambdaDeclaresEffects ||
      a.isGeneratedFunctionCall != b.isGeneratedFunctionCall ||
      a.isGeneratedFunctionForwarder != b.isGeneratedFunctionForwarder ||
      a.isGeneratedFunctionBox != b.isGeneratedFunctionBox || a.templateArgs != b.templateArgs ||
      a.templateArgIsPack != b.templateArgIsPack ||
      a.templatePackBindings.size() != b.templatePackBindings.size() ||
      a.contractClauses.size() != b.contractClauses.size() ||
      a.sumVariants.size() != b.sumVariants.size() ||
      a.returnExpr.has_value() != b.returnExpr.has_value()) {
    return false;
  }
  if (!transformsEqual(a.transforms, b.transforms) ||
      !exprSpanEqual(a.parameters, b.parameters) || !exprSpanEqual(a.statements, b.statements)) {
    return false;
  }
  if (a.returnExpr.has_value() && !exprEqual(*a.returnExpr, *b.returnExpr)) {
    return false;
  }
  return true;
}

bool parsedExecutionsStructurallyEqual(const std::vector<Execution> &a,
                                        const std::vector<Execution> &b) {
  if (a.size() != b.size()) {
    return false;
  }
  for (size_t i = 0; i < a.size(); ++i) {
    const Execution &ea = a[i];
    const Execution &eb = b[i];
    if (ea.name != eb.name || ea.fullPath != eb.fullPath ||
        ea.namespacePrefix != eb.namespacePrefix || ea.hasBodyArguments != eb.hasBodyArguments ||
        ea.templateArgs != eb.templateArgs || ea.templateArgIsPack != eb.templateArgIsPack ||
        !templateArgsEqual(ea.templateArgDetails, eb.templateArgDetails) ||
        ea.argumentNames != eb.argumentNames || !transformsEqual(ea.transforms, eb.transforms) ||
        !exprSpanEqual(ea.arguments, eb.arguments) ||
        !exprSpanEqual(ea.bodyArguments, eb.bodyArguments)) {
      return false;
    }
  }
  return true;
}

} // namespace primec
