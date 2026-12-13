#include "third_party/doctest.h"

#include "primec/ast/Ast.h"
#include "primec/ast/AstMemory.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/frontend/SymbolInterner.h"
#include "primec/frontend/TypeTable.h"
#include "primec/support/TypeText.h"
#include "primec/pipeline/CompilePipeline.h"
#include "test_semantics_helpers.h"

#include <memory>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.semantics.type_table");

TEST_CASE("compact expr layout stays under 128 bytes and preserves payload transitions") {
  static_assert(sizeof(primec::Expr) < 128, "Expr must remain compact (< 128 bytes)");
  CHECK(sizeof(primec::Expr) < 128);

  primec::Expr literal;
  CHECK(literal.kind() == primec::Expr::Kind::Literal);
  literal.setLiteralValue(42);
  CHECK(literal.literalValue() == 42);
  CHECK(literal.args().empty());
  CHECK(literal.transforms().empty());

  primec::Expr ident;
  ident.setKind(primec::Expr::Kind::Name);
  ident.setName("value");
  ident.setSourceName("value");
  const primec::Expr::NamePayload *nameData = ident.namePayloadPtr();
  REQUIRE(nameData != nullptr);
  CHECK_FALSE(nameData->cold.hasValue());
  CHECK(ident.sourceName() == "value");

  ident.setName("renamed");
  CHECK(ident.name() == "renamed");
  CHECK(ident.sourceName() == "value");

  // Promoting a named binding to a call preserves name, sourceName, and transforms.
  ident.mutableTransforms().push_back(primec::Transform{"i32", {}, {}});
  ident.mutableArgs().push_back(literal);
  CHECK(ident.kind() == primec::Expr::Kind::Call);
  CHECK(ident.name() == "renamed");
  CHECK(ident.sourceName() == "value");
  REQUIRE(ident.transforms().size() == 1);
  CHECK(ident.transforms().front().name == "i32");
  REQUIRE(ident.args().size() == 1);
  CHECK(ident.args().front().literalValue() == 42);

  // Matching sourceName on a Call reuses inline name storage without allocating cold storage.
  primec::Expr callExpr(primec::Expr::Kind::Call);
  callExpr.setName("compute");
  callExpr.setSourceName("compute");
  REQUIRE(callExpr.callPayloadPtr() != nullptr);
  CHECK_FALSE(callExpr.callPayloadPtr()->cold.hasValue());
  CHECK(callExpr.sourceName() == "compute");
  callExpr.setName("compute_spec");
  CHECK(callExpr.sourceName() == "compute");
}

TEST_CASE(
    "ast memory accounting tracks cold call, transform predicate, sum variant, and map heap") {
  primec::Program emptyProgram;
  const primec::ProgramHeapEstimateStats baseline = primec::estimateProgramHeap(emptyProgram);

  primec::Program richProgram;
  primec::Definition def;
  def.name = "Box";
  def.fullPath = "/Box";
  def.namespacePrefix = "";
  def.instanceOfTemplate = "/GenericBox";
  def.instanceTemplateArgs = {"/std/collections/vector/Vector<i32>"};
  def.instanceRequestedBy = "/main";

  primec::Transform req;
  req.name = "requires";
  req.resolvedPath = "/Box/requires";
  primec::Transform::RequirementPredicate pred;
  pred.kind = primec::RequirementPredicateKind::Relation;
  pred.predicateName = "same_type";
  pred.relationOperator = "==";
  pred.sourceText = "T == i32";
  pred.operands.push_back(
      {primec::RequirementPredicateOperandKind::TypeFact, "T", "handle:T", 1, 1});
  req.requirementPredicates.push_back(std::move(pred));
  def.transforms.push_back(std::move(req));

  primec::SumVariant variant;
  variant.name = "Some";
  variant.hasPayload = true;
  variant.payloadType = "/std/collections/vector/Vector";
  variant.payloadTemplateArgs = {"string"};
  variant.payloadTypeText = "/std/collections/vector/Vector<string>";
  def.sumVariants.push_back(std::move(variant));

  primec::Expr lambdaCall(primec::Expr::Kind::Call);
  lambdaCall.setName("lambda");
  lambdaCall.setSourceName("lambda");
  lambdaCall.setResolvedCallPath("/Box/__lambda0");
  lambdaCall.isLambda = true;
  lambdaCall.mutableLambdaCaptures().push_back("capturedOuterValue");
  primec::Expr initCapture(primec::Expr::Kind::Call);
  initCapture.setName("initCap");
  initCapture.isBinding = true;
  initCapture.mutableArgs().push_back(primec::Expr(primec::Expr::Kind::StringLiteral));
  initCapture.mutableArgs().back().setStringValue("\"long-capture-initializer-text-beyond-sso\"");
  lambdaCall.mutableLambdaInitCaptures().push_back(std::move(initCapture));
  def.statements.push_back(std::move(lambdaCall));

  richProgram.definitions.push_back(std::move(def));
  richProgram.templateDefinitionPaths.push_back("/GenericBox");
  richProgram.operatorRewriteDemand.push_back("/std/math/vec2_add_internal");
  richProgram.inferredEffects["/Box"] = {"heap_alloc", "io_out"};

  const primec::ProgramHeapEstimateStats beforeRelease = primec::estimateProgramHeap(richProgram);
  CHECK(beforeRelease.definitions == 1);
  CHECK(beforeRelease.exprs == 3);
  CHECK(beforeRelease.transforms == 1);
  CHECK(beforeRelease.strings > baseline.strings);
  CHECK(beforeRelease.dynamicBytes > baseline.dynamicBytes);

  primec::releaseLoweredAstBodies(richProgram);
  const primec::ProgramHeapEstimateStats afterRelease = primec::estimateProgramHeap(richProgram);
  CHECK(afterRelease.dynamicBytes < beforeRelease.dynamicBytes);
  CHECK(richProgram.definitions.front().statements.empty());
}

TEST_CASE("type table interns builtins and compound types structurally and deterministically") {
  primec::SymbolInterner symbols;
  primec::TypeTable types;

  CHECK(types.empty());
  CHECK(types.internBuiltin(primec::TypeKind::Named, symbols) == primec::InvalidTypeId);

  const primec::TypeId intId = types.internFromText("int", symbols);
  const primec::TypeId i32Id = types.internFromText("i32", symbols);
  const primec::TypeId builtinI32 = types.internBuiltin(primec::TypeKind::I32, symbols);
  CHECK(intId != primec::InvalidTypeId);
  CHECK(intId == i32Id);
  CHECK(intId == builtinI32);
  CHECK(types.kind(intId) == primec::TypeKind::I32);
  CHECK(types.canonicalText(intId) == "i32");

  const primec::TypeId floatId = types.internFromText("float", symbols);
  const primec::TypeId f32Id = types.internFromText("f32", symbols);
  CHECK(floatId == f32Id);
  CHECK(types.kind(floatId) == primec::TypeKind::F32);

  const primec::TypeId neverId = types.internFromText("never", symbols);
  const primec::TypeId voidId = types.internFromText("void", symbols);
  CHECK(neverId != primec::InvalidTypeId);
  CHECK(voidId != primec::InvalidTypeId);
  CHECK(neverId != voidId);
  CHECK(types.kind(neverId) == primec::TypeKind::Void);
  CHECK(types.canonicalText(neverId) == "never");

  const primec::TypeId arrayA = types.internFromText("array< i32 , 4 >", symbols);
  const primec::TypeId arrayB = types.internFromText("array<int, 4>", symbols);
  CHECK(arrayA != primec::InvalidTypeId);
  CHECK(arrayA == arrayB);
  const primec::CanonicalType *arrayEntry = types.resolve(arrayA);
  REQUIRE(arrayEntry != nullptr);
  CHECK(arrayEntry->kind == primec::TypeKind::Array);
  REQUIRE(arrayEntry->typeArgs.size() == 1);
  CHECK(arrayEntry->typeArgs.front() == i32Id);
  REQUIRE(arrayEntry->valueArgs.size() == 1);
  CHECK(symbols.resolve(arrayEntry->valueArgs.front()) == "4");

  const primec::TypeId resultId =
      types.internFromText("Result</app/Pair<string, i32>, FileError>", symbols);
  const primec::CanonicalType *resultEntry = types.resolve(resultId);
  REQUIRE(resultEntry != nullptr);
  CHECK(resultEntry->kind == primec::TypeKind::Result);
  CHECK(resultEntry->hasValue);
  REQUIRE(resultEntry->typeArgs.size() == 2);
  CHECK(types.kind(resultEntry->typeArgs[0]) == primec::TypeKind::Struct);
  CHECK(types.canonicalText(resultEntry->typeArgs[1]) == "FileError");

  const primec::TypeId namedGenericId = types.internFromText("Box<i32>", symbols);
  CHECK(types.kind(namedGenericId) == primec::TypeKind::Named);

  const primec::TypeId structId = types.internFromText("/app/Widget", symbols);
  CHECK(types.kind(structId) == primec::TypeKind::Struct);
  CHECK(types.lookupByText("/app/Widget") == structId);
}

TEST_CASE("type table copy and move preserve lookups after source destruction") {
  primec::SymbolInterner symbols;
  auto source = std::make_unique<primec::TypeTable>();
  const std::string longType =
      "/app/deeply/nested/module/WithVeryLongTypeNameThatExceedsSmallStringBuffer<i64, string>";
  const primec::TypeId longId = source->internFromText(longType, symbols);
  REQUIRE(longId != primec::InvalidTypeId);

  primec::TypeTable copied(*source);
  source.reset();

  CHECK(copied.lookupByText(longType) == longId);
  CHECK(copied.canonicalText(longId) == longType);

  auto movedFrom = std::make_unique<primec::TypeTable>(copied);
  primec::TypeTable moved(std::move(*movedFrom));
  movedFrom->clear();
  movedFrom.reset();

  CHECK(moved.lookupByText(longType) == longId);
  CHECK(moved.canonicalText(longId) == longType);
}

TEST_CASE("semantic program publishes interned TypeIds alongside facts") {
  const std::string source = R"(
[struct]
Point {
  [i32] x{0}
  [i32] y{0}
}

[i32]
sum_point([Point] p) {
  [auto] total{p.x + p.y}
  return(total)
}

[i32]
main() {
  [Point] origin{Point{1, 2}}
  return(sum_point(origin))
}
)";
  const std::filesystem::path tempPath = makeTempSemanticSourcePath();
  {
    std::ofstream file(tempPath);
    REQUIRE(file.good());
    file << source;
  }

  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  options.dumpStage = "semantic-product";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);

  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  std::string error;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  REQUIRE(ok);
  REQUIRE(output.hasSemanticProgram);
  CHECK_FALSE(output.semanticProgram.typeTable.empty());
  CHECK_FALSE(output.semanticProgram.symbolInterner.empty());

  REQUIRE_FALSE(output.semanticProgram.callableSummaries.empty());
  for (const auto &summary : output.semanticProgram.callableSummaries) {
    CHECK(summary.returnTypeId != primec::InvalidTypeId);
    CHECK(primec::semanticProgramResolveType(output.semanticProgram, summary.returnTypeId) !=
          nullptr);
  }
  REQUIRE_FALSE(output.semanticProgram.structFieldMetadata.empty());
  for (const auto &field : output.semanticProgram.structFieldMetadata) {
    CHECK(field.bindingTypeId != primec::InvalidTypeId);
    CHECK(primec::semanticProgramResolveTypeText(output.semanticProgram, field.bindingTypeId) ==
          "i32");
  }
  REQUIRE_FALSE(output.semanticProgram.bindingFacts.empty());
  bool sawPointBinding = false;
  for (const auto &fact : output.semanticProgram.bindingFacts) {
    CHECK(fact.bindingTypeId != primec::InvalidTypeId);
    if (primec::semanticProgramResolveTypeText(output.semanticProgram, fact.bindingTypeId) ==
        "/Point") {
      sawPointBinding = true;
    }
  }
  CHECK(sawPointBinding);
  REQUIRE_FALSE(output.semanticProgram.localAutoFacts.empty());
  CHECK(output.semanticProgram.localAutoFacts.front().bindingTypeId != primec::InvalidTypeId);
  CHECK(primec::semanticProgramResolveTypeText(
            output.semanticProgram, output.semanticProgram.localAutoFacts.front().bindingTypeId) ==
        "i32");
}

TEST_CASE(
    "range for over a call publishes the local-auto fact of the hidden range, not of the index") {
  const std::string source = R"(
import /std/collections/*

[effects(heap_alloc)]
squares([i32] n) {
  [vector<i32> mut] out{vector<i32>()}
  for([i32 mut] i{0}; i < n; ++i) {
    out.push(i * i)
  }
  return(out)
}

[effects(heap_alloc)]
main() {
  [i32 mut] sum{0}
  for([i32] square : squares(4)) {
    sum = sum + square
  }
  return(sum)
}
)";
  const std::filesystem::path tempPath = makeTempSemanticSourcePath();
  {
    std::ofstream file(tempPath);
    REQUIRE(file.good());
    file << source;
  }

  primec::Options options;
  options.inputPath = tempPath.string();
  options.entryPath = "/main";
  options.dumpStage = "semantic-product";
  primec::addDefaultStdlibInclude(options.inputPath, options.importPaths);

  primec::CompilePipelineOutput output;
  primec::CompilePipelineErrorStage errorStage = primec::CompilePipelineErrorStage::None;
  std::string error;
  const bool ok = primec::runCompilePipeline(options, output, errorStage, error);
  std::error_code ec;
  std::filesystem::remove(tempPath, ec);
  REQUIRE(ok);
  REQUIRE(output.hasSemanticProgram);

  const auto &program = output.semanticProgram;
  bool sawHiddenRange = false;
  for (const auto &fact : program.localAutoFacts) {
    const std::string name(
        primec::semanticProgramResolveCallTargetString(program, fact.bindingNameId));
    CHECK(name != "__range_for_index_0");
    if (name == "__range_for_items_0") {
      sawHiddenRange = true;
      CHECK(primec::semanticProgramResolveTypeText(program, fact.bindingTypeId) == "vector<i32>");
    }
  }
  CHECK(sawHiddenRange);
  bool sawIndex = false;
  for (const auto &fact : program.bindingFacts) {
    const std::string name(primec::semanticProgramResolveCallTargetString(program, fact.nameId));
    if (name == "__range_for_index_0") {
      sawIndex = true;
      CHECK(primec::semanticProgramResolveTypeText(program, fact.bindingTypeId) == "i32");
    }
  }
  CHECK(sawIndex);
}

TEST_CASE("canonical type split matches splitTemplateTypeName on its text") {
  primec::SymbolInterner symbols;
  primec::TypeTable table;
  const char *const spellings[] = {"array<i32>",
                                   "map<string, vector<i32>>",
                                   "Result<i32, /pkg/Error>",
                                   "Pointer</Point, 2>",
                                   "array<i32, 4>",
                                   "/pkg/Box<array<u8>, Reference<i32>>",
                                   "Foo<3, i32>"};
  for (const char *spelling : spellings) {
    const primec::TypeId id = table.internFromText(spelling, symbols);
    REQUIRE(id != primec::InvalidTypeId);
    const primec::CanonicalType *type = table.resolve(id);
    REQUIRE(type != nullptr);
    std::string_view base;
    std::string_view args;
    REQUIRE(primec::splitCanonicalType(*type, base, args));
    std::string expectedBase;
    std::string expectedArgs;
    REQUIRE(primec::splitTemplateTypeName(type->canonicalText, expectedBase, expectedArgs));
    CHECK(base == expectedBase);
    CHECK(args == expectedArgs);
  }
  for (const char *plain : {"i32", "/Point", "fn(i32)"}) {
    const primec::CanonicalType *type = table.resolve(table.internFromText(plain, symbols));
    REQUIRE(type != nullptr);
    std::string_view base;
    std::string_view args;
    CHECK_FALSE(primec::splitCanonicalType(*type, base, args));
  }
}

TEST_SUITE_END();
