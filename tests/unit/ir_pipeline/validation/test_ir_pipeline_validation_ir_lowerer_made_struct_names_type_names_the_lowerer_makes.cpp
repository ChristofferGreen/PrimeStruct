#include "test_ir_pipeline_validation_callback_factories.h"
#include "tests/support/ir_lowerer/IrLowererMadeStructNames.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

std::string structPathOf(const primec::Expr &expr, const primec::ir_lowerer::LocalMap &locals) {
  const std::unordered_map<std::string, const primec::Definition *> defMap;
  const primec::ir_lowerer::UninitializedFieldBindingIndex fieldIndex;
  return primec::ir_lowerer::makeInferStructExprPathFromDefinitionMapByCallTargetWithFieldIndex(
      defMap,
      [](const std::string &, const std::string &, std::string &) { return false; },
      [](const primec::Expr &) { return std::string(); },
      fieldIndex,
      [](const std::string &, const std::string &, primec::ir_lowerer::StructSlotFieldInfo &) { return false; })(
      expr, locals);
}

primec::Expr nameExpr(const std::string &name) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Name);
  expr.setName(name);
  return expr;
}

} // namespace

TEST_CASE("ir lowerer made struct names type the names the lowerer makes") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo info;
  info.kind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  info.structTypeName = "/pkg/Slot";
  locals.emplace("__made_slot", info);

  SUBCASE("a name with neither an HIR node nor a mark has no struct path") {
    CHECK(structPathOf(nameExpr("__made_slot"), locals).empty());
  }

  SUBCASE("a marked name has the struct path of its local, and its semantic id stays unset") {
    primec::Expr marked = nameExpr("__made_slot");
    primec::ir_lowerer::markLowererMadeLocalName(marked, locals);
    CHECK(marked.semanticNodeId == 0);
    CHECK(structPathOf(marked, locals) == "/pkg/Slot");
    REQUIRE(primec::ir_lowerer::lowererMadeStructPath(marked) != nullptr);
    CHECK(*primec::ir_lowerer::lowererMadeStructPath(marked) == "/pkg/Slot");
  }

  SUBCASE("one struct path is one mark, and a mark of no struct stays no struct") {
    primec::Expr first = nameExpr("a");
    primec::Expr second = nameExpr("b");
    primec::ir_lowerer::markLowererMadeStructName(first, "/pkg/Slot");
    primec::ir_lowerer::markLowererMadeStructName(second, "/pkg/Slot");
    CHECK(first.rewrittenFromNodeId == second.rewrittenFromNodeId);
    primec::Expr plain = nameExpr("c");
    primec::ir_lowerer::markLowererMadeStructName(plain, "");
    CHECK(structPathOf(plain, locals).empty());
  }

  SUBCASE("the soa helpers around a marked name are the name") {
    primec::Expr marked = nameExpr("__made_slot");
    primec::ir_lowerer::markLowererMadeLocalName(marked, locals);
    primec::Expr dereference;
    dereference.setKind(primec::Expr::Kind::Call);
    dereference.setName("dereference");
    dereference.mutableArgs().push_back(marked);
    CHECK(structPathOf(dereference, locals) == "/pkg/Slot");
  }
}

TEST_SUITE_END();
