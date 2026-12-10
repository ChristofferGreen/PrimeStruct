#include "primec/pipeline/CanonicalProgramText.h"

#include "primec/ast/AstPrinter.h"
#include "primec/frontend/SemanticProduct.h"

#include <algorithm>
#include <array>
#include <span>
#include <string_view>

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

std::string aliasFreeType(const std::string &text) {
  if (text == "int") {
    return "i32";
  }
  if (text == "float") {
    return "f32";
  }
  return text;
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

// The text of a published string: the field when the fact holds it, else the interned one.
std::string factText(const SemanticProgram &program, const std::string &text, SymbolId id) {
  if (!text.empty() || id == InvalidSymbolId) {
    return text;
  }
  return std::string(semanticProgramResolveCallTargetString(program, id));
}

} // namespace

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
  const SemanticProgram &product = output.semanticProgram;
  for (const SemanticProgramBindingFact *fact : semanticProgramBindingFactView(product)) {
    if (factText(product, fact->siteKind, fact->siteKindId) != "local") {
      continue;
    }
    text += factText(product, fact->scopePath, fact->scopePathId) + "|" +
            factText(product, fact->name, fact->nameId) + "|" +
            aliasFreeType(factText(product, fact->bindingTypeText, fact->bindingTypeTextId)) + "|" +
            (fact->isMutable ? "mut" : "") + "\n";
  }
  return text;
}

} // namespace primec
