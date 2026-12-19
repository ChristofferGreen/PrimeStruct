#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_transform_binding_fixture.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer setup inference helpers tolerate missing callbacks") {
  primec::Expr directCall;
  directCall.setKind(primec::Expr::Kind::Call);
  directCall.setName("make");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut =
      primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            directCall,
            {},
            primec::ir_lowerer::ResolveSetupInferenceCallReturnKindFn{},
            primec::ir_lowerer::ResolveSetupInferenceCallReturnKindFn{},
            primec::ir_lowerer::ResolveSetupInferenceCallReturnKindFn{},
            kindOut) == primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr receiver;
  receiver.setKind(primec::Expr::Kind::Name);
  receiver.setName("values");
  primec::Expr methodCall = directCall;
  methodCall.isMethodCall = true;
  methodCall.mutableArgs() = {receiver};
  CHECK(primec::ir_lowerer::resolveCallExpressionReturnKind(
            methodCall,
            {},
            primec::ir_lowerer::ResolveSetupInferenceCallReturnKindFn{},
            primec::ir_lowerer::ResolveSetupInferenceCallReturnKindFn{},
            primec::ir_lowerer::ResolveSetupInferenceCallReturnKindFn{},
            kindOut) == primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr index;
  index.setKind(primec::Expr::Kind::Literal);
  index.intWidth = 32;
  index.setLiteralValue(0);
  primec::Expr accessCall;
  accessCall.setKind(primec::Expr::Kind::Call);
  accessCall.setName("at");
  accessCall.mutableArgs() = {receiver, index};
  CHECK(primec::ir_lowerer::resolveArrayKeyValueAccessElementKind(
            accessCall,
            {},
            primec::ir_lowerer::ExprLocalsPredicateFn{},
            kindOut) == primec::ir_lowerer::ArrayKeyValueAccessElementKindResolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr returnCall;
  returnCall.setKind(primec::Expr::Kind::Call);
  returnCall.setName("return");
  returnCall.mutableArgs() = {directCall};
  CHECK(primec::ir_lowerer::inferBodyValueKindWithLocalsScaffolding(
            {returnCall},
            {},
            primec::ir_lowerer::ExprLocalsValueKindFn{},
            primec::ir_lowerer::ExprPredicateFn{},
            primec::ir_lowerer::SetupInferenceBindingKindFn{},
            primec::ir_lowerer::SetupInferenceBindingValueKindFn{},
            primec::ir_lowerer::ExprLocalInfoVisitorFn{},
            primec::ir_lowerer::ExprLocalInfoVisitorFn{},
            primec::ir_lowerer::InferSetupInferenceStructExprPathFn{}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper handles invalid comparison/operator calls") {
  using Resolution = primec::ir_lowerer::ComparisonOperatorCallReturnKindResolution;

  primec::Expr nonOperatorCall;
  nonOperatorCall.setKind(primec::Expr::Kind::Call);
  nonOperatorCall.setName("clamp");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  CHECK(primec::ir_lowerer::inferComparisonOperatorCallReturnKind(
            nonOperatorCall,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr invalidNegate;
  invalidNegate.setKind(primec::Expr::Kind::Call);
  invalidNegate.setName("negate");
  invalidNegate.mutableArgs() = {};
  CHECK(primec::ir_lowerer::inferComparisonOperatorCallReturnKind(
            invalidNegate,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr invalidPlus;
  invalidPlus.setKind(primec::Expr::Kind::Call);
  invalidPlus.setName("plus");
  invalidPlus.mutableArgs() = {nonOperatorCall};
  CHECK(primec::ir_lowerer::inferComparisonOperatorCallReturnKind(
            invalidPlus,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            [](primec::ir_lowerer::LocalInfo::ValueKind left,
               primec::ir_lowerer::LocalInfo::ValueKind) { return left; },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers GPU/buffer call return kinds") {
  using Resolution = primec::ir_lowerer::GpuBufferCallReturnKindResolution;

  primec::Expr gpuExpr;
  gpuExpr.setKind(primec::Expr::Kind::Call);
  gpuExpr.setName("global_id_x");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::inferGpuBufferCallReturnKind(
            gpuExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr bufferName;
  bufferName.setKind(primec::Expr::Kind::Name);
  bufferName.setName("buf");
  primec::Expr index;
  index.setKind(primec::Expr::Kind::Literal);
  index.setLiteralValue(0);
  primec::Expr bufferLoadExpr;
  bufferLoadExpr.setKind(primec::Expr::Kind::Call);
  bufferLoadExpr.setName("buffer_load");
  bufferLoadExpr.mutableArgs() = {bufferName, index};
  CHECK(primec::ir_lowerer::inferGpuBufferCallReturnKind(
            bufferLoadExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "buf") {
                return primec::ir_lowerer::LocalInfo::ValueKind::Float32;
              }
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Float32);
}

TEST_CASE("ir lowerer setup inference helper handles invalid GPU/buffer calls") {
  using Resolution = primec::ir_lowerer::GpuBufferCallReturnKindResolution;

  primec::Expr nonGpuBuffer;
  nonGpuBuffer.setKind(primec::Expr::Kind::Call);
  nonGpuBuffer.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  CHECK(primec::ir_lowerer::inferGpuBufferCallReturnKind(
            nonGpuBuffer,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr bufferLoadExpr;
  bufferLoadExpr.setKind(primec::Expr::Kind::Call);
  bufferLoadExpr.setName("buffer_load");
  bufferLoadExpr.mutableArgs() = {};
  CHECK(primec::ir_lowerer::inferGpuBufferCallReturnKind(
            bufferLoadExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);

  primec::Expr bufferName;
  bufferName.setKind(primec::Expr::Kind::Name);
  bufferName.setName("buf");
  primec::Expr index;
  index.setKind(primec::Expr::Kind::Literal);
  index.setLiteralValue(0);
  bufferLoadExpr.mutableArgs() = {bufferName, index};
  CHECK(primec::ir_lowerer::inferGpuBufferCallReturnKind(
            bufferLoadExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return primec::ir_lowerer::LocalInfo::ValueKind::String;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer setup inference helper infers count-capacity call return kinds") {
  using Resolution = primec::ir_lowerer::CountCapacityCallReturnKindResolution;

  primec::Expr arrayCountExpr;
  arrayCountExpr.setKind(primec::Expr::Kind::Call);
  arrayCountExpr.setName("count");
  arrayCountExpr.isMethodCall = true;

  primec::Expr stringCountExpr;
  stringCountExpr.setKind(primec::Expr::Kind::Call);
  stringCountExpr.setName("count");
  stringCountExpr.isMethodCall = true;

  primec::Expr vectorCapacityExpr;
  vectorCapacityExpr.setKind(primec::Expr::Kind::Call);
  vectorCapacityExpr.setName("capacity");
  vectorCapacityExpr.isMethodCall = true;

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  CHECK(primec::ir_lowerer::inferCountCapacityCallReturnKind(
            arrayCountExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              return expr.name() == "count";
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  CHECK(primec::ir_lowerer::inferCountCapacityCallReturnKind(
            stringCountExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              return expr.name() == "count";
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  CHECK(primec::ir_lowerer::inferCountCapacityCallReturnKind(
            vectorCapacityExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
              return expr.name() == "capacity";
            },
            kindOut) == Resolution::Resolved);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer setup inference helper handles non count-capacity calls") {
  using Resolution = primec::ir_lowerer::CountCapacityCallReturnKindResolution;

  primec::Expr nonCountExpr;
  nonCountExpr.setKind(primec::Expr::Kind::Call);
  nonCountExpr.setName("plus");

  primec::ir_lowerer::LocalInfo::ValueKind kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  CHECK(primec::ir_lowerer::inferCountCapacityCallReturnKind(
            nonCountExpr,
            {},
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            kindOut) == Resolution::NotMatched);
  CHECK(kindOut == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer statement binding helper infers vector kind from initializer call") {
  primec::Expr stmt;
  stmt.setName("values");

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("vector");
  init.mutableTemplateArgs() = {"i64"};

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          {},
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer statement binding helper recovers bool kind from builtin comparison initializer") {
  primec::Expr stmt;
  stmt.setName("shapeOk");

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.intWidth = 32;
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("greater_than");
  init.mutableArgs() = {lhs, rhs};

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          {},
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer statement binding helper prefers semantic temporary facts") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "temporary",
      .name = "makeVec",
      .bindingTypeText = "vector<i64>",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 14,
      .sourceColumn = 5,
      .semanticNodeId = 111,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/makeVec"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(111, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::Expr stmt;
  stmt.setName("values");

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("makeVec");
  init.semanticNodeId = 111;
  primec::Transform staleTransform;
  staleTransform.name = "map";
  staleTransform.templateArgs = {"i32", "i32"};
  init.mutableTransforms().push_back(staleTransform);

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          {},
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          {});

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Vector);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer statement binding helper infers pointer kind from alloc initializer call") {
  primec::Expr stmt;
  stmt.setName("ptr");

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("/std/intrinsics/memory/alloc");
  init.mutableTemplateArgs() = {"i32"};
  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.setLiteralValue(4);
  init.mutableArgs() = {countExpr};

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          {},
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
            if (expr.kind() == primec::Expr::Kind::Call &&
                expr.name() == "/std/intrinsics/memory/alloc") {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
}

TEST_CASE("ir lowerer statement binding helper infers pointer kind from realloc initializer call") {
  primec::Expr stmt;
  stmt.setName("grown");

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("/std/intrinsics/memory/realloc");
  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.setLiteralValue(8);
  init.mutableArgs() = {pointerExpr, countExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  sourceInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ptr", sourceInfo);

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          locals,
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &expr,
             const primec::ir_lowerer::LocalMap &localsIn) {
            if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
              auto it = localsIn.find("ptr");
              return it == localsIn.end() ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown
                                          : it->second.valueKind;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
  CHECK(info.structTypeName == "/pkg/Pair");
}

TEST_CASE("ir lowerer statement binding helper infers pointer kind from checked memory at initializer call") {
  primec::Expr stmt;
  stmt.setName("second");

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(1);

  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.setLiteralValue(2);

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("/std/intrinsics/memory/at");
  init.mutableArgs() = {pointerExpr, indexExpr, countExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  sourceInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ptr", sourceInfo);

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          locals,
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &expr,
             const primec::ir_lowerer::LocalMap &localsIn) {
            if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
              auto it = localsIn.find("ptr");
              return it == localsIn.end() ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown
                                          : it->second.valueKind;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
  CHECK(info.structTypeName == "/pkg/Pair");
}

TEST_CASE("ir lowerer statement binding helper infers pointer kind from unchecked memory at initializer call") {
  primec::Expr stmt;
  stmt.setName("second");

  primec::Expr pointerExpr;
  pointerExpr.setKind(primec::Expr::Kind::Name);
  pointerExpr.setName("ptr");

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(1);

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("/std/intrinsics/memory/at_unsafe");
  init.mutableArgs() = {pointerExpr, indexExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  sourceInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  sourceInfo.structTypeName = "/pkg/Pair";
  locals.emplace("ptr", sourceInfo);

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          locals,
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &expr,
             const primec::ir_lowerer::LocalMap &localsIn) {
            if (expr.kind() == primec::Expr::Kind::Name && expr.name() == "ptr") {
              auto it = localsIn.find("ptr");
              return it == localsIn.end() ? primec::ir_lowerer::LocalInfo::ValueKind::Unknown
                                          : it->second.valueKind;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Pointer);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
  CHECK(info.structTypeName == "/pkg/Pair");
}

TEST_CASE("ir lowerer statement binding helper keeps canonical map constructor value metadata") {
  primec::Expr stmt;
  stmt.setName("value");

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("/std/collections/map/map");
  init.mutableTemplateArgs() = {"i32", "i32"};

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          {},
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
            if (expr.kind() == primec::Expr::Kind::Call &&
                expr.name() == "/std/collections/map/map") {
              return primec::ir_lowerer::LocalInfo::ValueKind::Int32;
            }
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(info.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(info.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer statement binding helper keeps scoped Buffer ctor as Buffer metadata") {
  primec::Expr stmt;
  stmt.setName("value");
  primec::Transform typeTransform;
  typeTransform.name = "Buffer";
  typeTransform.templateArgs = {"i32"};
  stmt.mutableTransforms().push_back(typeTransform);

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Call);
  init.setName("Buffer");
  init.setNamespacePrefix("/std/gfx");
  init.mutableTemplateArgs() = {"i32"};

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          {},
          [](const primec::ir_lowerer::HirExprView &expr) {
            return primec::ir_lowerer::test_support::bindingKindFromTransforms(expr.toExpr());
          },
          [](const primec::ir_lowerer::HirExprView &expr,
             primec::ir_lowerer::LocalInfo::Kind kind) {
            return primec::ir_lowerer::test_support::bindingValueKindFromTransforms(expr.toExpr(),
                                                                                    kind);
          },
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Buffer);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
}

TEST_CASE("ir lowerer statement binding helper inherits map metadata from named source binding") {
  primec::Expr stmt;
  stmt.setName("dst");

  primec::Expr init;
  init.setKind(primec::Expr::Kind::Name);
  init.setName("srcMap");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo sourceInfo;
  sourceInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  sourceInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  sourceInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  locals.emplace("srcMap", sourceInfo);

  const primec::ir_lowerer::StatementBindingTypeInfo info =
      primec::ir_lowerer::inferStatementBindingTypeInfo(
          stmt,
          init,
          locals,
          [](const primec::ir_lowerer::HirExprView &) {
            return primec::ir_lowerer::LocalInfo::Kind::Value;
          },
          [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          },
          [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
            return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
          });

  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(info.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(info.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
}

TEST_CASE("ir lowerer statement binding helper infers call parameter local info") {
  primec::Expr literalInit;
  literalInit.setKind(primec::Expr::Kind::Literal);
  literalInit.setLiteralValue(7);

  primec::Expr param;
  param.setName("value");
  param.mutableArgs() = {literalInit};

  primec::ir_lowerer::LocalInfo info;
  info.index = 12;
  std::string error;
  REQUIRE(primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::ir_lowerer::HirExprView &) { return true; },
      [](const primec::ir_lowerer::HirExprView &) {
        return primec::ir_lowerer::LocalInfo::Kind::Value;
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
        if (expr.kind() == primec::Expr::Kind::Literal) {
          return primec::ir_lowerer::LocalInfo::ValueKind::Int64;
        }
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.index == 12);
  CHECK(info.isMutable);
  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
}

TEST_CASE("ir lowerer statement binding helper preserves specialized vector struct paths for mutable vector parameters") {
  primec::Expr param;
  param.setName("pixels");
  primec::Transform mutTransform;
  mutTransform.name = "mut";
  param.mutableTransforms().push_back(mutTransform);
  primec::Transform vectorTransform;
  vectorTransform.name = "vector";
  vectorTransform.templateArgs.push_back("i32");
  param.mutableTransforms().push_back(vectorTransform);

  primec::ir_lowerer::LocalInfo info;
  info.index = 4;
  std::string error;
  REQUIRE(primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::ir_lowerer::HirExprView &expr) {
        return primec::ir_lowerer::isBindingMutable(expr);
      },
      [](const primec::ir_lowerer::HirExprView &expr) {
        return primec::ir_lowerer::test_support::bindingKindFromTransforms(expr.toExpr());
      },
      [](const primec::ir_lowerer::HirExprView &expr, primec::ir_lowerer::LocalInfo::Kind kind) {
        return primec::ir_lowerer::test_support::bindingValueKindFromTransforms(expr.toExpr(),
                                                                                kind);
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      info,
      error));
  CHECK(error.empty());

  primec::ir_lowerer::LocalMap locals;
  locals.emplace("pixels", info);
  primec::Expr nameExpr;
  nameExpr.setKind(primec::Expr::Kind::Name);
  nameExpr.setName("pixels");
  CHECK(primec::ir_lowerer::inferStructPathFromNameExpr(nameExpr, locals)
            .rfind("/std/collections/vector/Vector__", 0) == 0);
}

TEST_CASE("ir lowerer statement binding helper recovers bool default parameter kind from builtin comparison") {
  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.intWidth = 32;
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr defaultInit;
  defaultInit.setKind(primec::Expr::Kind::Call);
  defaultInit.setName("equal");
  defaultInit.mutableArgs() = {lhs, rhs};

  primec::Expr param;
  param.setName("shapeOk");
  param.mutableArgs() = {defaultInit};

  primec::ir_lowerer::LocalInfo info;
  info.index = 21;
  std::string error;
  REQUIRE(primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &) {
        return primec::ir_lowerer::LocalInfo::Kind::Value;
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
}

TEST_CASE("ir lowerer statement binding helper sets string parameter defaults") {
  primec::Expr literalInit;
  literalInit.setKind(primec::Expr::Kind::Literal);
  literalInit.setLiteralValue(0);

  primec::Expr param;
  param.setName("label");
  param.mutableArgs() = {literalInit};

  primec::ir_lowerer::LocalInfo info;
  info.index = 3;
  std::string error;
  REQUIRE(primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &) {
        return primec::ir_lowerer::LocalInfo::Kind::Value;
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &) { return true; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::String);
  CHECK(info.stringSource == primec::ir_lowerer::LocalInfo::StringSource::RuntimeIndex);
  CHECK(info.stringIndex == -1);
  CHECK(info.argvChecked);
}

TEST_CASE("ir lowerer statement binding helper classifies variadic Result parameters") {
  primec::Expr param;
  param.setName("values");
  primec::Transform argsTransform;
  argsTransform.name = "args";
  argsTransform.templateArgs.push_back("Result<i32, ParseError>");
  param.mutableTransforms().push_back(argsTransform);

  primec::ir_lowerer::LocalInfo info;
  info.index = 9;
  std::string error;
  REQUIRE(primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &expr) {
        return primec::ir_lowerer::test_support::bindingKindFromTransforms(expr.toExpr());
      },
      [](const primec::ir_lowerer::HirExprView &expr, primec::ir_lowerer::LocalInfo::Kind kind) {
        return primec::ir_lowerer::test_support::bindingValueKindFromTransforms(expr.toExpr(),
                                                                                kind);
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.kind == primec::ir_lowerer::LocalInfo::Kind::Array);
  CHECK(info.isArgsPack);
  CHECK(info.isResult);
  CHECK(info.resultHasValue);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(info.resultValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(info.resultErrorType == "ParseError");
}

TEST_CASE("ir lowerer statement binding helper uses semantic query facts for default Result params") {
  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "loadValue",
      .queryTypeText = "Result<i64, ParseError>",
      .bindingTypeText = "Result<i64, ParseError>",
      .receiverBindingTypeText = "",
      .hasResultType = true,
      .resultTypeHasValue = true,
      .resultValueType = "i64",
      .resultErrorType = "ParseError",
      .sourceLine = 27,
      .sourceColumn = 9,
      .semanticNodeId = 313,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/loadValue"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(313, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::Expr defaultInit;
  defaultInit.setKind(primec::Expr::Kind::Call);
  defaultInit.setName("loadValue");
  defaultInit.semanticNodeId = 313;
  primec::Transform staleTransform;
  staleTransform.name = "vector";
  staleTransform.templateArgs = {"i32"};
  defaultInit.mutableTransforms().push_back(staleTransform);

  primec::Expr param;
  param.setName("value");
  param.mutableArgs() = {defaultInit};

  primec::ir_lowerer::LocalInfo info;
  info.index = 4;
  std::string error;
  REQUIRE(primec::ir_lowerer::inferCallParameterLocalInfo(
      param,
      {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &) {
        return primec::ir_lowerer::LocalInfo::Kind::Value;
      },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo::Kind) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &, primec::ir_lowerer::LocalInfo &) {},
      [](const primec::ir_lowerer::HirExprView &) { return false; },
      info,
      error,
      {},
      {},
      {}));
  CHECK(error.empty());
  CHECK(info.isResult);
  CHECK(info.resultHasValue);
  CHECK(info.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(info.resultValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(info.resultErrorType == "ParseError");
}

TEST_SUITE_END();
