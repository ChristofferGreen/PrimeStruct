#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_callback_factories.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer result helpers try emit Result.ok method calls") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("ok");

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Literal);
  valueExpr.setLiteralValue(7);

  primec::ir_lowerer::LocalMap locals;
  std::vector<primec::IrInstruction> instructions;
  std::string error;
  const auto inferNoStruct = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return std::string{}; };
  const auto neverFileHandle = [](const primec::ir_lowerer::HirExprView &,
                                  const primec::ir_lowerer::LocalMap &) { return false; };
  const auto resolveNoDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto allocTempLocal = []() { return 19; };
  const auto resolveNoStructLayout = [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) {
    return false;
  };

  expr.mutableArgs() = {resultType};
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Unknown;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == EmitResult::Emitted);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[0].imm == 0);

  instructions.clear();
  primec::Expr nonResultExpr = expr;
  nonResultExpr.setName("map");
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            nonResultExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Unknown;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == EmitResult::NotHandled);
  CHECK(instructions.empty());

  bool inferCalled = false;
  bool emitCalled = false;
  expr.mutableArgs() = {resultType, valueExpr};
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              inferCalled = true;
              return ValueKind::Bool;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == EmitResult::Emitted);
  CHECK(inferCalled);
  CHECK(emitCalled);

  expr.mutableArgs() = {resultType, valueExpr, valueExpr};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int32;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Error);
  CHECK(error == "Result.ok accepts at most one argument");

  emitCalled = false;
  expr.mutableArgs() = {resultType, valueExpr};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::String;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalled);

  emitCalled = false;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int64;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Error);
  CHECK(error == "IR backends only support Result.ok with supported payload values");
  CHECK_FALSE(emitCalled);

  emitCalled = false;
  primec::Expr fileValueExpr;
  fileValueExpr.setKind(primec::Expr::Kind::Name);
  fileValueExpr.setName("file");
  expr.mutableArgs() = {resultType, fileValueExpr};
  primec::ir_lowerer::LocalInfo fileInfo;
  fileInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  fileInfo.valueKind = ValueKind::Int64;
  fileInfo.isFileHandle = true;
  fileInfo.index = 23;
  locals.emplace("file", fileInfo);
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int64;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            [](const primec::ir_lowerer::HirExprView &value,
               const primec::ir_lowerer::LocalMap &valueLocals) {
              if (value.kind() != primec::Expr::Kind::Name) {
                return false;
              }
              auto it = valueLocals.find(value.name());
              return it != valueLocals.end() && it->second.isFileHandle;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalled);

  error.clear();
  expr.mutableArgs() = {resultType, valueExpr};
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int32;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            neverFileHandle,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            allocTempLocal,
            resolveNoStructLayout,
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Error);
  CHECK(error.empty());
}

TEST_CASE("ir lowerer result helpers emit Buffer Result.ok method calls") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("ok");

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("buffer");
  expr.mutableArgs() = {resultType, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo bufferInfo;
  bufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferInfo.valueKind = ValueKind::Int32;
  bufferInfo.index = 11;
  locals.emplace("buffer", bufferInfo);

  bool emitCalled = false;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int64;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string{};
            },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            []() { return 0; },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalled);
}

TEST_CASE("ir lowerer result helpers pack single-slot struct Result.ok values") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("ok");

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("label");
  expr.mutableArgs() = {resultType, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo labelInfo;
  labelInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  labelInfo.valueKind = ValueKind::Int64;
  labelInfo.structTypeName = "/pkg/Label";
  labelInfo.index = 7;
  locals.emplace("label", labelInfo);

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int64;
            },
            [](const primec::ir_lowerer::HirExprView &value, const primec::ir_lowerer::LocalMap &) {
              return value.kind() == primec::Expr::Kind::Name && value.name() == "label"
                         ? "/pkg/Label"
                         : std::string{};
            },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::LoadLocal, 7});
              return true;
            },
            []() { return 23; },
            [](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layoutOut) {
              if (structPath != "/pkg/Label") {
                return false;
              }
              layoutOut = primec::ir_lowerer::StructSlotLayoutInfo{};
              layoutOut.structPath = structPath;
              layoutOut.totalSlots = 1;
              primec::ir_lowerer::StructSlotFieldInfo field;
              field.slotOffset = 0;
              field.slotCount = 1;
              field.valueKind = ValueKind::Int32;
              layoutOut.fields.push_back(field);
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[2].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[3].op == primec::IrOpcode::LoadIndirect);
}

TEST_CASE("ir lowerer result helpers preserve multi-slot struct Result.ok values") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("ok");

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("pair");
  expr.mutableArgs() = {resultType, valueExpr};

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo pairInfo;
  pairInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  pairInfo.valueKind = ValueKind::Int64;
  pairInfo.structTypeName = "/pkg/Pair";
  pairInfo.index = 9;
  locals.emplace("pair", pairInfo);

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            expr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Int64;
            },
            [](const primec::ir_lowerer::HirExprView &value, const primec::ir_lowerer::LocalMap &) {
              return value.kind() == primec::Expr::Kind::Name && value.name() == "pair"
                         ? "/pkg/Pair"
                         : std::string{};
            },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              instructions.push_back({primec::IrOpcode::LoadLocal, 9});
              return true;
            },
            []() -> int32_t {
              CHECK(false);
              return 0;
            },
            [](const std::string &structPath, primec::ir_lowerer::StructSlotLayoutInfo &layoutOut) {
              if (structPath != "/pkg/Pair") {
                return false;
              }
              layoutOut = primec::ir_lowerer::StructSlotLayoutInfo{};
              layoutOut.structPath = structPath;
              layoutOut.totalSlots = 2;
              primec::ir_lowerer::StructSlotFieldInfo left;
              left.slotOffset = 0;
              left.slotCount = 1;
              left.valueKind = ValueKind::Int32;
              layoutOut.fields.push_back(left);
              primec::ir_lowerer::StructSlotFieldInfo right;
              right.slotOffset = 1;
              right.slotCount = 1;
              right.valueKind = ValueKind::Int32;
              layoutOut.fields.push_back(right);
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
}

TEST_CASE("ir lowerer result helpers resolve definition result metadata") {
  primec::Definition callee;
  callee.fullPath = "/make";

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("make");

  auto lookupLocal = [](const std::string &) { return primec::ir_lowerer::LocalResultInfo{}; };
  auto resolveNone =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDirect =
      [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return &callee;
  };
  auto lookupDefinition = [](const std::string &path, primec::ir_lowerer::ResultExprInfo &out) {
    if (path != "/make") {
      return false;
    }
    out.isResult = true;
    out.hasValue = false;
    out.errorType = "FileError";
    return true;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfo(
      callExpr, lookupLocal, resolveNone, resolveDirect, lookupDefinition, out));
  CHECK(out.isResult);
  CHECK_FALSE(out.hasValue);
  CHECK(out.errorType == "FileError");
}

TEST_CASE("ir lowerer result helpers tolerate missing direct result metadata callbacks") {
  primec::Expr localName;
  localName.setKind(primec::Expr::Kind::Name);
  localName.setName("value");

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("make");

  primec::ir_lowerer::ResultExprInfo out;
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfo(
      localName,
      primec::ir_lowerer::LookupLocalResultInfoFn{},
      primec::ir_lowerer::ResolveCallDefinitionFn{},
      primec::ir_lowerer::ResolveCallDefinitionFn{},
      primec::ir_lowerer::LookupDefinitionResultInfoFn{},
      out));
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfo(
      callExpr,
      primec::ir_lowerer::LookupLocalResultInfoFn{},
      primec::ir_lowerer::ResolveCallDefinitionFn{},
      primec::ir_lowerer::ResolveCallDefinitionFn{},
      primec::ir_lowerer::LookupDefinitionResultInfoFn{},
      out));
}

TEST_CASE("ir lowerer result helpers resolve from locals and return-info lookups") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localResult;
  localResult.isResult = true;
  localResult.resultHasValue = true;
  localResult.resultErrorType = "FileError";
  locals.emplace("value", localResult);

  primec::Expr localNameExpr;
  localNameExpr.setKind(primec::Expr::Kind::Name);
  localNameExpr.setName("value");

  primec::Definition methodDef;
  methodDef.fullPath = "/method";
  primec::Expr methodReceiver;
  methodReceiver.setKind(primec::Expr::Kind::Name);
  methodReceiver.setName("obj");
  primec::Expr methodCallExpr;
  methodCallExpr.setKind(primec::Expr::Kind::Call);
  methodCallExpr.isMethodCall = true;
  methodCallExpr.setName("do_it");
  methodCallExpr.mutableArgs() = {methodReceiver};

  auto resolveMethodCall =
      [&](const primec::ir_lowerer::HirExprView &,
          const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return &methodDef;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &path, primec::ir_lowerer::ReturnInfo &info) {
    if (path != "/method") {
      return false;
    }
    info = primec::ir_lowerer::ReturnInfo{};
    info.isResult = true;
    info.resultHasValue = false;
    info.resultErrorType = "MethodError";
    return true;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      localNameExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.errorType == "FileError");

  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      methodCallExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK_FALSE(out.hasValue);
  CHECK(out.errorType == "MethodError");

  primec::Expr unknownName;
  unknownName.setKind(primec::Expr::Kind::Name);
  unknownName.setName("missing");
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      unknownName, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
}

TEST_CASE("ir lowerer result helpers require semantic query facts for generic call result metadata") {
  primec::Expr queryExpr;
  queryExpr.setKind(primec::Expr::Kind::Call);
  queryExpr.setName("lookup");
  queryExpr.semanticNodeId = 63;

  const auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "lookup",
      .queryTypeText = "Result<i32, FileError>",
      .bindingTypeText = "Result<i32, FileError>",
      .receiverBindingTypeText = "",
      .hasResultType = true,
      .resultTypeHasValue = true,
      .resultValueType = "i64",
      .resultErrorType = "StaleError",
      .sourceLine = 11,
      .sourceColumn = 7,
      .semanticNodeId = 63,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
      .resultValueTypeId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
      .resultErrorTypeId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "FileError"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(63, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::ResultExprInfo out;
  std::string error;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(queryExpr,
                                                            {},
                                                            resolveMethodCall,
                                                            resolveDefinitionCall,
                                                            lookupReturnInfo,
                                                            inferExprKind,
                                                            out,
                                                            &error));
  CHECK(error.empty());
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "FileError");

  primec::SemanticProgram missingSemanticProgram;
  const auto missingTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  out = {};
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(queryExpr,
                                                                  {},
                                                                  resolveMethodCall,
                                                                  resolveDefinitionCall,
                                                                  lookupReturnInfo,
                                                                  inferExprKind,
                                                                  out,
                                                                  &error));
  CHECK(error == "missing semantic-product query fact: lookup");
}

TEST_CASE("ir lowerer result helpers use semantic query facts for direct Result ok payload metadata") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr queryExpr;
  queryExpr.setKind(primec::Expr::Kind::Call);
  queryExpr.setName("lookup");
  queryExpr.semanticNodeId = 263;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, queryExpr};

  const auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  primec::Definition staleCallee;
  staleCallee.fullPath = "/StalePayload";
  int resolveDefinitionCalls = 0;
  const auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
    ++resolveDefinitionCalls;
    CHECK(expr.semanticNodeId == 263);
    return &staleCallee;
  };
  const auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "lookup",
      .queryTypeText = "i32",
      .bindingTypeText = "",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 11,
      .sourceColumn = 7,
      .semanticNodeId = 263,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
      .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(263, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  bool fallbackCalled = false;
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind =
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        fallbackCalled = true;
        return ValueKind::Int64;
      };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int32);
  CHECK(out.valueStructType.empty());
  CHECK_FALSE(fallbackCalled);
  CHECK(resolveDefinitionCalls == 0);

  primec::SemanticProgram missingSemanticProgram;
  const auto missingTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  out = {};
  fallbackCalled = false;
  resolveDefinitionCalls = 0;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Unknown);
  CHECK(out.valueStructType.empty());
  CHECK_FALSE(fallbackCalled);
  CHECK(resolveDefinitionCalls == 0);
}

TEST_CASE("ir lowerer result helpers infer syntax-owned direct Result ok payloads") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr left;
  left.setKind(primec::Expr::Kind::Name);
  left.setName("value");

  primec::Expr right;
  right.setKind(primec::Expr::Kind::Literal);
  right.setLiteralValue(3);
  right.intWidth = 32;

  primec::Expr plusExpr;
  plusExpr.setKind(primec::Expr::Kind::Call);
  plusExpr.setName("plus");
  plusExpr.mutableArgs() = {left, right};
  plusExpr.semanticNodeId = 464;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, plusExpr};

  const auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  int resolveDefinitionCalls = 0;
  const auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    ++resolveDefinitionCalls;
    return nullptr;
  };
  const auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };

  primec::SemanticProgram semanticProgram;
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirScopeR0(semanticProgram);

  int fallbackCalls = 0;
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind =
      [&](const primec::ir_lowerer::HirExprView &expr, const primec::ir_lowerer::LocalMap &) {
        ++fallbackCalls;
        CHECK(expr.name() == "plus");
        return ValueKind::Int32;
      };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int32);
  CHECK(out.valueStructType.empty());
  CHECK(fallbackCalls == 1);
  CHECK(resolveDefinitionCalls == 0);
}

TEST_CASE("ir lowerer result helpers use semantic binding facts for direct Result ok name payloads") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr payloadExpr;
  payloadExpr.setKind(primec::Expr::Kind::Name);
  payloadExpr.setName("payload");
  payloadExpr.semanticNodeId = 364;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, payloadExpr};

  const auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };

  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "local",
      .name = "payload",
      .bindingTypeText = "",
      .isMutable = false,
      .isEntryArgString = false,
      .isUnsafeReference = false,
      .referenceRoot = "",
      .sourceLine = 12,
      .sourceColumn = 5,
      .semanticNodeId = 364,
      .resolvedPathId = primec::InvalidSymbolId,
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(364, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::ir_lowerer::LocalInfo localPayload;
  localPayload.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  localPayload.valueKind = ValueKind::Int64;
  const primec::ir_lowerer::LocalMap locals{{"payload", localPayload}};

  bool fallbackCalled = false;
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind =
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        fallbackCalled = true;
        return ValueKind::Int64;
      };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(okExpr,
                                                            locals,
                                                            resolveMethodCall,
                                                            resolveDefinitionCall,
                                                            lookupReturnInfo,
                                                            inferExprKind,
                                                            out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int32);
  CHECK_FALSE(fallbackCalled);

  primec::SemanticProgram missingSemanticProgram;
  const auto missingTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  out = {};
  fallbackCalled = false;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(okExpr,
                                                            locals,
                                                            resolveMethodCall,
                                                            resolveDefinitionCall,
                                                            lookupReturnInfo,
                                                            inferExprKind,
                                                            out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == ValueKind::Int64);
  CHECK_FALSE(fallbackCalled);
}

TEST_CASE("ir lowerer result helpers reject resolved-path semantic query fallback in production mode") {
  primec::Expr queryExpr;
  queryExpr.setKind(primec::Expr::Kind::Call);
  queryExpr.setName("lookup");
  queryExpr.semanticNodeId = 163;

  const auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::SemanticProgram semanticProgram;
  semanticProgram.directCallTargets.push_back(primec::SemanticProgramDirectCallTarget{
      .scopePath = "/main",
      .callName = "lookup",
      .sourceLine = 11,
      .sourceColumn = 7,
      .semanticNodeId = 163,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
      .stdlibSurfaceId = std::nullopt,
  });
  const primec::SymbolId callNameId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "lookup");
  const primec::SymbolId resolvedPathId =
      primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup");
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "lookup",
      .queryTypeText = "Result<i32, FileError>",
      .bindingTypeText = "Result<i32, FileError>",
      .receiverBindingTypeText = "",
      .hasResultType = true,
      .resultTypeHasValue = true,
      .resultValueType = "i32",
      .resultErrorType = "FileError",
      .sourceLine = 11,
      .sourceColumn = 7,
      .semanticNodeId = 0,
      .callNameId = callNameId,
      .resolvedPathId = resolvedPathId,
  });
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirScopeR1(semanticProgram);

  primec::ir_lowerer::ResultExprInfo out;
  std::string error;
  CHECK_FALSE(primec::ir_lowerer::resolveResultExprInfoFromLocals(queryExpr,
                                                                  {},
                                                                  resolveMethodCall,
                                                                  resolveDefinitionCall,
                                                                  lookupReturnInfo,
                                                                  inferExprKind,
                                                                  out,
                                                                  &error));
  CHECK(error == "missing semantic-product query fact: lookup");
}

TEST_CASE("ir lowerer inference dispatch requires semantic try facts") {
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &,
                                   primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           primec::ir_lowerer::LocalInfo::ValueKind &) {
    return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
  };
  state.inferCallExprCountAccessGpuFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprControlFlowFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         std::string &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                              const primec::ir_lowerer::LocalMap &,
                                              primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };

  primec::Expr operandExpr;
  operandExpr.setKind(primec::Expr::Kind::Name);
  operandExpr.setName("source");

  primec::Expr tryExpr;
  tryExpr.setKind(primec::Expr::Kind::Call);
  tryExpr.setName("try");
  tryExpr.mutableArgs() = {operandExpr};
  tryExpr.semanticNodeId = 64;

  primec::SemanticProgram semanticProgram;
  semanticProgram.tryFacts.push_back(primec::SemanticProgramTryFact{
      .scopePath = "/main",
      .operandBindingTypeText = "Result<bool, FileError>",
      .operandReceiverBindingTypeText = "",
      .operandQueryTypeText = "Result<bool, FileError>",
      .valueType = "bool",
      .errorType = "FileError",
      .contextReturnKind = "return",
      .onErrorHandlerPath = "/handler",
      .onErrorErrorType = "FileError",
      .onErrorBoundArgCount = 1,
      .sourceLine = 12,
      .sourceColumn = 9,
      .semanticNodeId = 64,
      .operandResolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
  });
  semanticProgram.publishedRoutingLookups.tryFactIndicesByExpr.insert_or_assign(64, 0);
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);
  const HirCallTargetsScope hirScope59(semanticProgram);
  hirCallTargets.refresh(semanticProgram);

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
          .error = &error,
      },
      state,
      error));
  CHECK(state.inferExprKind(tryExpr, {}) == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(error.empty());

  primec::SemanticProgram staleValueTextSemanticProgram;
  staleValueTextSemanticProgram.tryFacts.push_back(primec::SemanticProgramTryFact{
      .scopePath = "/main",
      .operandBindingTypeText = "Result<bool, FileError>",
      .operandReceiverBindingTypeText = "",
      .operandQueryTypeText = "Result<bool, FileError>",
      .valueType = "string",
      .errorType = "FileError",
      .contextReturnKind = "return",
      .onErrorHandlerPath = "/handler",
      .onErrorErrorType = "FileError",
      .onErrorBoundArgCount = 1,
      .sourceLine = 12,
      .sourceColumn = 9,
      .semanticNodeId = 64,
      .operandResolvedPathId =
          primec::semanticProgramInternCallTargetString(
              staleValueTextSemanticProgram,
              "/lookup"),
      .valueTypeId =
          primec::semanticProgramInternCallTargetString(
              staleValueTextSemanticProgram,
              "bool"),
  });
  staleValueTextSemanticProgram.publishedRoutingLookups.tryFactIndicesByExpr
      .insert_or_assign(64, 0);
  const auto staleValueTextSemanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(
          &staleValueTextSemanticProgram);
  const HirCallTargetsScope hirScope58(staleValueTextSemanticProgram);
  hirCallTargets.refresh(staleValueTextSemanticProgram);
  error.clear();
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
          .error = &error,
      },
      state,
      error));
  CHECK(state.inferExprKind(tryExpr, {}) ==
        primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(error.empty());

  primec::SemanticProgram missingSemanticProgram;
  const auto missingSemanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&missingSemanticProgram);
  const HirCallTargetsScope hirScope57(missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  error.clear();
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
          .error = &error,
      },
      state,
      error));
  CHECK(state.inferExprKind(tryExpr, {}) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(error == "missing semantic-product try fact: try");

  primec::ir_lowerer::LocalInfo localResultInfo;
  localResultInfo.isResult = true;
  localResultInfo.resultHasValue = true;
  localResultInfo.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  localResultInfo.resultErrorType = "FileError";

  primec::ir_lowerer::LocalMap locals;
  locals.emplace("source", localResultInfo);

  error.clear();
  CHECK(state.inferExprKind(tryExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(error == "missing semantic-product try fact: try");

  primec::SemanticProgram incompleteSemanticProgram;
  incompleteSemanticProgram.tryFacts.push_back(primec::SemanticProgramTryFact{
      .scopePath = "/main",
      .operandBindingTypeText = "Result<string, FileError>",
      .operandReceiverBindingTypeText = "",
      .operandQueryTypeText = "Result<string, FileError>",
      .valueType = "",
      .errorType = "FileError",
      .contextReturnKind = "return",
      .onErrorHandlerPath = "/handler",
      .onErrorErrorType = "FileError",
      .onErrorBoundArgCount = 1,
      .sourceLine = 12,
      .sourceColumn = 9,
      .semanticNodeId = 64,
      .operandResolvedPathId = primec::semanticProgramInternCallTargetString(incompleteSemanticProgram, "/lookup"),
  });
  incompleteSemanticProgram.publishedRoutingLookups.tryFactIndicesByExpr.insert_or_assign(
      64, 0);
  const auto incompleteSemanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&incompleteSemanticProgram);
  const HirCallTargetsScope hirScope56(incompleteSemanticProgram);
  hirCallTargets.refresh(incompleteSemanticProgram);
  error.clear();
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
          .error = &error,
      },
      state,
      error));
  CHECK(state.inferExprKind(tryExpr, locals) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(error == "incomplete semantic-product try fact: try");
}

TEST_CASE("ir lowerer inference dispatch rejects operand-path semantic try fallback in production mode") {
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  primec::ir_lowerer::LowerInferenceSetupBootstrapState state;
  state.inferLiteralOrNameExprKind = [](const primec::ir_lowerer::HirExprView &,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprBaseKind = [](const primec::ir_lowerer::HirExprView &,
                                   const primec::ir_lowerer::LocalMap &,
                                   primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprDirectReturnKind = [](const primec::ir_lowerer::HirExprView &,
                                           const primec::ir_lowerer::LocalMap &,
                                           primec::ir_lowerer::LocalInfo::ValueKind &) {
    return primec::ir_lowerer::CallExpressionReturnKindResolution::NotResolved;
  };
  state.inferCallExprCountAccessGpuFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprOperatorFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                               const primec::ir_lowerer::LocalMap &,
                                               primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };
  state.inferCallExprControlFlowFallbackKind =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &,
         std::string &,
         primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
        kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
        return false;
      };
  state.inferCallExprPointerFallbackKind = [](const primec::ir_lowerer::HirExprView &,
                                              const primec::ir_lowerer::LocalMap &,
                                              primec::ir_lowerer::LocalInfo::ValueKind &kindOut) {
    kindOut = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
    return false;
  };

  primec::Expr operandExpr;
  operandExpr.setKind(primec::Expr::Kind::Call);
  operandExpr.setName("lookup");
  operandExpr.semanticNodeId = 164;

  primec::Expr tryExpr;
  tryExpr.setKind(primec::Expr::Kind::Call);
  tryExpr.setName("try");
  tryExpr.mutableArgs() = {operandExpr};
  tryExpr.semanticNodeId = 165;
  tryExpr.sourceLine = 12;
  tryExpr.sourceColumn = 9;

  primec::SemanticProgram semanticProgram;
  semanticProgram.directCallTargets.push_back(primec::SemanticProgramDirectCallTarget{
      .scopePath = "/main",
      .callName = "lookup",
      .sourceLine = 12,
      .sourceColumn = 9,
      .semanticNodeId = 164,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
      .stdlibSurfaceId = std::nullopt,
  });
  semanticProgram.tryFacts.push_back(primec::SemanticProgramTryFact{
      .scopePath = "/main",
      .operandBindingTypeText = "Result<bool, FileError>",
      .operandReceiverBindingTypeText = "",
      .operandQueryTypeText = "Result<bool, FileError>",
      .valueType = "bool",
      .errorType = "FileError",
      .contextReturnKind = "return",
      .onErrorHandlerPath = "/handler",
      .onErrorErrorType = "FileError",
      .onErrorBoundArgCount = 1,
      .sourceLine = 12,
      .sourceColumn = 9,
      .semanticNodeId = 0,
      .operandResolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
  });
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  const HirCallTargetsScope hirScope60(semanticProgram);

  std::string error;
  CHECK(primec::ir_lowerer::runLowerInferenceExprKindDispatchSetup(
      {
          .defMap = &defMap,
          .resolveExprPath = [](const primec::ir_lowerer::HirExprView &) { return std::string{}; },
          .error = &error,
      },
      state,
      error));
  CHECK(state.inferExprKind(tryExpr, {}) == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(error == "missing semantic-product try fact: try");
}

TEST_CASE("ir lowerer result helpers resolve direct Result.ok struct payload metadata") {
  primec::Definition labelDef;
  labelDef.fullPath = "/pkg/Label";
  labelDef.transforms.push_back(primec::Transform{"struct"});

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr labelCall;
  labelCall.setKind(primec::Expr::Kind::Call);
  labelCall.setName("Label");

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, labelCall};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &expr) -> primec::ir_lowerer::HirDefinitionPtr {
    if (expr.kind() == primec::Expr::Kind::Call && expr.name() == "Label") {
      return &labelDef;
    }
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) { return false; };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Unknown);
  CHECK(out.valueStructType == "/pkg/Label");
}

TEST_CASE("ir lowerer result helpers resolve direct Result.ok comparison payload metadata") {
  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("greater_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, comparisonExpr};

  auto resolveMethodCall = primec::validation_test_support::noMethodDefinition;

  auto resolveDefinitionCall = primec::validation_test_support::noDefinitionCall;

  auto lookupReturnInfo = primec::validation_test_support::noReturnInfo;
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                          const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(out.valueStructType.empty());
}

TEST_CASE("ir lowerer result helpers emit direct Result.ok comparison payloads") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.setLiteralValue(1);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(0);

  primec::Expr comparisonExpr;
  comparisonExpr.setKind(primec::Expr::Kind::Call);
  comparisonExpr.setName("greater_than");
  comparisonExpr.mutableArgs() = {lhs, rhs};

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, comparisonExpr};

  primec::ir_lowerer::LocalMap locals;
  bool emitCalled = false;
  std::string error;
  const auto inferNoStruct = [](const primec::ir_lowerer::HirExprView &,
                                const primec::ir_lowerer::LocalMap &) { return std::string{}; };
  const auto resolveNoDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  const auto resolveNoStructLayout = [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) {
    return false;
  };

  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            okExpr,
            locals,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return ValueKind::Unknown;
            },
            inferNoStruct,
            resolveNoDefinitionCall,
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            []() { return 17; },
            resolveNoStructLayout,
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalled);
}

TEST_CASE("ir lowerer result helpers emit direct Result.ok arithmetic payloads") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr lhs;
  lhs.setKind(primec::Expr::Kind::Literal);
  lhs.setLiteralValue(2);

  primec::Expr rhs = lhs;
  rhs.setLiteralValue(3);

  primec::Expr multiplyExpr;
  multiplyExpr.setKind(primec::Expr::Kind::Call);
  multiplyExpr.setName("multiply");
  multiplyExpr.semanticNodeId = 1377;
  multiplyExpr.mutableArgs() = {lhs, rhs};

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, multiplyExpr};

  primec::SemanticProgram semanticProgram;
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);

  bool inferCalled = false;
  bool emitCalled = false;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            okExpr,
            {},
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              inferCalled = true;
              return ValueKind::Int32;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string{};
            },
            [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
              return nullptr;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            []() { return 17; },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(inferCalled);
  CHECK(emitCalled);
}

TEST_CASE("ir lowerer result helpers emit Result.ok payloads from semantic query facts") {
  using EmitResult = primec::ir_lowerer::ResultOkMethodCallEmitResult;
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr payloadExpr;
  payloadExpr.setKind(primec::Expr::Kind::Call);
  payloadExpr.setName("lookup");
  payloadExpr.semanticNodeId = 913;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultType, payloadExpr};

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "lookup",
      .queryTypeText = "i32",
      .bindingTypeText = "",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 9,
      .sourceColumn = 11,
      .semanticNodeId = 913,
      .resolvedPathId = primec::semanticProgramInternCallTargetString(semanticProgram, "/lookup"),
      .queryTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
      .bindingTypeTextId = primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(913, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  primec::Definition staleCallee;
  staleCallee.fullPath = "/StalePayload";
  int resolveDefinitionCalls = 0;
  bool inferCalled = false;
  bool emitCalled = false;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            okExpr,
            {},
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              inferCalled = true;
              return ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string{};
            },
            [&](const primec::ir_lowerer::HirExprView &valueExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++resolveDefinitionCalls;
              CHECK(valueExpr.semanticNodeId == 913);
              return &staleCallee;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &valueExpr,
                const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              CHECK(valueExpr.semanticNodeId == 913);
              return true;
            },
            []() { return 17; },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalled);
  CHECK_FALSE(inferCalled);
  CHECK(resolveDefinitionCalls == 1);

  primec::SemanticProgram queryTypeSemanticProgram;
  queryTypeSemanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "lookup",
      .queryTypeText = "",
      .bindingTypeText = "",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 9,
      .sourceColumn = 11,
      .semanticNodeId = 913,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(queryTypeSemanticProgram, "/lookup"),
      .queryTypeTextId =
          primec::semanticProgramInternCallTargetString(queryTypeSemanticProgram, "i32"),
      .bindingTypeTextId = primec::InvalidSymbolId,
  });
  queryTypeSemanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(913, 0);
  const auto queryTypeSemanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&queryTypeSemanticProgram);
  hirCallTargets.refresh(queryTypeSemanticProgram);
  resolveDefinitionCalls = 0;
  inferCalled = false;
  emitCalled = false;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            okExpr,
            {},
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              inferCalled = true;
              return ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string{};
            },
            [&](const primec::ir_lowerer::HirExprView &valueExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++resolveDefinitionCalls;
              CHECK(valueExpr.semanticNodeId == 913);
              return &staleCallee;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &valueExpr,
                const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              CHECK(valueExpr.semanticNodeId == 913);
              return true;
            },
            []() { return 17; },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalled);
  CHECK_FALSE(inferCalled);
  CHECK(resolveDefinitionCalls == 1);

  primec::SemanticProgram missingSemanticProgram;
  const auto missingSemanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  resolveDefinitionCalls = 0;
  inferCalled = false;
  emitCalled = false;
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitResultOkCall(
            okExpr,
            {},
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              inferCalled = true;
              return ValueKind::Int32;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return std::string{};
            },
            [&](const primec::ir_lowerer::HirExprView &valueExpr)
                -> primec::ir_lowerer::HirDefinitionPtr {
              ++resolveDefinitionCalls;
              CHECK(valueExpr.semanticNodeId == 913);
              return &staleCallee;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              emitCalled = true;
              return true;
            },
            []() { return 17; },
            [](const std::string &, primec::ir_lowerer::StructSlotLayoutInfo &) { return false; },
            [&](primec::IrOpcode, uint64_t) {},
            error) == EmitResult::Error);
  CHECK(error == "missing semantic-product Result.ok payload metadata: lookup");
  CHECK_FALSE(emitCalled);
  CHECK_FALSE(inferCalled);
  CHECK(resolveDefinitionCalls == 0);
}

TEST_CASE("ir lowerer result helpers resolve Result.map struct payload metadata") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo localResult;
  localResult.isResult = true;
  localResult.resultHasValue = true;
  localResult.resultValueStructType = "/pkg/Label";
  localResult.resultErrorType = "FileError";
  locals.emplace("source", localResult);

  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr sourceExpr;
  sourceExpr.setKind(primec::Expr::Kind::Name);
  sourceExpr.setName("source");

  primec::Expr paramExpr;
  paramExpr.setKind(primec::Expr::Kind::Name);
  paramExpr.setName("value");

  primec::Expr lambdaExpr;
  lambdaExpr.isLambda = true;
  lambdaExpr.mutableArgs().push_back(paramExpr);
  lambdaExpr.mutableBodyArguments().push_back(paramExpr);

  primec::Expr mapExpr;
  mapExpr.setKind(primec::Expr::Kind::Call);
  mapExpr.isMethodCall = true;
  mapExpr.setName("map");
  mapExpr.mutableArgs() = {resultName, sourceExpr, lambdaExpr};

  auto resolveMethodCall = primec::validation_test_support::noMethodDefinition;

  auto resolveDefinitionCall = primec::validation_test_support::noDefinitionCall;

  auto lookupReturnInfo = primec::validation_test_support::noReturnInfo;
  auto inferExprKind = [](const primec::ir_lowerer::HirExprView &,
                          const primec::ir_lowerer::LocalMap &) {
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      mapExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueStructType == "/pkg/Label");
}

TEST_CASE("ir lowerer result metadata resolves Result.ok payload query type ids") {
  primec::Expr resultName;
  resultName.setKind(primec::Expr::Kind::Name);
  resultName.setName("Result");

  primec::Expr payloadExpr;
  payloadExpr.setKind(primec::Expr::Kind::Call);
  payloadExpr.setName("plus");
  payloadExpr.semanticNodeId = 971;

  primec::Expr okExpr;
  okExpr.setKind(primec::Expr::Kind::Call);
  okExpr.isMethodCall = true;
  okExpr.setName("ok");
  okExpr.mutableArgs() = {resultName, payloadExpr};

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "plus",
      .queryTypeText = "",
      .bindingTypeText = "",
      .receiverBindingTypeText = "",
      .hasResultType = false,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "",
      .sourceLine = 4,
      .sourceColumn = 9,
      .semanticNodeId = 971,
      .resolvedPathId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "/plus"),
      .queryTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
      .bindingTypeTextId = primec::InvalidSymbolId,
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(971, 0);
  const auto semanticIndex =
      primec::ir_lowerer::buildSemanticProductIndex(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  bool inferCalled = false;
  bool resolveDefinitionCalled = false;
  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    resolveDefinitionCalled = true;
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  auto inferExprKind = [&](const primec::ir_lowerer::HirExprView &,
                           const primec::ir_lowerer::LocalMap &) {
    inferCalled = true;
    return primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  };

  primec::ir_lowerer::ResultExprInfo out;
  const HirCallTargetsScope hirScope61(semanticProgram);
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      okExpr, {}, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.valueCollectionKind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(out.valueStructType.empty());
  CHECK_FALSE(inferCalled);
  CHECK_FALSE(resolveDefinitionCalled);
}

TEST_SUITE_END();
