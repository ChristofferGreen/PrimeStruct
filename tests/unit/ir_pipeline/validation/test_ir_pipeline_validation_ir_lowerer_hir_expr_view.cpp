#include "test_ir_pipeline_validation_helpers.h"
#include "tests/support/AstFactsScope.h"
#include "tests/support/ir_lowerer/IrLowererHirExprView.h"

#include <fstream>
#include <optional>
#include <string>

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

using primec::Expr;
using primec::ir_lowerer::HirExprView;

struct ViewTally {
  size_t nodes = 0;
  size_t fromHir = 0;
  size_t withLabels = 0;
  size_t withTransforms = 0;
  size_t withTemplateArgs = 0;
  size_t withBodyArguments = 0;
  size_t literals = 0;
  size_t strings = 0;
  size_t floats = 0;
};

bool sameKind(primec::HirAstNodeKind view, Expr::Kind expr) {
  switch (expr) {
  case Expr::Kind::Literal:
    return view == primec::HirAstNodeKind::Literal;
  case Expr::Kind::BoolLiteral:
    return view == primec::HirAstNodeKind::BoolLiteral;
  case Expr::Kind::FloatLiteral:
    return view == primec::HirAstNodeKind::FloatLiteral;
  case Expr::Kind::StringLiteral:
    return view == primec::HirAstNodeKind::StringLiteral;
  case Expr::Kind::Call:
    return view == primec::HirAstNodeKind::Call;
  case Expr::Kind::Name:
    return view == primec::HirAstNodeKind::Name;
  }
  return false;
}

// Every accessor of the view against the `Expr` it stands for, and the same for every child.
void checkView(const HirExprView &view, const Expr &expr, ViewTally &tally) {
  ++tally.nodes;
  tally.fromHir += view.fromHir() ? 1 : 0;
  CHECK_FALSE(view.isNull());
  CHECK(sameKind(view.kind(), expr.kind()));
  CHECK(view.isLiteral() == expr.isLiteral());
  CHECK(view.isBoolLiteral() == expr.isBoolLiteral());
  CHECK(view.isFloatLiteral() == expr.isFloatLiteral());
  CHECK(view.isStringLiteral() == expr.isStringLiteral());
  CHECK(view.isCall() == expr.isCall());
  CHECK(view.isName() == expr.isName());
  CHECK(view.name() == expr.name());
  CHECK(view.namespacePrefix() == expr.namespacePrefix());
  CHECK(view.resolvedCallPath() == expr.resolvedCallPath());
  CHECK(view.sourceName() == expr.sourceName());
  CHECK(view.literalValue() == expr.literalValue());
  CHECK(view.boolValue() == expr.boolValue);
  CHECK(view.floatValue() == expr.floatValue());
  CHECK(view.stringValue() == expr.stringValue());
  CHECK(view.intWidth() == expr.intWidth);
  CHECK(view.floatWidth() == expr.floatWidth);
  CHECK(view.isUnsigned() == expr.isUnsigned);
  if (expr.isLiteral()) {
    CHECK(std::string(view.integerTypeName()) == expr.integerTypeName());
    ++tally.literals;
  }
  tally.strings += expr.isStringLiteral() ? 1 : 0;
  tally.floats += expr.isFloatLiteral() ? 1 : 0;
  CHECK(view.isBinding() == expr.isBinding);
  CHECK(view.isBraceConstructor() == expr.isBraceConstructor);
  CHECK(view.isMethodCall() == expr.isMethodCall);
  CHECK(view.isFieldAccess() == expr.isFieldAccess);
  CHECK(view.isLambda() == expr.isLambda);
  CHECK(view.isSpread() == expr.isSpread);
  CHECK(view.hasBodyArguments() == expr.hasBodyArguments);
  CHECK(view.semanticNodeId() == expr.semanticNodeId);
  CHECK(view.hirNodeId() == expr.hirNodeId());
  CHECK(view.sourceLine() == expr.sourceLine);
  CHECK(view.sourceColumn() == expr.sourceColumn);

  REQUIRE(view.templateArgCount() == expr.templateArgs().size());
  for (size_t i = 0; i < expr.templateArgs().size(); ++i) {
    CHECK(view.templateArg(i) == expr.templateArgs()[i]);
  }
  tally.withTemplateArgs += expr.templateArgs().empty() ? 0 : 1;

  REQUIRE(view.transformCount() == expr.transforms().size());
  for (size_t i = 0; i < expr.transforms().size(); ++i) {
    const primec::Transform &transform = expr.transforms()[i];
    const primec::ir_lowerer::HirExprTransformView seen = view.transform(i);
    CHECK(seen.name == transform.name);
    REQUIRE(seen.templateArgs.size() == transform.templateArgs.size());
    for (size_t j = 0; j < transform.templateArgs.size(); ++j) {
      CHECK(seen.templateArgs[j] == transform.templateArgs[j]);
    }
    REQUIRE(seen.arguments.size() == transform.arguments.size());
    for (size_t j = 0; j < transform.arguments.size(); ++j) {
      CHECK(seen.arguments[j] == transform.arguments[j]);
    }
  }
  tally.withTransforms += expr.transforms().empty() ? 0 : 1;

  REQUIRE(view.argCount() == expr.args().size());
  REQUIRE(view.args().size() == expr.args().size());
  for (size_t i = 0; i < expr.args().size(); ++i) {
    const std::optional<std::string> &label = expr.argNames().size() > i ? expr.argNames()[i] : std::nullopt;
    const std::optional<std::string_view> seen = view.argName(i);
    CHECK(seen.has_value() == label.has_value());
    if (seen.has_value() && label.has_value()) {
      CHECK(*seen == *label);
      ++tally.withLabels;
    }
    checkView(view.arg(i), expr.args()[i], tally);
  }
  size_t walked = 0;
  for (const HirExprView arg : view.args()) {
    CHECK(arg.semanticNodeId() == expr.args()[walked].semanticNodeId);
    ++walked;
  }
  CHECK(walked == expr.args().size());

  REQUIRE(view.bodyArgumentCount() == expr.bodyArguments().size());
  REQUIRE(view.bodyArguments().size() == expr.bodyArguments().size());
  for (size_t i = 0; i < expr.bodyArguments().size(); ++i) {
    checkView(view.bodyArgument(i), expr.bodyArguments()[i], tally);
  }
  tally.withBodyArguments += expr.bodyArguments().empty() ? 0 : 1;
}

} // namespace

TEST_CASE("hir expr view: every accessor matches the AST for every node of a program") {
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
  [f32] ratio{1.5f32}
  [u8] small{7u8}
  [bool] flag{true}
  if(total < 1) {
    total = add([a] 1, [b] 2)
  }
  [array<i32>] values{array<i32>(1, 2, 3)}
  print_line("sum")
  return(total + pair.left + values[1])
}
)";
  const std::filesystem::path tempPath = makeTempIrPipelineSourcePath();
  {
    std::ofstream file(tempPath);
    REQUIRE(file.good());
    file << source;
  }
  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);
  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  std::string error;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  INFO(error);
  REQUIRE(ok);

  primec::testing::AstFactsScope facts(output.program);
  ViewTally tally;
  for (const primec::Definition &definition : output.program.definitions) {
    if (definition.semanticNodeId == 0) {
      continue;
    }
    for (const Expr &parameter : definition.parameters) {
      checkView(HirExprView::of(parameter), parameter, tally);
    }
    for (const Expr &statement : definition.statements) {
      checkView(HirExprView::of(statement), statement, tally);
    }
    if (definition.returnExpr.has_value()) {
      checkView(HirExprView::of(*definition.returnExpr), *definition.returnExpr, tally);
    }
  }
  CHECK(tally.nodes > 40);
  CHECK(tally.fromHir > 40);
  CHECK(tally.withLabels > 0);
  CHECK(tally.withTransforms > 0);
  CHECK(tally.withTemplateArgs > 0);
  CHECK(tally.withBodyArguments > 0);
  CHECK(tally.literals > 0);
  CHECK(tally.strings > 0);
  CHECK(tally.floats > 0);
}

TEST_CASE("hir expr view: a node the lowering built answers from the overlay") {
  Expr literal;
  literal.setKind(Expr::Kind::Literal);
  literal.setLiteralValue(41);
  literal.intWidth = 64;
  literal.isUnsigned = true;
  literal.sourceLine = 3;
  literal.sourceColumn = 9;

  Expr label;
  label.setKind(Expr::Kind::Name);
  label.setName("total");

  Expr call;
  call.setKind(Expr::Kind::Call);
  call.setName("plus");
  call.setNamespacePrefix("/std/math");
  call.setResolvedCallPath("/std/math/plus");
  call.setSourceName("add");
  call.isMethodCall = true;
  call.hasBodyArguments = true;
  call.mutableArgs() = {literal, label};
  call.mutableArgNames() = {std::nullopt, std::optional<std::string>("rhs")};
  call.mutableBodyArguments() = {literal};
  call.mutableTemplateArgs() = {"i64", "u64"};
  primec::Transform transform;
  transform.name = "effects";
  transform.templateArgs = {"A"};
  transform.arguments = {"io_out", "heap_alloc"};
  call.mutableTransforms() = {transform};

  primec::ir_lowerer::HirExprOverlay overlay;
  const HirExprView view = overlay.adopt(call);
  CHECK_FALSE(view.fromHir());
  ViewTally tally;
  checkView(view, call, tally);
  CHECK(tally.nodes == 4);
  CHECK(tally.fromHir == 0);
  CHECK(tally.withLabels == 1);
  CHECK(tally.withTransforms == 1);
  CHECK(tally.withTemplateArgs == 1);
  CHECK(tally.withBodyArguments == 1);
  CHECK(std::string(view.arg(0).integerTypeName()) == "u64");
}

TEST_CASE("hir expr view: a rewritten copy of a program node answers from the overlay and keeps the HIR id") {
  const std::string source = "[i32]\nmain() {\n  return(1 + 2)\n}\n";
  const std::filesystem::path tempPath = makeTempIrPipelineSourcePath();
  {
    std::ofstream file(tempPath);
    REQUIRE(file.good());
    file << source;
  }
  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);
  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  std::string error;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  INFO(error);
  REQUIRE(ok);

  primec::testing::AstFactsScope facts(output.program);
  const primec::Definition *main = nullptr;
  for (const primec::Definition &definition : output.program.definitions) {
    if (definition.fullPath == "/main") {
      main = &definition;
    }
  }
  REQUIRE(main != nullptr);
  REQUIRE(main->returnExpr.has_value());
  Expr rewritten = *main->returnExpr;
  const uint64_t originalId = rewritten.semanticNodeId;
  REQUIRE(originalId != 0);
  rewritten.markRewritten();
  primec::ir_lowerer::HirExprOverlay overlay;
  const HirExprView view = overlay.adopt(rewritten);
  CHECK_FALSE(view.fromHir());
  CHECK(view.semanticNodeId() == 0);
  CHECK(view.hirNodeId() == originalId);
  ViewTally tally;
  checkView(view, rewritten, tally);
  // Its operands are untouched program nodes, so they answer from the HIR.
  CHECK(tally.fromHir == tally.nodes - 1);
}

TEST_CASE("hir expr view: a child without a node id still has a node of its own in the HIR") {
  Expr child;
  child.setKind(Expr::Kind::Name);
  child.setName("loose");
  Expr parent;
  parent.setKind(Expr::Kind::Call);
  parent.setName("wrap");
  parent.semanticNodeId = 4001;
  parent.mutableArgs() = {child};
  primec::Definition definition;
  definition.name = "main";
  definition.fullPath = "/main";
  definition.semanticNodeId = 4000;
  definition.statements = {parent};
  primec::Program program;
  program.definitions = {definition};

  primec::testing::AstFactsScope facts(program);
  const Expr &published = program.definitions.front().statements.front();
  const HirExprView view = HirExprView::of(published);
  REQUIRE(view.fromHir());
  REQUIRE(view.argCount() == 1);
  const HirExprView loose = view.arg(0);
  CHECK_FALSE(loose.isNull());
  CHECK(loose.fromHir());
  CHECK(loose.name() == "loose");
  CHECK(loose.isName());
}

TEST_SUITE_END();
