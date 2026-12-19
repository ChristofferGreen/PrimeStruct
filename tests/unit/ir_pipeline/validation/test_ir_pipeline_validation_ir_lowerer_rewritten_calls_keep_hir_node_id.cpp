#include "test_ir_pipeline_validation_helpers.h"

#include "tests/support/ir_lowerer/IrLowererKeyValueConstructorRewrite.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

constexpr uint64_t OriginalNodeId = 4711;

primec::Expr makeCall(const std::string &name, std::vector<primec::Expr> args) {
  primec::Expr call;
  call.setKind(primec::Expr::Kind::Call);
  call.setName(name);
  call.semanticNodeId = OriginalNodeId;
  call.mutableArgs() = std::move(args);
  return call;
}

primec::Expr makeName(const std::string &name) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Name);
  expr.setName(name);
  return expr;
}

primec::Expr makeLiteral(uint64_t value) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Literal);
  expr.intWidth = 32;
  expr.setLiteralValue(value);
  return expr;
}

// A rewrite zeroes the node id the semantic-product facts are looked up by and keeps the id the HIR knows the call by.
bool keepsHirNodeId(const primec::Expr &rewritten) {
  return rewritten.semanticNodeId == 0 && rewritten.rewrittenFromNodeId == OriginalNodeId &&
         rewritten.hirNodeId() == OriginalNodeId;
}

} // namespace

TEST_CASE("ir lowerer rewritten call marks keep the node id of the original") {
  primec::Expr original = makeCall("count", {makeName("items")});
  CHECK(original.hirNodeId() == OriginalNodeId);
  CHECK(original.rewrittenFromNodeId == 0);

  primec::Expr rewritten = original;
  rewritten.markRewritten();
  CHECK(keepsHirNodeId(rewritten));

  // A rewrite of a rewrite still answers for the first call.
  primec::Expr rewrittenTwice = rewritten;
  rewrittenTwice.markRewritten();
  CHECK(keepsHirNodeId(rewrittenTwice));

  // A call with no node id has none to keep.
  primec::Expr invented = makeCall("count", {makeName("items")});
  invented.semanticNodeId = 0;
  invented.markRewritten();
  CHECK(invented.hirNodeId() == 0);
}

TEST_CASE("ir lowerer count fallback probe keeps the node id of the call it rewrites") {
  primec::Definition callee;
  callee.fullPath = "/pkg/helper";

  const std::vector<primec::Expr> calls = {
      makeCall("count", {makeName("items")}),
      makeCall("at", {makeName("items"), makeLiteral(1)}),
  };
  for (const primec::Expr &call : calls) {
    std::string error;
    int probes = 0;
    primec::ir_lowerer::tryEmitInlineCallWithCountFallbacks(
        call,
        [](const primec::ir_lowerer::HirExprView &) { return false; },
        [](const primec::ir_lowerer::HirExprView &) { return false; },
        [](const primec::ir_lowerer::HirExprView &) { return false; },
        [&](const primec::ir_lowerer::HirExprView &methodExpr)
            -> primec::ir_lowerer::HirDefinitionPtr {
          ++probes;
          CHECK(methodExpr.isMethodCall);
          CHECK(keepsHirNodeId(methodExpr.toExpr()));
          return &callee;
        },
        [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
          return nullptr;
        },
        [&](const primec::ir_lowerer::HirExprView &,
            const primec::ir_lowerer::HirDefinitionView &) { return true; },
        error);
    CHECK(probes >= 1);
  }
}

TEST_CASE("ir lowerer key-value constructor rewrite keeps the node id of the call it rewrites") {
  primec::Expr constructor = makeCall("map", {makeLiteral(1), makeLiteral(2)});
  constructor.mutableTemplateArgs() = {"i32", "i32"};
  primec::Expr rewritten;
  primec::ir_lowerer::KeyValueConstructorRewriteOptions options;
  options.acceptBuiltinMap = true;
  CHECK(primec::ir_lowerer::rewritePublishedKeyValueConstructorExpr(
      constructor,
      primec::ir_lowerer::LocalInfo::ValueKind::Int32,
      primec::ir_lowerer::LocalInfo::ValueKind::Int32,
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
        return nullptr;
      },
      rewritten,
      options));
  CHECK_FALSE(rewritten.isMethodCall);
  CHECK(keepsHirNodeId(rewritten));
}

TEST_SUITE_END();
