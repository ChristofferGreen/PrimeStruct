#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirReturnFacts.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

#include <string>
#include <utility>

namespace {

using primec::ir_lowerer::resolveCallReturnKindFromHir;
using primec::ir_lowerer::resolveResultValueKindFromHir;
using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

// A module of functions with method calls and builtin calls named by their semantic node id.
struct MethodCallFixture {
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

  primec::Expr addMethodCall(const std::string &name, primec::DefId callee) {
    primec::HirCallExpr call;
    call.calleeDefId = callee;
    call.isMethodCall = true;
    return add(name, std::move(call), primec::InvalidTypeId, true);
  }

  primec::Expr addBuiltin(const std::string &name, const std::string &typeText, bool isMethod) {
    primec::HirBuiltinCallExpr builtin;
    builtin.builtinNameId = module.symbols.intern(name);
    builtin.isMethodCall = isMethod;
    return add(
        name, std::move(builtin), module.types.internFromText(typeText, module.symbols), isMethod);
  }

  primec::Expr addDefinitionCall(const std::string &name, primec::DefId callee) {
    primec::HirCallExpr call;
    call.calleeDefId = callee;
    return add(name, std::move(call), primec::InvalidTypeId, false);
  }

private:
  template <typename Payload>
  primec::Expr add(const std::string &name, Payload payload, primec::TypeId typeId, bool isMethod) {
    primec::HirExpr expr;
    expr.semanticNodeId = nextNodeId++;
    expr.typeId = typeId;
    expr.payload = std::move(payload);
    module.exprs.push_back(expr);
    primec::Expr call;
    call.setKind(primec::Expr::Kind::Call);
    call.setName(name);
    call.isMethodCall = isMethod;
    call.semanticNodeId = expr.semanticNodeId;
    return call;
  }
};

struct Resolution {
  bool resolved = false;
  bool matched = false;
  ValueKind kind = ValueKind::Unknown;
};

Resolution resolve(const primec::Expr &call, bool requireArrayReturn) {
  Resolution out;
  out.resolved = resolveCallReturnKindFromHir(call, requireArrayReturn, out.kind, &out.matched);
  return out;
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("hir method call: a method call resolves the return kind of its callee") {
  MethodCallFixture fixture;
  const auto callee = fixture.addFunction("/Counter/total", "u64");
  const auto voidCallee = fixture.addFunction("/Counter/reset", "void");
  const auto arrayCallee = fixture.addFunction("/Counter/values", "array<i32>");
  const primec::Expr total = fixture.addMethodCall("total", callee);
  const primec::Expr reset = fixture.addMethodCall("reset", voidCallee);
  const primec::Expr values = fixture.addMethodCall("values", arrayCallee);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution scalar = resolve(total, false);
  CHECK(scalar.resolved);
  CHECK(scalar.matched);
  CHECK(scalar.kind == ValueKind::UInt64);
  const Resolution none = resolve(reset, false);
  CHECK_FALSE(none.resolved);
  CHECK(none.matched);
  const Resolution arrayAsScalar = resolve(values, false);
  CHECK_FALSE(arrayAsScalar.resolved);
  CHECK(arrayAsScalar.matched);
  const Resolution arrayRequest = resolve(values, true);
  CHECK(arrayRequest.resolved);
  CHECK(arrayRequest.kind == ValueKind::Int32);
}

TEST_CASE("hir method call: a builtin collection method yields the scalar kind of the call") {
  MethodCallFixture fixture;
  const primec::Expr count = fixture.addBuiltin("count", "i32", true);
  const primec::Expr contains = fixture.addBuiltin("contains", "bool", true);
  const primec::Expr access = fixture.addBuiltin("at", "Reference<i64>", true);
  const primec::Expr text = fixture.addBuiltin("at_unsafe", "string", true);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  CHECK(resolve(count, false).kind == ValueKind::Int32);
  CHECK(resolve(contains, false).kind == ValueKind::Bool);
  const Resolution element = resolve(access, false);
  CHECK(element.resolved);
  CHECK(element.matched);
  CHECK(element.kind == ValueKind::Int64);
  CHECK(resolve(text, false).kind == ValueKind::String);
}

TEST_CASE("hir method call: a builtin never answers an array request or a struct element") {
  MethodCallFixture fixture;
  const primec::Expr count = fixture.addBuiltin("count", "i32", true);
  const primec::Expr structElement = fixture.addBuiltin("at", "/Row", true);
  const primec::Expr other = fixture.addBuiltin("/file_error/why", "string", false);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution arrayRequest = resolve(count, true);
  CHECK_FALSE(arrayRequest.resolved);
  CHECK_FALSE(arrayRequest.matched);
  const Resolution row = resolve(structElement, false);
  CHECK_FALSE(row.resolved);
  CHECK_FALSE(row.matched);
  const Resolution notCollection = resolve(other, false);
  CHECK_FALSE(notCollection.resolved);
  CHECK_FALSE(notCollection.matched);
}

TEST_CASE("hir method call: a non-method call of a builtin helper reads its type and a call of a "
          "definition is left to the definition stage") {
  MethodCallFixture fixture;
  const auto callee = fixture.addFunction("/std/collections/vector/count", "i32");
  const primec::Expr helper = fixture.addBuiltin("count", "i32", false);
  const primec::Expr definition = fixture.addDefinitionCall("count", callee);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  const Resolution builtin = resolve(helper, false);
  CHECK(builtin.resolved);
  CHECK(builtin.kind == ValueKind::Int32);
  const Resolution call = resolve(definition, false);
  CHECK_FALSE(call.resolved);
  CHECK_FALSE(call.matched);
}

TEST_CASE(
    "hir method call: capacity, get and ref builtins read the type of the call, qualified or not") {
  MethodCallFixture fixture;
  const primec::Expr capacity = fixture.addBuiltin("capacity", "i32", true);
  const primec::Expr qualifiedCount =
      fixture.addBuiltin("/std/collections/vector/count", "i32", false);
  const primec::Expr get = fixture.addBuiltin("get", "f64", true);
  const primec::Expr ref = fixture.addBuiltin("ref", "Reference<u64>", true);
  const primec::Expr push = fixture.addBuiltin("push", "void", true);
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  CHECK(resolve(capacity, false).kind == ValueKind::Int32);
  CHECK(resolve(qualifiedCount, false).kind == ValueKind::Int32);
  CHECK(resolve(get, false).kind == ValueKind::Float64);
  CHECK(resolve(ref, false).kind == ValueKind::UInt64);
  CHECK_FALSE(resolve(push, false).resolved);
}

TEST_CASE("hir method call: the value kind of a Result call is read from its HIR type") {
  MethodCallFixture fixture;
  const primec::Expr scalar = fixture.addBuiltin("tryAt", "Result<i64, ContainerError>", true);
  const primec::Expr row = fixture.addBuiltin("tryAt", "Result<Row, ContainerError>", true);
  const primec::Expr notResult = fixture.addBuiltin("tryAt", "i32", true);
  primec::Expr noExpression = scalar;
  noExpression.semanticNodeId = 0;
  ValueKind kind = ValueKind::Unknown;
  {
    const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);
    CHECK(resolveResultValueKindFromHir(scalar, kind));
    CHECK(kind == ValueKind::Int64);
    CHECK_FALSE(resolveResultValueKindFromHir(row, kind));
    CHECK_FALSE(resolveResultValueKindFromHir(notResult, kind));
    CHECK_FALSE(resolveResultValueKindFromHir(noExpression, kind));
  }
  CHECK_FALSE(resolveResultValueKindFromHir(scalar, kind));
}

TEST_CASE("hir method call: a call with no HIR expression is not answered") {
  MethodCallFixture fixture;
  const primec::Expr known = fixture.addBuiltin("count", "i32", true);
  primec::Expr rewritten = known;
  rewritten.semanticNodeId = 0;
  primec::Expr unknown = known;
  unknown.semanticNodeId = 999;
  {
    const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);
    CHECK(resolve(known, false).matched);
    CHECK_FALSE(resolve(rewritten, false).matched);
    CHECK_FALSE(resolve(unknown, false).matched);
  }
  CHECK_FALSE(resolve(known, false).matched);
}

TEST_SUITE_END();
