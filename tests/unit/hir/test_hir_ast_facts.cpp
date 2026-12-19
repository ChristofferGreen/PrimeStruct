#include "third_party/doctest.h"

#include "primec/hir/Hir.h"
#include "primec/hir/HirVerifier.h"
#include "primec/pipeline/CompilePipeline.h"
#include "../semantics/test_semantics_helpers.h"

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

bool compileToHir(const std::string &source,
                  primec::CompilePipelineOutput &output,
                  std::string &errorOut) {
  const std::filesystem::path tempPath = makeTempSemanticSourcePath();
  {
    std::ofstream file(tempPath);
    file << source;
  }
  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, errorOut);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  return ok && output.hasHirModule;
}

std::vector<std::string> texts(const primec::HirModule &module,
                               const std::vector<primec::SymbolId> &ids) {
  std::vector<std::string> out;
  for (const primec::SymbolId id : ids) {
    out.emplace_back(module.resolveSymbol(id));
  }
  return out;
}

void checkTransforms(const primec::HirModule &module,
                     const std::vector<primec::Transform> &expected,
                     const std::vector<primec::HirAstTransform> &actual) {
  REQUIRE(expected.size() == actual.size());
  for (size_t i = 0; i < expected.size(); ++i) {
    CHECK(module.resolveSymbol(actual[i].nameId) == expected[i].name);
    CHECK(texts(module, actual[i].templateArgIds) == expected[i].templateArgs);
    CHECK(texts(module, actual[i].argumentIds) == expected[i].arguments);
  }
}

void collectCallPaths(const primec::Expr &expr, std::vector<std::string> &out) {
  if (expr.kind() == primec::Expr::Kind::Call && !expr.resolvedCallPath().empty()) {
    out.push_back(expr.resolvedCallPath());
  }
  for (const primec::Expr &arg : expr.args()) {
    collectCallPaths(arg, out);
  }
  for (const primec::Expr &bodyArgument : expr.bodyArguments()) {
    collectCallPaths(bodyArgument, out);
  }
}

void collectEffectArguments(const primec::Expr &expr, std::vector<std::vector<std::string>> &out) {
  for (const primec::Transform &transform : expr.transforms()) {
    if (transform.name == "effects") {
      out.push_back(transform.arguments);
    }
  }
  for (const primec::Expr &arg : expr.args()) {
    collectEffectArguments(arg, out);
  }
  for (const primec::Expr &bodyArgument : expr.bodyArguments()) {
    collectEffectArguments(bodyArgument, out);
  }
}

struct Tally {
  size_t nodes = 0;
  size_t withTransforms = 0;
  size_t withTemplateArgs = 0;
  size_t withLabels = 0;
  size_t withBodyArguments = 0;
};

// Compares the facts of `expr` and everything below it with the AST; a node without an id has no entry.
void checkExpr(const primec::HirModule &module, const primec::Expr &expr, Tally &tally) {
  for (const primec::Expr &arg : expr.args()) {
    checkExpr(module, arg, tally);
  }
  for (const primec::Expr &bodyArgument : expr.bodyArguments()) {
    checkExpr(module, bodyArgument, tally);
  }
  if (expr.semanticNodeId == 0) {
    return;
  }
  const primec::HirAstNode *node = module.astNode(expr.semanticNodeId);
  REQUIRE(node != nullptr);
  ++tally.nodes;
  CHECK(module.resolveSymbol(node->nameId) == expr.name());
  CHECK(module.resolveSymbol(node->namespacePrefixId) == expr.namespacePrefix());
  CHECK(node->isBinding == expr.isBinding);
  CHECK(node->isMethodCall == expr.isMethodCall);
  CHECK(node->isBraceConstructor == expr.isBraceConstructor);
  CHECK(node->isFieldAccess == expr.isFieldAccess);
  CHECK(node->isLambda == expr.isLambda);
  CHECK(node->isSpread == expr.isSpread);
  CHECK(node->hasBodyArguments == expr.hasBodyArguments);
  CHECK(node->sourceLine == expr.sourceLine);
  CHECK(node->sourceColumn == expr.sourceColumn);
  checkTransforms(module, expr.transforms(), node->transforms);
  CHECK(texts(module, node->templateArgIds) == expr.templateArgs());
  REQUIRE(node->argNodeIds.size() == expr.args().size());
  for (size_t i = 0; i < expr.args().size(); ++i) {
    CHECK(node->argNodeIds[i] == expr.args()[i].semanticNodeId);
  }
  REQUIRE(node->bodyArgumentNodeIds.size() == expr.bodyArguments().size());
  REQUIRE(node->argNameIds.size() == expr.argNames().size());
  for (size_t i = 0; i < expr.argNames().size(); ++i) {
    const std::optional<std::string> &label = expr.argNames()[i];
    CHECK((node->argNameIds[i] != primec::InvalidSymbolId) == label.has_value());
    if (label.has_value()) {
      CHECK(module.resolveSymbol(node->argNameIds[i]) == *label);
      ++tally.withLabels;
    }
  }
  if (expr.isStringLiteral()) {
    CHECK(module.resolveSymbol(node->literalTextId) == expr.stringValue());
  }
  if (expr.isLiteral()) {
    CHECK(node->literalValue == expr.literalValue());
    CHECK(node->intWidth == expr.intWidth);
    CHECK(node->isUnsigned == expr.isUnsigned);
  }
  tally.withTransforms += expr.transforms().empty() ? 0 : 1;
  tally.withTemplateArgs += expr.templateArgs().empty() ? 0 : 1;
  tally.withBodyArguments += expr.bodyArguments().empty() ? 0 : 1;
}

} // namespace

TEST_SUITE_BEGIN("primestruct.semantics.hir");

TEST_CASE(
    "the HIR keeps the transforms, names, template arguments and children of every AST node") {
  const std::string source = R"(
[i32 effects(none)]
add([i32] a, [i32] b) {
  return(a + b)
}

[struct]
Pair {
  [i32] left{1}
  [i32] right{2}
}

[i32 effects(io_out)]
main() {
  [mut] total{0}
  [Pair] pair{[left] 3, [right] 4}
  if(total < 1) {
    total = add([a] 1, [b] 2)
  }
  [array<i32>] values{array<i32>(1, 2, 3)}
  print_line("sum")
  return(total + pair.left + values[1])
}
)";
  primec::CompilePipelineOutput output;
  std::string error;
  REQUIRE(compileToHir(source, output, error));
  const primec::HirModule &module = output.hirModule;
  CHECK(primec::verifyHirModule(module, error));

  Tally tally;
  size_t callables = 0;
  for (const primec::Definition &definition : output.program.definitions) {
    if (definition.semanticNodeId == 0) {
      continue;
    }
    const primec::HirAstCallable *callable = module.astCallable(definition.semanticNodeId);
    REQUIRE(callable != nullptr);
    ++callables;
    CHECK(module.resolveSymbol(callable->fullPathId) == definition.fullPath);
    CHECK(module.resolveSymbol(callable->nameId) == definition.name);
    CHECK_FALSE(callable->isExecution);
    checkTransforms(module, definition.transforms, callable->transforms);
    CHECK(texts(module, callable->templateArgIds) == definition.templateArgs);
    REQUIRE(callable->parameterNodeIds.size() == definition.parameters.size());
    REQUIRE(callable->statementNodeIds.size() == definition.statements.size());
    CHECK((callable->returnNodeId != 0) ==
          (definition.returnExpr.has_value() && definition.returnExpr->semanticNodeId != 0));
    std::vector<std::string> statementPaths;
    std::vector<std::string> returnPaths;
    std::vector<std::vector<std::string>> effectArguments;
    for (const primec::Expr &parameter : definition.parameters) {
      collectEffectArguments(parameter, effectArguments);
    }
    for (const primec::Expr &statement : definition.statements) {
      collectCallPaths(statement, statementPaths);
      collectEffectArguments(statement, effectArguments);
    }
    if (definition.returnExpr.has_value()) {
      collectCallPaths(*definition.returnExpr, returnPaths);
      collectEffectArguments(*definition.returnExpr, effectArguments);
    }
    CHECK(texts(module, callable->statementCallPathIds) == statementPaths);
    CHECK(texts(module, callable->returnCallPathIds) == returnPaths);
    REQUIRE(callable->effectsTransformArguments.size() == effectArguments.size());
    for (size_t i = 0; i < effectArguments.size(); ++i) {
      CHECK(texts(module, callable->effectsTransformArguments[i]) == effectArguments[i]);
    }
    CHECK(callable->isNested == definition.isNested);
    CHECK(module.resolveSymbol(callable->instanceOfTemplateId) == definition.instanceOfTemplate);
    for (const primec::Expr &parameter : definition.parameters) {
      checkExpr(module, parameter, tally);
    }
    for (const primec::Expr &statement : definition.statements) {
      checkExpr(module, statement, tally);
    }
    if (definition.returnExpr.has_value()) {
      checkExpr(module, *definition.returnExpr, tally);
    }
  }
  CHECK(callables >= 3);
  CHECK(module.astCallables.size() >= callables);
  CHECK(tally.nodes > 40);
  CHECK(tally.withTransforms > 0);
  CHECK(tally.withTemplateArgs > 0);
  CHECK(tally.withLabels > 0);
  CHECK(tally.withBodyArguments > 0);
}

TEST_CASE("the HIR verifier rejects an AST fact that names a missing child") {
  primec::CompilePipelineOutput output;
  std::string error;
  REQUIRE(compileToHir("[i32]\nmain() {\n  return(1 + 2)\n}\n", output, error));
  primec::HirModule module = std::move(output.hirModule);
  REQUIRE(primec::verifyHirModule(module, error));
  for (auto &[id, node] : module.astNodes) {
    if (!node.argNodeIds.empty()) {
      node.argNodeIds.front() = ~uint64_t{0};
      break;
    }
  }
  CHECK_FALSE(primec::verifyHirModule(module, error));
  CHECK(error.find("AST node") != std::string::npos);
}

TEST_CASE("the HIR verifier rejects a node id that two different AST nodes carried") {
  primec::CompilePipelineOutput output;
  std::string error;
  REQUIRE(compileToHir("[i32]\nmain() {\n  return(1 + 2)\n}\n", output, error));
  primec::HirModule module = std::move(output.hirModule);
  REQUIRE(primec::verifyHirModule(module, error));
  REQUIRE_FALSE(module.astNodes.empty());
  module.astNodeIdConflicts.push_back(module.astNodes.begin()->first);
  CHECK_FALSE(primec::verifyHirModule(module, error));
  CHECK(error.find("two different AST nodes") != std::string::npos);
}

TEST_SUITE_END();
