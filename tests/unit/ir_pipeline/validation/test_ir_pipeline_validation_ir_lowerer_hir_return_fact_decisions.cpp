#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "primec/hir/HirIndex.h"
#include "tests/support/ir_lowerer/IrLowererHirReturnFacts.h"

#include <string>
#include <utility>
#include <vector>

namespace {

using primec::ir_lowerer::HirCallReturnKindOutcome;
using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

// A module of structs and functions with calls of them named by their semantic node id.
struct DecisionFixture {
  primec::HirModule module;
  uint64_t nextNodeId = 1;

  primec::DefId addFunction(const std::string &path, const std::string &returnType) {
    primec::HirFunction function;
    function.id = static_cast<primec::DefId>(module.defTable.size() + 1);
    function.fullPathId = module.symbols.intern(path);
    function.returnTypeId = module.types.internFromText(returnType, module.symbols);
    module.defTable.push_back(
        {primec::HirDefKind::Function, static_cast<uint32_t>(module.functions.size())});
    module.defByPath[function.fullPathId] = function.id;
    module.functions.push_back(std::move(function));
    return module.functions.back().id;
  }

  void addStruct(const std::string &path, const std::vector<std::string> &fieldTypes) {
    primec::HirStruct structDef;
    structDef.id = static_cast<primec::DefId>(module.defTable.size() + 1);
    structDef.fullPathId = module.symbols.intern(path);
    for (const std::string &fieldType : fieldTypes) {
      primec::HirStructField field;
      field.typeId = module.types.internFromText(fieldType, module.symbols);
      structDef.fields.push_back(field);
    }
    module.defTable.push_back(
        {primec::HirDefKind::Struct, static_cast<uint32_t>(module.structs.size())});
    module.defByPath[structDef.fullPathId] = structDef.id;
    module.structs.push_back(std::move(structDef));
  }

  uint64_t addExpr(primec::HirExpr::Payload payload) {
    primec::HirExpr expr;
    expr.semanticNodeId = nextNodeId++;
    expr.payload = std::move(payload);
    module.exprs.push_back(std::move(expr));
    return module.exprs.back().semanticNodeId;
  }

  std::optional<primec::ir_lowerer::HirReturnFacts> factsOfType(const std::string &typeText) const {
    return primec::ir_lowerer::returnFactsOfHirTypeText(module, typeText);
  }
};

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir return decision: a closure struct and a Map struct are one Int64 handle") {
  DecisionFixture fixture;
  fixture.addStruct("/std/collections/map/MapValue", {"i32"});
  fixture.addStruct("/__Function0__t1", {"u64", "u64", "u64", "Pointer<i32>"});
  fixture.addFunction("/__Function0__t1/Destroy", "void");
  fixture.addStruct("/std/collections/map/Map__t1", {"/std/collections/map/MapValue"});

  for (const char *structPath : {"/__Function0__t1", "/std/collections/map/Map__t1"}) {
    const auto facts = fixture.factsOfType(structPath);
    REQUIRE(facts.has_value());
    CHECK_FALSE(facts->returnsVoid);
    CHECK_FALSE(facts->returnsArray);
    CHECK(facts->kind == ValueKind::Int64);
  }
}

TEST_CASE("hir return decision: a struct of a String and a vector is a plain handle") {
  DecisionFixture fixture;
  fixture.addStruct("/std/text/String", {"u64"});
  fixture.addFunction("/std/text/String/Destroy", "void");
  fixture.addStruct("/Entry", {"/std/text/String", "vector<i32>"});
  const auto entry = fixture.factsOfType("/Entry");
  REQUIRE(entry.has_value());
  CHECK_FALSE(entry->returnsArray);
  CHECK(entry->kind == ValueKind::Int64);
  const auto text = fixture.factsOfType("/std/text/String");
  REQUIRE(text.has_value());
  CHECK_FALSE(text->returnsArray);
  CHECK(text->kind == ValueKind::Int64);
}

TEST_CASE(
    "hir return decision: a function returning the stdlib String is Int64, not the string kind") {
  DecisionFixture fixture;
  fixture.addStruct("/std/text/String", {"u64"});
  fixture.addFunction("/std/text/String/Destroy", "void");
  const auto at =
      fixture.addFunction("/std/collections/vector/at__t31bec3aa591054f6", "/std/text/String");
  primec::HirCallExpr call;
  call.calleeDefId = at;
  const uint64_t node = fixture.addExpr(call);
  const primec::HirIndex index(fixture.module);

  const auto scalar = primec::ir_lowerer::returnKindOfHirCall(index, node, false);
  CHECK(scalar.outcome == HirCallReturnKindOutcome::Resolved);
  CHECK(scalar.kind == ValueKind::Int64);
  const auto array = primec::ir_lowerer::returnKindOfHirCall(index, node, true);
  CHECK(array.outcome == HirCallReturnKindOutcome::MatchedButUnsupported);
}

TEST_CASE("hir return decision: a builtin at is not a call of a definition") {
  DecisionFixture fixture;
  fixture.addFunction("/std/collections/vector/at", "i32");
  primec::HirBuiltinCallExpr builtin;
  builtin.builtinNameId = fixture.module.symbols.intern("at");
  const uint64_t node = fixture.addExpr(builtin);
  const primec::HirIndex index(fixture.module);

  const auto answer = primec::ir_lowerer::returnKindOfHirCall(index, node, false);
  CHECK(answer.outcome == HirCallReturnKindOutcome::NotResolved);
}

TEST_CASE("hir return decision: a generic instance returns its declared scalar, not an array") {
  DecisionFixture fixture;
  const auto instance = fixture.addFunction("/remember_first__t0123", "i32");
  primec::HirCallExpr call;
  call.calleeDefId = instance;
  const uint64_t node = fixture.addExpr(call);
  const primec::HirIndex index(fixture.module);

  const auto array = primec::ir_lowerer::returnKindOfHirCall(index, node, true);
  CHECK(array.outcome == HirCallReturnKindOutcome::MatchedButUnsupported);
  const auto scalar = primec::ir_lowerer::returnKindOfHirCall(index, node, false);
  CHECK(scalar.outcome == HirCallReturnKindOutcome::Resolved);
  CHECK(scalar.kind == ValueKind::Int32);
}

TEST_SUITE_END();
