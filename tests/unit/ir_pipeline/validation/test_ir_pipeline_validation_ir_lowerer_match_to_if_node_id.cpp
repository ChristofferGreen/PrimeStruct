#include "test_ir_pipeline_validation_helpers.h"
#include "tests/support/ir_lowerer/IrLowererHelpers.h"

#include <string>
#include <utility>

namespace {

primec::Expr nameExpr(const std::string &name) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Name);
  expr.setName(name);
  return expr;
}

primec::Expr envelope(const std::string &name, std::vector<primec::Expr> args) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName(name);
  expr.hasBodyArguments = true;
  expr.mutableArgNames().resize(args.size());
  expr.mutableArgs() = std::move(args);
  return expr;
}

primec::Expr matchExpr(std::vector<primec::Expr> args) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("match");
  expr.semanticNodeId = 7001;
  expr.mutableArgNames().resize(args.size());
  expr.mutableArgs() = std::move(args);
  return expr;
}

} // namespace

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer match-to-if keeps the node id of the match on every if it builds") {
  // match(value, case(1) { ... }, else { ... }) becomes if(equal(value, 1), case, else).
  primec::Expr matchCall = matchExpr({nameExpr("value"),
                                      envelope("case", {nameExpr("one")}),
                                      envelope("case", {nameExpr("two")}),
                                      envelope("else", {})});
  primec::Expr lowered;
  std::string error;
  REQUIRE(primec::ir_lowerer::lowerMatchToIf(matchCall, lowered, error));
  CHECK(error.empty());
  CHECK(lowered.name() == "if");
  CHECK(lowered.semanticNodeId == 0);
  CHECK(lowered.hirNodeId() == 7001);
  REQUIRE(lowered.args().size() == 3);
  // The else branch wraps the if of the next case.
  REQUIRE(lowered.args()[2].bodyArguments().size() == 1);
  const primec::Expr &inner = lowered.args()[2].bodyArguments().front();
  CHECK(inner.name() == "if");
  CHECK(inner.hirNodeId() == 7001);
}

TEST_CASE("ir lowerer match-to-if of one case keeps the node id of the match") {
  primec::Expr matchCall =
      matchExpr({nameExpr("flag"), envelope("then", {}), envelope("else", {})});
  primec::Expr lowered;
  std::string error;
  REQUIRE(primec::ir_lowerer::lowerMatchToIf(matchCall, lowered, error));
  CHECK(lowered.name() == "if");
  CHECK(lowered.hirNodeId() == 7001);
}

TEST_SUITE_END();
