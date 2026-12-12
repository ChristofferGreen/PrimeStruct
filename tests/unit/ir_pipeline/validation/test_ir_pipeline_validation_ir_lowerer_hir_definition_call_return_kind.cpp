#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirReturnFacts.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

#include <string>
#include <utility>
#include <vector>

namespace {

using primec::ir_lowerer::resolveDefinitionCallReturnKindFromHir;
using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

// A module of functions and a struct, with calls of them named by their semantic node id.
struct DefinitionCallFixture {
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

  // The call expression of the AST, with the HIR expression of the same node id calling `callee`.
  primec::Expr addCall(const std::string &name, primec::DefId callee) {
    primec::HirCallExpr call;
    call.calleeDefId = callee;
    primec::HirExpr expr;
    expr.semanticNodeId = nextNodeId++;
    expr.payload = std::move(call);
    module.exprs.push_back(expr);
    return astCall(name, expr.semanticNodeId);
  }

  static primec::Expr astCall(const std::string &name, uint64_t nodeId) {
    primec::Expr call;
    call.setKind(primec::Expr::Kind::Call);
    call.setName(name);
    call.semanticNodeId = nodeId;
    return call;
  }
};

struct Resolution {
  bool resolved = false;
  bool matched = false;
  ValueKind kind = ValueKind::Unknown;
};

Resolution resolve(const primec::Expr &call, const std::string &path, bool requireArrayReturn) {
  Resolution out;
  out.resolved = resolveDefinitionCallReturnKindFromHir(
      call, path, requireArrayReturn, out.kind, &out.matched);
  return out;
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir definition call: a call resolves the scalar kind of its callee") {
  DefinitionCallFixture fixture;
  const auto callee = fixture.addFunction("/std/collections/map/count", "u64");
  const primec::Expr call = fixture.addCall("count", callee);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution answer = resolve(call, "/std/collections/map/count", false);
  CHECK(answer.resolved);
  CHECK(answer.matched);
  CHECK(answer.kind == ValueKind::UInt64);
}

TEST_CASE("hir definition call: the callee of the node wins over the path text") {
  DefinitionCallFixture fixture;
  const auto direct = fixture.addFunction("/std/collections/map/contains", "bool");
  fixture.addFunction("/map/contains", "i32");
  const primec::Expr call = fixture.addCall("contains", direct);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution answer = resolve(call, "/map/contains", false);
  CHECK(answer.resolved);
  CHECK(answer.kind == ValueKind::Bool);
}

TEST_CASE("hir definition call: an array request resolves the element kind of an array return") {
  DefinitionCallFixture fixture;
  const auto scalar = fixture.addFunction("/one", "i32");
  const auto array = fixture.addFunction("/numbers", "array<i64>");
  const primec::Expr scalarCall = fixture.addCall("one", scalar);
  const primec::Expr arrayCall = fixture.addCall("numbers", array);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution arrayAnswer = resolve(arrayCall, "/numbers", true);
  CHECK(arrayAnswer.resolved);
  CHECK(arrayAnswer.kind == ValueKind::Int64);
  const Resolution scalarAsArray = resolve(scalarCall, "/one", true);
  CHECK_FALSE(scalarAsArray.resolved);
  CHECK(scalarAsArray.matched);
  const Resolution arrayAsScalar = resolve(arrayCall, "/numbers", false);
  CHECK_FALSE(arrayAsScalar.resolved);
  CHECK(arrayAsScalar.matched);
}

TEST_CASE("hir definition call: a function with no value or no return type is matched but gives no "
          "kind") {
  DefinitionCallFixture fixture;
  const auto none = fixture.addFunction("/log", "void");
  const auto untyped = fixture.addFunction("/untyped", "i32");
  fixture.module.functions.back().returnTypeId = primec::InvalidTypeId;
  const primec::Expr noneCall = fixture.addCall("log", none);
  const primec::Expr untypedCall = fixture.addCall("untyped", untyped);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution noneAnswer = resolve(noneCall, "/log", false);
  CHECK_FALSE(noneAnswer.resolved);
  CHECK(noneAnswer.matched);
  const Resolution untypedAnswer = resolve(untypedCall, "/untyped", false);
  CHECK_FALSE(untypedAnswer.resolved);
  CHECK(untypedAnswer.matched);
}

TEST_CASE("hir definition call: a call with no HIR node resolves the definition at its path") {
  DefinitionCallFixture fixture;
  fixture.addFunction("/std/collections/map/at", "i64");
  fixture.addFunction("/make_item__t0123", "i32");
  fixture.addStruct("/Pair", {"i32", "i32"});
  fixture.addStruct("/Named", {"i32", "string"});
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution generated =
      resolve(DefinitionCallFixture::astCall("at", 0), "/std/collections/map/at", false);
  CHECK(generated.resolved);
  CHECK(generated.kind == ValueKind::Int64);
  const Resolution instance =
      resolve(DefinitionCallFixture::astCall("make_item", 99), "/make_item", false);
  CHECK(instance.resolved);
  CHECK(instance.kind == ValueKind::Int32);
  const Resolution plainStruct = resolve(DefinitionCallFixture::astCall("Pair", 0), "/Pair", false);
  CHECK_FALSE(plainStruct.resolved);
  CHECK(plainStruct.matched);
  const Resolution handleStruct =
      resolve(DefinitionCallFixture::astCall("Named", 0), "/Named", false);
  CHECK(handleStruct.resolved);
  CHECK(handleStruct.kind == ValueKind::Int64);
}

TEST_CASE("hir definition call: a removed alias path with no definition is not matched") {
  DefinitionCallFixture fixture;
  fixture.addFunction("/std/collections/map/count", "u64");
  fixture.addFunction("/std/collections/vector/at", "i32");
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  for (const char *aliasPath :
       {"/map/count", "/map/contains", "/map/tryAt", "/vector/at", "vector/at", "/std/map/count"}) {
    const Resolution answer = resolve(DefinitionCallFixture::astCall("alias", 0), aliasPath, false);
    CHECK_FALSE(answer.resolved);
    CHECK_FALSE(answer.matched);
    CHECK(answer.kind == ValueKind::Unknown);
  }
}

TEST_CASE("hir definition call: a method call or a call with no HIR in scope is not matched") {
  DefinitionCallFixture fixture;
  const auto callee = fixture.addFunction("/one", "i32");
  primec::Expr methodCall = fixture.addCall("one", callee);
  methodCall.isMethodCall = true;
  const primec::Expr call = fixture.addCall("one", callee);
  {
    const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);
    const Resolution method = resolve(methodCall, "/one", false);
    CHECK_FALSE(method.resolved);
    CHECK_FALSE(method.matched);
  }
  const Resolution withoutHir = resolve(call, "/one", false);
  CHECK_FALSE(withoutHir.resolved);
  CHECK_FALSE(withoutHir.matched);
}

TEST_SUITE_END();
