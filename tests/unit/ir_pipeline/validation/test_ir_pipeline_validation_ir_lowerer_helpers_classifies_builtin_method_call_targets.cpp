#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

namespace {

primec::Expr makeMethodCallExpr(const std::string &name, size_t argCount) {
  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName(name);
  expr.isMethodCall = true;
  for (size_t i = 0; i < argCount; ++i) {
    primec::Expr receiver;
    receiver.setKind(primec::Expr::Kind::Name);
    receiver.setName("receiver");
    expr.mutableArgs().push_back(receiver);
  }
  return expr;
}

} // namespace

// TODO-4737: isBuiltinClassifiedMethodCallTarget is the single source of
// truth both IrLowererInlineNativeCallDispatch.cpp call sites now use to
// decide whether a semantic-product method-call target that has no
// materialized definition is a known builtin-classified exemption (and
// therefore safe to skip silently) versus a real gap that should surface
// as "semantic-product method-call target missing lowered definition".
// This test pins the exact classification surface so that widening it
// incorrectly (the TODO-4731 gap (c) bug class) fails here instead of
// silently letting an unbacked target through.
TEST_CASE("ir lowerer helpers classify exactly the known builtin method call target exemptions") {
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/string/count", makeMethodCallExpr("count", 1)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/count", makeMethodCallExpr("count", 1)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/capacity", makeMethodCallExpr("capacity", 1)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa/count", makeMethodCallExpr("count", 1)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa/count", makeMethodCallExpr("anything", 3)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/at", makeMethodCallExpr("at", 2)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/at_unsafe", makeMethodCallExpr("at_unsafe", 2)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa/to_aos", makeMethodCallExpr("to_aos", 1)));
}

TEST_CASE("ir lowerer helpers reject targets outside the known builtin method call exemptions") {
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/push", makeMethodCallExpr("push", 2)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/count", makeMethodCallExpr("count", 2)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/count", makeMethodCallExpr("length", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/at", makeMethodCallExpr("at", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/capacity", makeMethodCallExpr("capacity", 2)));
}

// TODO-4816: the classification now decomposes the target into a canonical
// collection folder plus leaf helper name instead of comparing full path
// literals. Pin that near-miss spellings (compat roots, other folders,
// extra segments, empty leaves) stay unclassified exactly as before.
TEST_CASE("ir lowerer helpers reject near-miss collection helper spellings for builtin method call targets") {
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/vector/count", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/soa/count", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/map/count", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa_vector/count", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/count/extra", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa/", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa/to_aos", makeMethodCallExpr("to_aos", 2)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/vector/to_aos", makeMethodCallExpr("to_aos", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/std/collections/soa/capacity", makeMethodCallExpr("capacity", 1)));
}

// TODO-4800: semantics publishes `/array/at` / `/array/at_unsafe` for
// `.at(N)` / `.at_unsafe(N)` on array and `args<T>` pack receivers. They
// have no lowered definition and go through the builtin indexed-access
// path, so they are exempt - but only for the exact two-arg access shape.
TEST_CASE("ir lowerer helpers classify builtin array access method call targets") {
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/array/at", makeMethodCallExpr("at", 2)));
  CHECK(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/array/at_unsafe", makeMethodCallExpr("at_unsafe", 2)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/array/at", makeMethodCallExpr("at", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/array/at", makeMethodCallExpr("get", 2)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/array/count", makeMethodCallExpr("count", 1)));
  CHECK_FALSE(primec::ir_lowerer::isBuiltinClassifiedMethodCallTarget(
      "/array/push", makeMethodCallExpr("push", 2)));
}
