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

// A hand-built module of functions with return types and of calls of them. A call is named by its semantic node id.
struct ReturnFactsFixture {
  primec::HirModule module;
  uint64_t nextNodeId = 1;

  primec::DefId addFunction(const std::string &path,
                            const std::string &returnType,
                            bool isResult = false,
                            bool resultHasValue = false) {
    primec::HirFunction function;
    function.id = static_cast<primec::DefId>(module.defTable.size() + 1);
    function.fullPathId = module.symbols.intern(path);
    function.returnTypeId = module.types.internFromText(returnType, module.symbols);
    function.hasResultType = isResult;
    function.resultTypeHasValue = resultHasValue;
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

  uint64_t addCall(primec::DefId callee, bool isMethodCall = false) {
    primec::HirCallExpr call;
    call.calleeDefId = callee;
    call.isMethodCall = isMethodCall;
    primec::HirExpr expr;
    expr.semanticNodeId = nextNodeId++;
    expr.payload = std::move(call);
    module.exprs.push_back(std::move(expr));
    return module.exprs.back().semanticNodeId;
  }

  std::optional<primec::ir_lowerer::HirReturnFacts> facts(primec::DefId function) const {
    return primec::ir_lowerer::returnFactsOfHirFunction(module, *module.findFunction(function));
  }
};

struct KindAnswer {
  HirCallReturnKindOutcome outcome = HirCallReturnKindOutcome::NotResolved;
  ValueKind kind = ValueKind::Unknown;
};

KindAnswer askKind(const ReturnFactsFixture &fixture, uint64_t callId, bool requireArrayReturn) {
  const primec::HirIndex index(fixture.module);
  const auto answer = primec::ir_lowerer::returnKindOfHirCall(index, callId, requireArrayReturn);
  return {answer.outcome, answer.kind};
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir return facts: a scalar return is its kind and no array") {
  ReturnFactsFixture fixture;
  const auto i32Function = fixture.addFunction("/one", "i32");
  const auto f64Function = fixture.addFunction("/ratio", "f64");
  const auto stringFunction = fixture.addFunction("/name", "string");

  CHECK(fixture.facts(i32Function)->kind == ValueKind::Int32);
  CHECK_FALSE(fixture.facts(i32Function)->returnsArray);
  CHECK_FALSE(fixture.facts(i32Function)->returnsVoid);
  CHECK(fixture.facts(f64Function)->kind == ValueKind::Float64);
  CHECK(fixture.facts(stringFunction)->kind == ValueKind::String);
}

TEST_CASE("hir return facts: void and never return nothing") {
  ReturnFactsFixture fixture;
  const auto voidFunction = fixture.addFunction("/log", "void");
  const auto neverFunction = fixture.addFunction("/fail", "never");

  CHECK(fixture.facts(voidFunction)->returnsVoid);
  CHECK(fixture.facts(neverFunction)->returnsVoid);
}

TEST_CASE("hir return facts: a Result is Int32 without a value and Int64 with one") {
  ReturnFactsFixture fixture;
  const auto status = fixture.addFunction("/close", "Result<FileError>", true, false);
  const auto valued = fixture.addFunction("/read", "Result<i32, FileError>", true, true);

  CHECK(fixture.facts(status)->kind == ValueKind::Int32);
  CHECK(fixture.facts(valued)->kind == ValueKind::Int64);
  CHECK_FALSE(fixture.facts(valued)->returnsArray);
}

TEST_CASE("hir return facts: a collection return is an array of its element kind") {
  ReturnFactsFixture fixture;
  fixture.addStruct("/Item", {"i32", "string"});
  const auto arrayOfI64 = fixture.addFunction("/numbers", "array<i64>");
  const auto vectorOfF32 = fixture.addFunction("/samples", "vector<f32>");
  const auto mapOfValues = fixture.addFunction("/table", "map<string, i32>");
  const auto vectorOfStruct = fixture.addFunction("/items", "vector</Item>");
  const auto vectorOfVector = fixture.addFunction("/rows", "vector<vector<i32>>");
  const auto borrowedArray = fixture.addFunction("/view", "Reference<array<u8>>");

  CHECK(fixture.facts(arrayOfI64)->returnsArray);
  CHECK(fixture.facts(arrayOfI64)->kind == ValueKind::Int64);
  CHECK(fixture.facts(vectorOfF32)->returnsArray);
  CHECK(fixture.facts(vectorOfF32)->kind == ValueKind::Float32);
  CHECK(fixture.facts(mapOfValues)->returnsArray);
  CHECK(fixture.facts(mapOfValues)->kind == ValueKind::Int32);
  CHECK(fixture.facts(vectorOfStruct)->kind == ValueKind::Int32);
  CHECK(fixture.facts(vectorOfVector)->kind == ValueKind::Int32);
  CHECK(fixture.facts(borrowedArray)->returnsArray);
  CHECK(fixture.facts(borrowedArray)->kind == ValueKind::UInt8);
}

TEST_CASE("hir return facts: a reference or pointer to a scalar is one Int64 slot") {
  ReturnFactsFixture fixture;
  const auto reference = fixture.addFunction("/ref", "Reference<i32>");
  const auto pointer = fixture.addFunction("/ptr", "Pointer<f64>");

  CHECK(fixture.facts(reference)->kind == ValueKind::Int64);
  CHECK_FALSE(fixture.facts(reference)->returnsArray);
  CHECK(fixture.facts(pointer)->kind == ValueKind::Int64);
  CHECK_FALSE(fixture.facts(pointer)->returnsArray);
}

TEST_CASE("hir return facts: a struct of one scalar kind returns as an array of that kind") {
  ReturnFactsFixture fixture;
  fixture.addStruct("/Vec2", {"f32", "f32"});
  fixture.addStruct("/Mixed", {"f32", "i32"});
  fixture.addStruct("/Named", {"i32", "string"});
  fixture.addStruct("/Boxed", {"vector<i32>"});
  fixture.addStruct("/Owned", {"i32"});
  fixture.addFunction("/Owned/Destroy", "void");
  const auto plain = fixture.addFunction("/origin", "/Vec2");
  const auto mixed = fixture.addFunction("/mix", "/Mixed");
  const auto named = fixture.addFunction("/named", "/Named");
  const auto boxed = fixture.addFunction("/boxed", "/Boxed");
  const auto owned = fixture.addFunction("/owned", "/Owned");

  CHECK(fixture.facts(plain)->returnsArray);
  CHECK(fixture.facts(plain)->kind == ValueKind::Float32);
  CHECK_FALSE(fixture.facts(mixed)->returnsArray);
  CHECK(fixture.facts(mixed)->kind == ValueKind::Int64);
  CHECK_FALSE(fixture.facts(named)->returnsArray);
  CHECK(fixture.facts(named)->kind == ValueKind::Int64);
  CHECK_FALSE(fixture.facts(boxed)->returnsArray);
  CHECK(fixture.facts(boxed)->kind == ValueKind::Int64);
  CHECK_FALSE(fixture.facts(owned)->returnsArray);
  CHECK(fixture.facts(owned)->kind == ValueKind::Int64);
}

TEST_CASE("hir return facts: a function without a return type has no facts") {
  ReturnFactsFixture fixture;
  primec::HirFunction function;
  function.id = 1;
  fixture.module.defTable.push_back({primec::HirDefKind::Function, 0});
  fixture.module.functions.push_back(std::move(function));

  CHECK_FALSE(
      primec::ir_lowerer::returnFactsOfHirFunction(fixture.module, fixture.module.functions.front())
          .has_value());
}

TEST_CASE("hir return kind of a call: the three outcomes of the stage") {
  ReturnFactsFixture fixture;
  const auto scalar = fixture.addFunction("/one", "i32");
  const auto array = fixture.addFunction("/numbers", "array<i64>");
  const auto none = fixture.addFunction("/log", "void");
  const uint64_t scalarCall = fixture.addCall(scalar);
  const uint64_t arrayCall = fixture.addCall(array);
  const uint64_t voidCall = fixture.addCall(none);

  CHECK(askKind(fixture, scalarCall, false).outcome == HirCallReturnKindOutcome::Resolved);
  CHECK(askKind(fixture, scalarCall, false).kind == ValueKind::Int32);
  CHECK(askKind(fixture, scalarCall, true).outcome ==
        HirCallReturnKindOutcome::MatchedButUnsupported);
  CHECK(askKind(fixture, arrayCall, true).outcome == HirCallReturnKindOutcome::Resolved);
  CHECK(askKind(fixture, arrayCall, true).kind == ValueKind::Int64);
  CHECK(askKind(fixture, arrayCall, false).outcome ==
        HirCallReturnKindOutcome::MatchedButUnsupported);
  CHECK(askKind(fixture, voidCall, false).outcome ==
        HirCallReturnKindOutcome::MatchedButUnsupported);
  CHECK(askKind(fixture, voidCall, true).outcome ==
        HirCallReturnKindOutcome::MatchedButUnsupported);
}

TEST_CASE("hir return kind of a call: a method call, an unknown node or a missing callee is not "
          "resolved") {
  ReturnFactsFixture fixture;
  const auto scalar = fixture.addFunction("/one", "i32");
  const uint64_t methodCall = fixture.addCall(scalar, true);
  const uint64_t danglingCall = fixture.addCall(primec::InvalidDefId);

  CHECK(askKind(fixture, methodCall, false).outcome == HirCallReturnKindOutcome::NotResolved);
  CHECK(askKind(fixture, danglingCall, false).outcome == HirCallReturnKindOutcome::NotResolved);
  CHECK(askKind(fixture, 9999, false).outcome == HirCallReturnKindOutcome::NotResolved);
}

TEST_SUITE_END();
