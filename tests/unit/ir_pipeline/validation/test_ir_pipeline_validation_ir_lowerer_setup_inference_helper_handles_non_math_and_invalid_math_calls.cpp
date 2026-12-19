#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup inference helper handles non-math and invalid math calls") {
  using Resolution = primec::ir_lowerer::MathBuiltinReturnKindResolution;

  primec::Expr nonMath;
  nonMath.setKind(primec::Expr::Kind::Call);
  nonMath.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::inferMathBuiltinReturnKind(
            nonMath,
            {},
            true,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr invalidClamp;
  invalidClamp.setKind(primec::Expr::Kind::Call);
  invalidClamp.setName("clamp");
  invalidClamp.mutableArgs() = {};
  CHECK(primec::ir_lowerer::inferMathBuiltinReturnKind(
            invalidClamp,
            {},
            true,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers non-math scalar call return kinds") {
  using Resolution = primec::ir_lowerer::NonMathScalarCallReturnKindResolution;

  primec::Expr x;
  x.setKind(primec::Expr::Kind::Name);
  x.setName("x");

  primec::Expr convertExpr;
  convertExpr.setKind(primec::Expr::Kind::Call);
  convertExpr.setName("convert");
  convertExpr.mutableTemplateArgs() = {"f64"};
  convertExpr.mutableArgs() = {x};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            convertExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr incrementExpr;
  incrementExpr.setKind(primec::Expr::Kind::Call);
  incrementExpr.setName("increment");
  incrementExpr.mutableArgs() = {x};
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            incrementExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr target;
  target.setKind(primec::Expr::Kind::Name);
  target.setName("dst");
  primec::Expr assignExpr;
  assignExpr.setKind(primec::Expr::Kind::Call);
  assignExpr.setName("assign");
  assignExpr.mutableArgs() = {target, x};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo dstInfo;
  dstInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  dstInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  locals.emplace("dst", dstInfo);
  primec::ir_lowerer::LocalInfo ptrInfo;
  ptrInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  ptrInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float32;
  locals.emplace("ptr", ptrInfo);
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            assignExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr ptr;
  ptr.setKind(primec::Expr::Kind::Name);
  ptr.setName("ptr");
  primec::Expr offset;
  offset.setKind(primec::Expr::Kind::Literal);
  offset.setLiteralValue(16);
  offset.intWidth = 32;
  primec::Expr pointerOffsetExpr;
  pointerOffsetExpr.setKind(primec::Expr::Kind::Call);
  pointerOffsetExpr.setName("plus");
  pointerOffsetExpr.mutableArgs() = {ptr, offset};
  primec::Expr dereferenceTarget;
  dereferenceTarget.setKind(primec::Expr::Kind::Call);
  dereferenceTarget.setName("dereference");
  dereferenceTarget.mutableArgs() = {ptr};
  assignExpr.mutableArgs() = {dereferenceTarget, x};
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            assignExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float32);

  dereferenceTarget.mutableArgs() = {pointerOffsetExpr};
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            dereferenceTarget,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float32);
}

TEST_CASE("ir lowerer setup inference helper handles invalid non-math scalar calls") {
  using Resolution = primec::ir_lowerer::NonMathScalarCallReturnKindResolution;

  primec::Expr nonScalar;
  nonScalar.setKind(primec::Expr::Kind::Call);
  nonScalar.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            nonScalar,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr invalidConvert;
  invalidConvert.setKind(primec::Expr::Kind::Call);
  invalidConvert.setName("convert");
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            invalidConvert,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr invalidAssign;
  invalidAssign.setKind(primec::Expr::Kind::Call);
  invalidAssign.setName("assign");
  invalidAssign.mutableArgs() = {nonScalar};
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            invalidAssign,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr mapTarget;
  mapTarget.setKind(primec::Expr::Kind::Name);
  mapTarget.setName("m");
  invalidAssign.mutableArgs() = {mapTarget, nonScalar};
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapInfo;
  mapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("m", mapInfo);
  CHECK(primec::ir_lowerer::inferNonMathScalarCallReturnKind(
            invalidAssign,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer setup inference helper infers control-flow call return kinds") {
  using Resolution = primec::ir_lowerer::ControlFlowCallReturnKindResolution;

  primec::Expr condition;
  condition.setKind(primec::Expr::Kind::Name);
  condition.setName("cond");
  primec::Expr thenBodyValue;
  thenBodyValue.setKind(primec::Expr::Kind::Name);
  thenBodyValue.setName("thenValue");
  primec::Expr elseValue;
  elseValue.setKind(primec::Expr::Kind::Name);
  elseValue.setName("elseValue");

  primec::Expr thenEnvelope;
  thenEnvelope.setKind(primec::Expr::Kind::Call);
  thenEnvelope.setName("then");
  thenEnvelope.hasBodyArguments = true;
  thenEnvelope.mutableBodyArguments() = {thenBodyValue};

  primec::Expr ifExpr;
  ifExpr.setKind(primec::Expr::Kind::Call);
  ifExpr.setName("if");
  ifExpr.mutableArgs() = {condition, thenEnvelope, elseValue};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  std::string error;
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            ifExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &, std::string &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "elseValue") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
              }
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "cond") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Bool;
              }
              if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "expanded_match") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind right) {
              if (left == primec::ir_lowerer::LocalInfo::ValueKind::Int64 ||
                  right == primec::ir_lowerer::LocalInfo::ValueKind::Int64) {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
              }
              return left;
            },
            [](const primec::ir_lowerer::HirExprViewRange &body,
               const primec::ir_lowerer::LocalMap &) {
              if (!body.empty() && body.front().kind() == primec::Expr::Kind::Name &&
                  body.front().name() == "thenValue") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const std::string &) { return false; },
            error,
            kindOut) == Resolution::Resolved);
  CHECK(error.empty());
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr matchExpr;
  matchExpr.setKind(primec::Expr::Kind::Call);
  matchExpr.setName("match");
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            matchExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &expanded, std::string &) {
              expanded.setKind(primec::Expr::Kind::Call);
              expanded.setName("expanded_match");
              return true;
            },
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "expanded_match") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            [](const primec::ir_lowerer::HirExprViewRange &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const std::string &) { return false; },
            error,
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float32);

  primec::Expr blockExpr;
  blockExpr.setKind(primec::Expr::Kind::Call);
  blockExpr.setName("block");
  blockExpr.hasBodyArguments = true;
  blockExpr.mutableBodyArguments() = {thenBodyValue};
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            blockExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return "/pkg/block"; },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &, std::string &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            [](const primec::ir_lowerer::HirExprViewRange &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Bool;
            },
            [](const std::string &) { return false; },
            error,
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer setup inference helper handles invalid control-flow calls") {
  using Resolution = primec::ir_lowerer::ControlFlowCallReturnKindResolution;

  primec::Expr nonControl;
  nonControl.setKind(primec::Expr::Kind::Call);
  nonControl.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  std::string error = "unchanged";
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            nonControl,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &, std::string &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            [](const primec::ir_lowerer::HirExprViewRange &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const std::string &) { return false; },
            error,
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(error == "unchanged");

  primec::Expr matchExpr;
  matchExpr.setKind(primec::Expr::Kind::Call);
  matchExpr.setName("match");
  error.clear();
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            matchExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &, std::string &errorOut) {
              errorOut = "match lowering failed";
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            [](const primec::ir_lowerer::HirExprViewRange &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const std::string &) { return false; },
            error,
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(error == "match lowering failed");

  primec::Expr ifExpr;
  ifExpr.setKind(primec::Expr::Kind::Call);
  ifExpr.setName("if");
  ifExpr.mutableArgs() = {nonControl};
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            ifExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return std::string(); },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &, std::string &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            [](const primec::ir_lowerer::HirExprViewRange &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](const std::string &) { return false; },
            error,
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr body;
  body.setKind(primec::Expr::Kind::Name);
  body.setName("body");
  primec::Expr blockExpr;
  blockExpr.setKind(primec::Expr::Kind::Call);
  blockExpr.setName("block");
  blockExpr.hasBodyArguments = true;
  blockExpr.mutableBodyArguments() = {body};
  CHECK(primec::ir_lowerer::inferControlFlowCallReturnKind(
            blockExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &) { return "/pkg/block"; },
            [](const primec::ir_lowerer::HirExprView &, primec::Expr &, std::string &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            [](const primec::ir_lowerer::HirExprViewRange &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            },
            [](const std::string &path) { return path == "/pkg/block"; },
            error,
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers pointer builtin call return kinds") {
  using Resolution = primec::ir_lowerer::PointerBuiltinCallReturnKindResolution;

  primec::Expr pointerName;
  pointerName.setKind(primec::Expr::Kind::Name);
  pointerName.setName("ptr");

  primec::Expr dereferenceExpr;
  dereferenceExpr.setKind(primec::Expr::Kind::Call);
  dereferenceExpr.setName("dereference");
  dereferenceExpr.mutableArgs() = {pointerName};

  primec::Expr allocExpr;
  allocExpr.setKind(primec::Expr::Kind::Call);
  allocExpr.setName("/std/intrinsics/memory/alloc");
  allocExpr.mutableTemplateArgs() = {"i32"};
  primec::Expr allocCount;
  allocCount.setKind(primec::Expr::Kind::Literal);
  allocCount.setLiteralValue(2);
  allocExpr.mutableArgs() = {allocCount};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            dereferenceExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            allocExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::Expr reallocExpr;
  reallocExpr.setKind(primec::Expr::Kind::Call);
  reallocExpr.setName("/std/intrinsics/memory/realloc");
  primec::Expr reallocCount;
  reallocCount.setKind(primec::Expr::Kind::Literal);
  reallocCount.setLiteralValue(4);
  reallocExpr.mutableArgs() = {pointerName, reallocCount};

  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            reallocExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr atExpr;
  atExpr.setKind(primec::Expr::Kind::Call);
  atExpr.setName("/std/intrinsics/memory/at");
  primec::Expr atIndex;
  atIndex.setKind(primec::Expr::Kind::Literal);
  atIndex.setLiteralValue(1);
  primec::Expr atCount;
  atCount.setKind(primec::Expr::Kind::Literal);
  atCount.setLiteralValue(4);
  atExpr.mutableArgs() = {pointerName, atIndex, atCount};

  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            atExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);

  primec::Expr atUnsafeExpr;
  atUnsafeExpr.setKind(primec::Expr::Kind::Call);
  atUnsafeExpr.setName("/std/intrinsics/memory/at_unsafe");
  atUnsafeExpr.mutableArgs() = {pointerName, atIndex};

  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            atUnsafeExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
}

TEST_CASE("ir lowerer setup inference helper handles invalid pointer builtin calls") {
  using Resolution = primec::ir_lowerer::PointerBuiltinCallReturnKindResolution;

  primec::Expr nonPointerCall;
  nonPointerCall.setKind(primec::Expr::Kind::Call);
  nonPointerCall.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            nonPointerCall,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr invalidDereference;
  invalidDereference.setKind(primec::Expr::Kind::Call);
  invalidDereference.setName("dereference");
  invalidDereference.mutableArgs() = {};
  CHECK(primec::ir_lowerer::inferPointerBuiltinCallReturnKind(
            invalidDereference,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers comparison/operator return kinds") {
  using Resolution = primec::ir_lowerer::ComparisonOperatorCallReturnKindResolution;

  primec::Expr x;
  x.setKind(primec::Expr::Kind::Name);
  x.setName("x");
  primec::Expr y;
  y.setKind(primec::Expr::Kind::Name);
  y.setName("y");

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("equal");
  comparisonExpr.mutableArgs() = {x, y};

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::inferComparisonOperatorCallReturnKind(
            comparisonExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::Expr plusExpr;
  plusExpr.setKind(primec::Expr::Kind::Call);
  plusExpr.setName("plus");
  plusExpr.mutableArgs() = {x, y};
  CHECK(primec::ir_lowerer::inferComparisonOperatorCallReturnKind(
            plusExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "y") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind right) {
              return (left == primec::ir_lowerer::LocalInfo::ValueKind::Int64 ||
                      right == primec::ir_lowerer::LocalInfo::ValueKind::Int64)
                         ? primec::ir_lowerer::LocalInfo::ValueKind::Int64
                         : primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int64);

  primec::Expr negateExpr;
  negateExpr.setKind(primec::Expr::Kind::Call);
  negateExpr.setName("negate");
  negateExpr.mutableArgs() = {x};
  CHECK(primec::ir_lowerer::inferComparisonOperatorCallReturnKind(
            negateExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float32);
}


TEST_SUITE_END();
