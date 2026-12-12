#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "primec/hir/HirIndex.h"
#include "tests/support/ir_lowerer/IrLowererHirValueKind.h"

#include <string>
#include <utility>
#include <vector>

namespace {

using primec::ir_lowerer::HirValueKindRule;
using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

// A hand-built module of call-shaped expressions: each `add` interns the type text and gives the expression the next
// semantic node id, so the test names the expression it asks about by that id.
struct HirKindFixture {
  primec::HirModule module;
  uint64_t nextNodeId = 1;

  uint64_t add(const std::string &typeText, primec::HirExpr::Payload payload) {
    primec::HirExpr expr;
    expr.typeId = module.types.internFromText(typeText, module.symbols);
    expr.semanticNodeId = nextNodeId++;
    expr.payload = std::move(payload);
    module.exprs.push_back(std::move(expr));
    return module.exprs.back().semanticNodeId;
  }

  primec::HirBuiltinCallExpr builtin(const std::string &name) {
    primec::HirBuiltinCallExpr call;
    call.builtinNameId = module.symbols.intern(name);
    return call;
  }

  primec::HirCallExpr call(const std::string &path) {
    primec::HirCallExpr callExpr;
    callExpr.calleePathId = module.symbols.intern(path);
    return callExpr;
  }

  // Declares the function `path`, for a struct's lifecycle helper.
  void addFunction(const std::string &path) {
    primec::HirFunction function;
    function.id = static_cast<primec::DefId>(module.defTable.size() + 1);
    function.fullPathId = module.symbols.intern(path);
    module.defTable.push_back({primec::HirDefKind::Function, static_cast<uint32_t>(module.functions.size())});
    module.defByPath[function.fullPathId] = function.id;
    module.functions.push_back(std::move(function));
  }

  // Declares the struct `path` whose fields have the given type texts.
  void addStruct(const std::string &path, const std::vector<std::string> &fieldTypes) {
    primec::HirStruct structDef;
    structDef.id = static_cast<primec::DefId>(module.defTable.size() + 1);
    structDef.fullPathId = module.symbols.intern(path);
    for (const std::string &fieldType : fieldTypes) {
      primec::HirStructField field;
      field.typeId = module.types.internFromText(fieldType, module.symbols);
      structDef.fields.push_back(field);
    }
    module.defTable.push_back({primec::HirDefKind::Struct, static_cast<uint32_t>(module.structs.size())});
    module.defByPath[structDef.fullPathId] = structDef.id;
    module.structs.push_back(std::move(structDef));
  }
};

struct Answer {
  ValueKind kind = ValueKind::Unknown;
  HirValueKindRule rule = HirValueKindRule::ScalarType;
  bool present = false;
};

Answer ask(const HirKindFixture &fixture, uint64_t nodeId) {
  const primec::HirIndex index(fixture.module);
  const auto answer = primec::ir_lowerer::valueKindOfHirExpr(index, nodeId);
  if (!answer) {
    return {};
  }
  return {answer->kind, answer->rule, true};
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir value kind: a scalar type answers the kind of its name") {
  HirKindFixture fixture;
  const uint64_t i32Call = fixture.add("i32", fixture.call("/plus"));
  const uint64_t u8Builtin = fixture.add("u8", fixture.builtin("/std/intrinsics/memory/at_unsafe"));
  const uint64_t boolCompare = fixture.add("bool", fixture.builtin("/less_than"));
  const uint64_t stringField = fixture.add("string", primec::HirFieldAccessExpr{});
  const uint64_t errorCall = fixture.add("FileError", fixture.call("/std/file/open"));
  const uint64_t floatIf = fixture.add("f64", primec::HirIfExpr{});

  CHECK(ask(fixture, i32Call).kind == ValueKind::Int32);
  CHECK(ask(fixture, i32Call).rule == HirValueKindRule::ScalarType);
  CHECK(ask(fixture, u8Builtin).kind == ValueKind::UInt8);
  CHECK(ask(fixture, boolCompare).kind == ValueKind::Bool);
  CHECK(ask(fixture, stringField).kind == ValueKind::String);
  CHECK(ask(fixture, errorCall).kind == ValueKind::Int32);
  CHECK(ask(fixture, floatIf).kind == ValueKind::Float64);
  CHECK(ask(fixture, floatIf).rule == HirValueKindRule::ScalarType);
}

TEST_CASE("hir value kind: a Result without a value is an Int32 status") {
  HirKindFixture fixture;
  const uint64_t status = fixture.add("Result<FileError>", fixture.builtin("/file/close"));
  const uint64_t statusCall = fixture.add("Result</std/http/server/ServeError>", fixture.call("/serve"));

  CHECK(ask(fixture, status).kind == ValueKind::Int32);
  CHECK(ask(fixture, status).rule == HirValueKindRule::ResultStatus);
  CHECK(ask(fixture, statusCall).kind == ValueKind::Int32);
}

TEST_CASE("hir value kind: a Result with a value is one slot from a definition and Unknown from a builtin") {
  HirKindFixture fixture;
  const uint64_t fromDefinition = fixture.add("Result<i32, ContainerError>", fixture.call("/ok_value"));
  const uint64_t fromBuiltin = fixture.add("Result<File<Write>, FileError>", fixture.builtin("/std/file/File"));

  CHECK(ask(fixture, fromDefinition).kind == ValueKind::Int64);
  CHECK(ask(fixture, fromDefinition).rule == HirValueKindRule::ResultValue);
  CHECK(ask(fixture, fromBuiltin).kind == ValueKind::Unknown);
  CHECK(ask(fixture, fromBuiltin).rule == HirValueKindRule::ResultValue);
}

TEST_CASE("hir value kind: at and at_unsafe of a pointer or a reference answer the scalar element") {
  HirKindFixture fixture;
  const uint64_t i32Element = fixture.add("Pointer<i32>", fixture.builtin("/std/intrinsics/memory/at_unsafe"));
  const uint64_t u8Element = fixture.add("Pointer<u8>", fixture.builtin("/std/intrinsics/memory/at"));
  const uint64_t slotElement =
      fixture.add("Pointer<uninitialized<i32>>", fixture.builtin("/std/intrinsics/memory/at_unsafe"));
  const uint64_t structElement = fixture.add("Pointer</Item>", fixture.builtin("/std/intrinsics/memory/at_unsafe"));
  const uint64_t referenceElement = fixture.add("Reference<i32>", fixture.builtin("/array/at"));
  const uint64_t referenceStruct = fixture.add("Reference</Pair>", fixture.builtin("/at"));

  CHECK(ask(fixture, i32Element).kind == ValueKind::Int32);
  CHECK(ask(fixture, i32Element).rule == HirValueKindRule::ElementAccess);
  CHECK(ask(fixture, u8Element).kind == ValueKind::UInt8);
  CHECK(ask(fixture, slotElement).kind == ValueKind::Unknown);
  CHECK(ask(fixture, slotElement).rule == HirValueKindRule::ElementAccess);
  CHECK(ask(fixture, structElement).kind == ValueKind::Unknown);
  CHECK(ask(fixture, referenceElement).kind == ValueKind::Int32);
  CHECK(ask(fixture, referenceStruct).kind == ValueKind::Unknown);
}

TEST_CASE("hir value kind: a builtin that yields a pointer, a struct or a handle is Unknown") {
  HirKindFixture fixture;
  const uint64_t alloc = fixture.add("Pointer<uninitialized</Item>>", fixture.builtin("/std/intrinsics/memory/alloc"));
  const uint64_t reinterpret = fixture.add("Pointer<u8>", fixture.builtin("/std/intrinsics/memory/reinterpret"));
  const uint64_t location = fixture.add("Pointer</std/text/String>", fixture.builtin("/location"));
  const uint64_t borrow = fixture.add("/Learner", fixture.builtin("/std/collections/vector/borrow"));

  for (const uint64_t node : {alloc, reinterpret, location, borrow}) {
    CHECK(ask(fixture, node).kind == ValueKind::Unknown);
    CHECK(ask(fixture, node).rule == HirValueKindRule::BuiltinAggregate);
  }
}

TEST_CASE("hir value kind: the builtin why of a FileError written as a call is Unknown, as a method a string") {
  HirKindFixture fixture;
  primec::HirBuiltinCallExpr methodWhy = fixture.builtin("/file_error/why");
  methodWhy.isMethodCall = true;
  const uint64_t builtinWhy = fixture.add("string", fixture.builtin("/file_error/why"));
  const uint64_t methodCallWhy = fixture.add("string", methodWhy);
  const uint64_t definitionWhy = fixture.add("string", fixture.call("/std/file/FileError/why"));

  CHECK(ask(fixture, builtinWhy).kind == ValueKind::Unknown);
  CHECK(ask(fixture, builtinWhy).rule == HirValueKindRule::FileErrorWhy);
  CHECK(ask(fixture, methodCallWhy).kind == ValueKind::String);
  CHECK(ask(fixture, definitionWhy).kind == ValueKind::String);
  CHECK(ask(fixture, definitionWhy).rule == HirValueKindRule::ScalarType);
}

TEST_CASE("hir value kind: a field of pointer or reference type is Int64, of struct or collection type Unknown") {
  HirKindFixture fixture;
  const uint64_t pointerField = fixture.add("Pointer<uninitialized<i32>>", primec::HirFieldAccessExpr{});
  const uint64_t referenceField = fixture.add("Reference</Pair>", primec::HirFieldAccessExpr{});
  const uint64_t structField = fixture.add("/std/text/String", primec::HirFieldAccessExpr{});
  const uint64_t vectorField = fixture.add("vector<i32>", primec::HirFieldAccessExpr{});

  CHECK(ask(fixture, pointerField).kind == ValueKind::Int64);
  CHECK(ask(fixture, pointerField).rule == HirValueKindRule::HandleField);
  CHECK(ask(fixture, referenceField).kind == ValueKind::Int64);
  CHECK(ask(fixture, structField).kind == ValueKind::Unknown);
  CHECK(ask(fixture, structField).rule == HirValueKindRule::AggregateField);
  CHECK(ask(fixture, vectorField).kind == ValueKind::Unknown);
  CHECK(ask(fixture, vectorField).rule == HirValueKindRule::AggregateField);
}

TEST_CASE("hir value kind: a call of a definition that returns a collection or a borrow of one is Unknown") {
  HirKindFixture fixture;
  const uint64_t vectorCall = fixture.add("vector</Tile>", fixture.call("/item_tiles"));
  const uint64_t arrayCall = fixture.add("array<i32>", fixture.call("/make"));
  const uint64_t borrowCall = fixture.add("Reference<vector<i64>>", fixture.call("/std/sync/mutexValueBorrow"));

  for (const uint64_t node : {vectorCall, arrayCall, borrowCall}) {
    CHECK(ask(fixture, node).kind == ValueKind::Unknown);
    CHECK(ask(fixture, node).rule == HirValueKindRule::CollectionReturn);
  }
}

TEST_CASE("hir value kind: the construction of a plain-data struct has no single kind") {
  HirKindFixture fixture;
  fixture.addStruct("/Particle", {"i32", "i32"});
  fixture.addStruct("/Noisy", {"i32"});
  fixture.addFunction("/Noisy/Destroy");
  fixture.addStruct("/Tile", {"/std/text/String", "i32"});
  const uint64_t plain = fixture.add("/Particle", primec::HirConstructExpr{});
  const uint64_t plainCall = fixture.add("/Particle", fixture.call("/make_particle"));
  const uint64_t withLifecycle = fixture.add("/Noisy", primec::HirConstructExpr{});
  const uint64_t withHandle = fixture.add("/Tile", primec::HirConstructExpr{});

  CHECK(ask(fixture, plain).kind == ValueKind::Unknown);
  CHECK(ask(fixture, plain).rule == HirValueKindRule::PlainStructValue);
  CHECK(ask(fixture, plainCall).kind == ValueKind::Int64);
  CHECK(ask(fixture, plainCall).rule == HirValueKindRule::HandleValue);
  CHECK(ask(fixture, withLifecycle).kind == ValueKind::Int64);
  CHECK(ask(fixture, withHandle).kind == ValueKind::Int64);
}

TEST_CASE("hir value kind: a call, construction, block or if of a pointer, reference or handle struct is Int64") {
  HirKindFixture fixture;
  fixture.addStruct("/Tile", {"/std/text/String", "i32"});
  const uint64_t pointerCall = fixture.add("Pointer<u8>", fixture.call("/make_pointer"));
  const uint64_t referenceCall = fixture.add("Reference</Item>", fixture.call("/borrowed"));
  const uint64_t structCall = fixture.add("/std/text/String", fixture.call("/make_string"));
  const uint64_t construct = fixture.add("/Tile", primec::HirConstructExpr{});
  const uint64_t block = fixture.add("Pointer<i64>", primec::HirBlockExpr{});
  const uint64_t branch = fixture.add("/std/text/String", primec::HirIfExpr{});

  for (const uint64_t node : {pointerCall, referenceCall, structCall, construct, block, branch}) {
    CHECK(ask(fixture, node).kind == ValueKind::Int64);
    CHECK(ask(fixture, node).rule == HirValueKindRule::HandleValue);
  }
}

TEST_CASE("hir value kind: an element read of a struct is a handle slot for an owning struct, a "
          "slot group for plain data") {
  HirKindFixture fixture;
  fixture.addStruct("/Particle", {"i32", "i32"});
  fixture.addStruct("/Tile", {"/std/text/String", "i32"});
  const uint64_t plainAt = fixture.add("/Particle", fixture.builtin("/std/collections/vector/at"));
  const uint64_t ownedAt =
      fixture.add("/Tile", fixture.builtin("/std/intrinsics/memory/at_unsafe"));

  CHECK(ask(fixture, plainAt).kind == ValueKind::Unknown);
  CHECK(ask(fixture, plainAt).rule == HirValueKindRule::StructElement);
  CHECK(ask(fixture, ownedAt).kind == ValueKind::Int64);
  CHECK(ask(fixture, ownedAt).rule == HirValueKindRule::StructElement);
}

TEST_CASE("hir value kind: a struct value has one kind whichever expression built it") {
  HirKindFixture fixture;
  fixture.addStruct("/Tile", {"/std/text/String", "i32"});
  fixture.addStruct("/Function0", {"i32"});
  fixture.addFunction("/Function0/Destroy");
  const uint64_t call = fixture.add("/Tile", fixture.call("/make_tile"));
  const uint64_t construct = fixture.add("/Tile", primec::HirConstructExpr{});
  const uint64_t element = fixture.add("/Tile", fixture.builtin("/std/collections/vector/at"));
  const uint64_t closure = fixture.add("/Function0", primec::HirConstructExpr{});
  const uint64_t pointerCall = fixture.add("Pointer<u8>", fixture.call("/make_pointer"));
  const uint64_t scalarCall = fixture.add("i32", fixture.call("/plus"));
  const primec::HirIndex index(fixture.module);

  for (const uint64_t node : {call, construct, element, closure}) {
    const auto answer = primec::ir_lowerer::structValueKindOfHirExpr(index, node);
    REQUIRE(answer.has_value());
    CHECK(answer->kind == ValueKind::Int64);
  }
  CHECK_FALSE(primec::ir_lowerer::structValueKindOfHirExpr(index, pointerCall).has_value());
  CHECK_FALSE(primec::ir_lowerer::structValueKindOfHirExpr(index, scalarCall).has_value());
  CHECK_FALSE(primec::ir_lowerer::structValueKindOfHirExpr(index, 9999).has_value());
}

TEST_CASE("hir value kind: a block or if of pointer type answers as a call of that type") {
  HirKindFixture fixture;
  const uint64_t call = fixture.add("Pointer<i64>", fixture.call("/make_pointer"));
  const uint64_t block = fixture.add("Pointer<i64>", primec::HirBlockExpr{});
  const uint64_t branch = fixture.add("Reference<i32>", primec::HirIfExpr{});
  const uint64_t scalarBlock = fixture.add("i32", primec::HirBlockExpr{});
  const uint64_t alloc =
      fixture.add("Pointer<uninitialized<i32>>", fixture.builtin("/std/intrinsics/memory/alloc"));
  const primec::HirIndex index(fixture.module);

  CHECK(ask(fixture, call).kind == ValueKind::Int64);
  for (const uint64_t node : {block, branch}) {
    const auto answer = primec::ir_lowerer::pointerBlockKindOfHirExpr(index, node);
    REQUIRE(answer.has_value());
    CHECK(answer->kind == ValueKind::Int64);
  }
  CHECK_FALSE(primec::ir_lowerer::pointerBlockKindOfHirExpr(index, call).has_value());
  CHECK_FALSE(primec::ir_lowerer::pointerBlockKindOfHirExpr(index, scalarBlock).has_value());
  CHECK_FALSE(primec::ir_lowerer::pointerBlockKindOfHirExpr(index, alloc).has_value());
}

TEST_CASE("hir value kind: an expression with no rule or no HIR node has no answer") {
  HirKindFixture fixture;
  const uint64_t literal = fixture.add("/Item", primec::HirIntLiteralExpr{});
  CHECK_FALSE(ask(fixture, literal).present);
  CHECK_FALSE(ask(fixture, 9999).present);
}

TEST_SUITE_END();
