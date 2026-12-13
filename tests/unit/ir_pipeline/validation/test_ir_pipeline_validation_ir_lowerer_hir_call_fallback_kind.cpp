#include "test_ir_pipeline_validation_helpers.h"
#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

#include <string>
#include <utility>

namespace {

using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

// A module of builtin calls named by their semantic node id and typed by a HIR type.
struct BuiltinCallFixture {
  primec::HirModule module;
  uint64_t nextNodeId = 1;

  primec::Expr addBuiltin(const std::string &name, const std::string &typeText) {
    primec::HirBuiltinCallExpr builtin;
    builtin.builtinNameId = module.symbols.intern(name);
    primec::HirExpr expr;
    expr.semanticNodeId = nextNodeId++;
    expr.typeId = module.types.internFromText(typeText, module.symbols);
    expr.payload = std::move(builtin);
    module.exprs.push_back(expr);
    primec::Expr call;
    call.setKind(primec::Expr::Kind::Call);
    call.setName(name);
    call.semanticNodeId = expr.semanticNodeId;
    return call;
  }
};

bool answer(primec::ir_lowerer::LowerInferenceSetupBootstrapState &state,
            const primec::Expr &expr,
            ValueKind &kindOut) {
  return state.inferCallExprCountAccessGpuFallbackKind(expr, primec::ir_lowerer::LocalMap{}, kindOut);
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer call-fallback setup answers the kind of a call from its HIR type") {
  BuiltinCallFixture fixture;
  const primec::Expr countExpr = fixture.addBuiltin("count", "i32");
  const primec::Expr bufferLoadExpr = fixture.addBuiltin("buffer_load", "f32");
  const primec::Expr capacityExpr = fixture.addBuiltin("capacity", "i64");
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindCallFallbackSetup(state, error));
  CHECK(error.empty());
  REQUIRE(static_cast<bool>(state.inferCallExprCountAccessGpuFallbackKind));

  ValueKind kind = ValueKind::Unknown;
  CHECK(answer(state, countExpr, kind));
  CHECK(kind == ValueKind::Int32);
  CHECK(answer(state, bufferLoadExpr, kind));
  CHECK(kind == ValueKind::Float32);
  CHECK(answer(state, capacityExpr, kind));
  CHECK(kind == ValueKind::Int64);
}

TEST_CASE("ir lowerer call-fallback setup answers a rewritten call by the HIR of the call it replaces") {
  BuiltinCallFixture fixture;
  primec::Expr countExpr = fixture.addBuiltin("count", "i32");
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  primec::Expr rewritten = countExpr;
  rewritten.isMethodCall = true;
  rewritten.markRewritten();
  REQUIRE(rewritten.semanticNodeId == 0);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  REQUIRE(primec::ir_lowerer::runLowerInferenceExprKindCallFallbackSetup(state, error));
  ValueKind kind = ValueKind::Unknown;
  CHECK(answer(state, rewritten, kind));
  CHECK(kind == ValueKind::Int32);
}

TEST_CASE("ir lowerer call-fallback setup leaves a call the HIR does not know to the next stage") {
  BuiltinCallFixture fixture;
  fixture.addBuiltin("count", "i32");
  const primec::ir_lowerer::HirLoweringScope scope(&fixture.module);

  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  REQUIRE(primec::ir_lowerer::runLowerInferenceExprKindCallFallbackSetup(state, error));

  primec::Expr unknownExpr;
  unknownExpr.setKind(primec::Expr::Kind::Call);
  unknownExpr.setName("noop");
  unknownExpr.semanticNodeId = 9000;
  ValueKind kind = ValueKind::Int64;
  CHECK_FALSE(answer(state, unknownExpr, kind));
  CHECK(kind == ValueKind::Unknown);

  primec::Expr nameExpr;
  nameExpr.setKind(primec::Expr::Kind::Name);
  nameExpr.setName("items");
  CHECK_FALSE(answer(state, nameExpr, kind));
}

TEST_CASE("ir lowerer call-fallback setup answers nothing without a HIR in scope") {
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  std::string error;
  REQUIRE(primec::ir_lowerer::runLowerInferenceExprKindCallFallbackSetup(state, error));

  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Call);
  countExpr.setName("count");
  countExpr.semanticNodeId = 1;
  ValueKind kind = ValueKind::Int64;
  CHECK_FALSE(answer(state, countExpr, kind));
  CHECK(kind == ValueKind::Unknown);
}

TEST_SUITE_END();
