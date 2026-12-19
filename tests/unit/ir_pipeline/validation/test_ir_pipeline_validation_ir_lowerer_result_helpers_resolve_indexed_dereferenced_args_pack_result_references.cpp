#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer result helpers resolve indexed dereferenced args-pack Result references") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo resultPack;
  resultPack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  resultPack.isArgsPack = true;
  resultPack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  resultPack.isResult = true;
  resultPack.resultHasValue = true;
  resultPack.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  resultPack.resultErrorType = "ParseError";
  locals.emplace("values", resultPack);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesName, indexExpr};

  primec::Expr dereferenceExpr;
  dereferenceExpr.setKind(primec::Expr::Kind::Call);
  dereferenceExpr.setName("dereference");
  dereferenceExpr.mutableArgs() = {accessExpr};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      dereferenceExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "ParseError");
}

TEST_CASE("ir lowerer result helpers resolve indexed dereferenced args-pack Result pointers") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo resultPack;
  resultPack.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  resultPack.isArgsPack = true;
  resultPack.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  resultPack.isResult = true;
  resultPack.resultHasValue = true;
  resultPack.resultValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  resultPack.resultErrorType = "ParseError";
  locals.emplace("values", resultPack);

  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.setLiteralValue(0);
  primec::Expr accessExpr;
  accessExpr.setKind(primec::Expr::Kind::Call);
  accessExpr.setName("at");
  accessExpr.mutableArgs() = {valuesName, indexExpr};

  primec::Expr dereferenceExpr;
  dereferenceExpr.setKind(primec::Expr::Kind::Call);
  dereferenceExpr.setName("dereference");
  dereferenceExpr.mutableArgs() = {accessExpr};

  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      dereferenceExpr, locals, resolveMethodCall, resolveDefinitionCall, lookupReturnInfo, inferExprKind, out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(out.errorType == "ParseError");
}

TEST_CASE("ir lowerer result helpers resolve direct File constructor Results") {
  auto resolveMethodCall =
      [](const primec::ir_lowerer::HirExprView &,
         const primec::ir_lowerer::LocalMap &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto resolveDefinitionCall =
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
    return nullptr;
  };
  auto lookupReturnInfo = [](const std::string &, primec::ir_lowerer::ReturnInfo &) {
    return false;
  };
  const primec::ir_lowerer::ExprLocalsValueKindFn inferExprKind = {};

  primec::Expr fileCtorExpr;
  fileCtorExpr.setKind(primec::Expr::Kind::Call);
  fileCtorExpr.setName("File");

  primec::ir_lowerer::ResultExprInfo out;
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      fileCtorExpr,
      {},
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.errorType == "FileError");

  primec::Expr scopedFileCtorExpr = fileCtorExpr;
  scopedFileCtorExpr.setNamespacePrefix("/std/file");

  out = primec::ir_lowerer::ResultExprInfo{};
  CHECK(primec::ir_lowerer::resolveResultExprInfoFromLocals(
      scopedFileCtorExpr,
      {},
      resolveMethodCall,
      resolveDefinitionCall,
      lookupReturnInfo,
      inferExprKind,
      out));
  CHECK(out.isResult);
  CHECK(out.hasValue);
  CHECK(out.valueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(out.valueIsFileHandle);
  CHECK(out.errorType == "FileError");
}

TEST_CASE("ir lowerer result helpers resolve Result.why call info") {
  primec::Expr resultWhyExpr;
  resultWhyExpr.setKind(primec::Expr::Kind::Call);
  resultWhyExpr.isMethodCall = true;
  resultWhyExpr.setName("why");
  resultWhyExpr.mutableArgs().resize(2);
  resultWhyExpr.mutableArgs()[0].setKind(primec::Expr::Kind::Name);
  resultWhyExpr.mutableArgs()[0].setName("Result");
  resultWhyExpr.mutableArgs()[1].setKind(primec::Expr::Kind::Name);
  resultWhyExpr.mutableArgs()[1].setName("res");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::ResolveResultExprInfoWithLocalsFn resolveResultExprInfo =
      [](const primec::ir_lowerer::HirExprView &valueExpr,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::ResultExprInfo &resultInfoOut) {
        if (valueExpr.kind() == primec::Expr::Kind::Name && valueExpr.name() == "res") {
          resultInfoOut = primec::ir_lowerer::ResultExprInfo{};
          resultInfoOut.isResult = true;
          resultInfoOut.hasValue = true;
          resultInfoOut.errorType = "AnyError";
          return true;
        }
        return false;
      };

  primec::ir_lowerer::ResultExprInfo resultInfo;
  std::string error;
  CHECK(primec::ir_lowerer::resolveResultWhyCallInfo(
      resultWhyExpr, locals, resolveResultExprInfo, resultInfo, error));
  CHECK(resultInfo.isResult);
  CHECK(resultInfo.hasValue);
  CHECK(resultInfo.errorType == "AnyError");

  resultWhyExpr.mutableArgs().resize(1);
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultWhyCallInfo(
      resultWhyExpr, locals, resolveResultExprInfo, resultInfo, error));
  CHECK(error == "Result.why requires exactly one argument");

  resultWhyExpr.mutableArgs().resize(2);
  resultWhyExpr.mutableArgs()[1].setName("plainValue");
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultWhyCallInfo(
      resultWhyExpr, locals, resolveResultExprInfo, resultInfo, error));
  CHECK(error == "Result.why requires Result argument");
}

TEST_CASE("ir lowerer result helpers resolve Result.error call info") {
  primec::Expr resultErrorExpr;
  resultErrorExpr.setKind(primec::Expr::Kind::Call);
  resultErrorExpr.isMethodCall = true;
  resultErrorExpr.setName("error");
  resultErrorExpr.mutableArgs().resize(2);
  resultErrorExpr.mutableArgs()[0].setKind(primec::Expr::Kind::Name);
  resultErrorExpr.mutableArgs()[0].setName("Result");
  resultErrorExpr.mutableArgs()[1].setKind(primec::Expr::Kind::Name);
  resultErrorExpr.mutableArgs()[1].setName("status");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::ResolveResultExprInfoWithLocalsFn resolveResultExprInfo =
      [](const primec::ir_lowerer::HirExprView &valueExpr,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::ResultExprInfo &resultInfoOut) {
        if (valueExpr.kind() == primec::Expr::Kind::Name && valueExpr.name() == "status") {
          resultInfoOut = primec::ir_lowerer::ResultExprInfo{};
          resultInfoOut.isResult = true;
          resultInfoOut.hasValue = false;
          resultInfoOut.errorType = "ParseError";
          return true;
        }
        return false;
      };

  primec::ir_lowerer::ResultExprInfo resultInfo;
  std::string error;
  CHECK(primec::ir_lowerer::resolveResultErrorCallInfo(
      resultErrorExpr, locals, resolveResultExprInfo, resultInfo, error));
  CHECK(resultInfo.isResult);
  CHECK_FALSE(resultInfo.hasValue);
  CHECK(resultInfo.errorType == "ParseError");

  resultErrorExpr.mutableArgs().resize(1);
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultErrorCallInfo(
      resultErrorExpr, locals, resolveResultExprInfo, resultInfo, error));
  CHECK(error == "Result.error requires exactly one argument");

  resultErrorExpr.mutableArgs().resize(2);
  resultErrorExpr.mutableArgs()[1].setName("plainValue");
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveResultErrorCallInfo(
      resultErrorExpr, locals, resolveResultExprInfo, resultInfo, error));
  CHECK(error == "Result.error requires Result argument");
}

TEST_CASE("ir lowerer result helpers classify Result.why error kinds") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  CHECK(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::Int32));
  CHECK(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::Int64));
  CHECK(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::UInt64));
  CHECK(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::Bool));
  CHECK_FALSE(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::Float32));
  CHECK_FALSE(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::String));
  CHECK_FALSE(primec::ir_lowerer::isSupportedResultWhyErrorKind(ValueKind::Unknown));
}

TEST_CASE("ir lowerer result helpers normalize Result.why type names") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("FileError", ValueKind::Int32) == "FileError");
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("/std/file/FileError", ValueKind::Int32) == "FileError");
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("Other", ValueKind::Int32) == "i32");
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("Other", ValueKind::Int64) == "i64");
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("Other", ValueKind::UInt64) == "u64");
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("Other", ValueKind::Bool) == "bool");
  CHECK(primec::ir_lowerer::normalizeResultWhyErrorName("CustomError", ValueKind::Float64) == "CustomError");
}

TEST_CASE("ir lowerer result helpers emit Result.why local expressions") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::ir_lowerer::LocalMap locals;
  const primec::Expr errorExpr = primec::ir_lowerer::makeResultWhyErrorValueExpr(
      7, ValueKind::Int64, "/pkg", 3, locals);
  CHECK(errorExpr.kind() == primec::Expr::Kind::Name);
  CHECK(errorExpr.name() == "__result_why_err_3");
  CHECK(errorExpr.namespacePrefix() == "/pkg");
  auto errorIt = locals.find("__result_why_err_3");
  REQUIRE(errorIt != locals.end());
  CHECK(errorIt->second.index == 7);
  CHECK(errorIt->second.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(errorIt->second.valueKind == ValueKind::Int64);

  std::vector<primec::IrInstruction> instructions;
  int internCalls = 0;
  CHECK(primec::ir_lowerer::emitResultWhyEmptyString(
      [&](const std::string &value) {
        ++internCalls;
        CHECK(value.empty());
        return 11;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); }));
  CHECK(internCalls == 1);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::ir_lowerer::stringLiteralPushOp(primec::IrOpcode::PushI64));
  CHECK(instructions[0].imm == 11);

  int allocCalls = 0;
  const primec::Expr boolExpr = primec::ir_lowerer::makeResultWhyBoolErrorExpr(
      9,
      "/pkg",
      4,
      locals,
      [&]() {
        ++allocCalls;
        return 42;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); });
  CHECK(boolExpr.kind() == primec::Expr::Kind::Name);
  CHECK(boolExpr.name() == "__result_why_bool_4");
  CHECK(boolExpr.namespacePrefix() == "/pkg");
  CHECK(allocCalls == 1);
  auto boolIt = locals.find("__result_why_bool_4");
  REQUIRE(boolIt != locals.end());
  CHECK(boolIt->second.index == 42);
  CHECK(boolIt->second.kind == primec::ir_lowerer::LocalInfo::Kind::Value);
  CHECK(boolIt->second.valueKind == ValueKind::Bool);

  REQUIRE(instructions.size() == 7);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 9);
  CHECK(instructions[2].op == primec::IrOpcode::PushI64);
  CHECK(instructions[2].imm == 0);
  CHECK(instructions[3].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[3].imm == 0);
  CHECK(instructions[4].op == primec::IrOpcode::PushI64);
  CHECK(instructions[4].imm == 0);
  CHECK(instructions[5].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[5].imm == 0);
  CHECK(instructions[6].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[6].imm == 42);
}

TEST_CASE("ir lowerer result helpers emit Result.why error-local extraction") {
  std::vector<primec::IrInstruction> instructions;
  primec::ir_lowerer::ResultExprInfo statusInfo;

  primec::ir_lowerer::emitResultWhyErrorLocalFromResult(
      5,
      statusInfo,
      8,
      []() { return -1; },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); });
  REQUIRE(instructions.size() == 2);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 5);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 8);

  instructions.clear();
  primec::ir_lowerer::ResultExprInfo valueInfo;
  valueInfo.hasValue = true;
  valueInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  primec::ir_lowerer::emitResultWhyErrorLocalFromResult(
      6,
      valueInfo,
      9,
      []() { return -1; },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); });
  REQUIRE(instructions.size() == 4);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 6);
  CHECK(instructions[1].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].imm == 4294967296ull);
  CHECK(instructions[2].op == primec::IrOpcode::DivI64);
  CHECK(instructions[2].imm == 0);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 9);

  instructions.clear();
  int allocCounter = 0;
  primec::ir_lowerer::ResultExprInfo bufferInfo;
  bufferInfo.hasValue = true;
  bufferInfo.valueCollectionKind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  primec::ir_lowerer::emitResultWhyErrorLocalFromResult(
      7,
      bufferInfo,
      12,
      [&]() { return ++allocCounter; },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); });
  REQUIRE(allocCounter == 3);
  REQUIRE(instructions.size() == 18);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 7);
  CHECK(instructions[1].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].imm == 4294967296ull);
  CHECK(instructions[2].op == primec::IrOpcode::DivI64);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 1);
  CHECK(instructions[9].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[9].imm == 2);
  CHECK(instructions[12].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[13].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[13].imm == 3);
  CHECK(instructions[14].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[14].imm == 1);
  CHECK(instructions[15].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[15].imm == 3);
  CHECK(instructions[16].op == primec::IrOpcode::MulI64);
  CHECK(instructions[17].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[17].imm == 12);
}

TEST_CASE("ir lowerer result helpers emit Result.why value-local setup") {
  primec::Expr valueExpr;
  valueExpr.setKind(primec::Expr::Kind::Name);
  valueExpr.setName("res");
  primec::ir_lowerer::LocalMap locals;

  std::vector<primec::IrInstruction> instructions;
  int allocCounter = 0;
  int32_t errorLocal = -1;
  bool emitCalled = false;
  primec::ir_lowerer::ResultExprInfo valueInfo;
  valueInfo.hasValue = true;
  valueInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  CHECK(primec::ir_lowerer::emitResultWhyLocalsFromValueExpr(
      valueExpr,
      locals,
      valueInfo,
      [&](const primec::ir_lowerer::HirExprView &emittedExpr,
          const primec::ir_lowerer::LocalMap &emittedLocals) {
        emitCalled = true;
        CHECK(emittedExpr.name() == "res");
        CHECK(emittedLocals.empty());
        return true;
      },
      [&]() {
        ++allocCounter;
        return allocCounter == 1 ? 13 : 17;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      errorLocal));
  CHECK(emitCalled);
  CHECK(errorLocal == 17);
  REQUIRE(instructions.size() == 5);
  CHECK(instructions[0].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[0].imm == 13);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 13);
  CHECK(instructions[2].op == primec::IrOpcode::PushI64);
  CHECK(instructions[2].imm == 4294967296ull);
  CHECK(instructions[3].op == primec::IrOpcode::DivI64);
  CHECK(instructions[3].imm == 0);
  CHECK(instructions[4].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[4].imm == 17);

  instructions.clear();
  allocCounter = 0;
  errorLocal = -1;
  primec::ir_lowerer::ResultExprInfo statusInfo;
  CHECK(primec::ir_lowerer::emitResultWhyLocalsFromValueExpr(
      valueExpr,
      locals,
      statusInfo,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [&]() {
        ++allocCounter;
        return allocCounter == 1 ? 20 : 21;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      errorLocal));
  CHECK(errorLocal == 21);
  REQUIRE(instructions.size() == 3);
  CHECK(instructions[0].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[0].imm == 20);
  CHECK(instructions[1].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].imm == 20);
  CHECK(instructions[2].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[2].imm == 21);

  instructions.clear();
  allocCounter = 0;
  errorLocal = -1;
  CHECK_FALSE(primec::ir_lowerer::emitResultWhyLocalsFromValueExpr(
      valueExpr,
      locals,
      valueInfo,
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return false;
      },
      [&]() {
        ++allocCounter;
        return 99;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      errorLocal));
  CHECK(allocCounter == 0);
  CHECK(errorLocal == -1);
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer result helpers try emit Result.error method calls") {
  using EmitResult = primec::ir_lowerer::ResultErrorMethodCallEmitResult;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("error");
  expr.mutableArgs().resize(2);
  expr.mutableArgs()[0].setKind(primec::Expr::Kind::Name);
  expr.mutableArgs()[0].setName("Result");
  expr.mutableArgs()[1].setKind(primec::Expr::Kind::Name);
  expr.mutableArgs()[1].setName("status");

  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::ResolveResultExprInfoWithLocalsFn resolveResultExprInfo =
      [](const primec::ir_lowerer::HirExprView &valueExpr,
         const primec::ir_lowerer::LocalMap &,
         primec::ir_lowerer::ResultExprInfo &resultInfoOut) {
        if (valueExpr.kind() == primec::Expr::Kind::Name && valueExpr.name() == "status") {
          resultInfoOut = primec::ir_lowerer::ResultExprInfo{};
          resultInfoOut.isResult = true;
          resultInfoOut.hasValue = false;
          resultInfoOut.errorType = "ParseError";
          return true;
        }
        return false;
      };

  std::vector<primec::IrInstruction> instructions;
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  int allocCounter = 0;
  int emitCalls = 0;
  std::string error;
  const EmitResult emitted = primec::ir_lowerer::tryEmitResultErrorCall(
      expr,
      locals,
      defMap,
      resolveResultExprInfo,
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
        return nullptr;
      },
      [&](const primec::ir_lowerer::HirExprView &valueExpr,
          const primec::ir_lowerer::LocalMap &valueLocals) {
        ++emitCalls;
        CHECK(valueExpr.kind() == primec::Expr::Kind::Name);
        CHECK(valueExpr.name() == "status");
        CHECK(valueLocals.empty());
        instructions.push_back({primec::IrOpcode::LoadLocal, 7});
        return true;
      },
      [&]() {
        ++allocCounter;
        return allocCounter == 1 ? 13 : 17;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);
  CHECK(emitted == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(emitCalls == 1);
  CHECK(allocCounter == 2);
  REQUIRE(instructions.size() == 9);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 7);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 13);
  CHECK(instructions[2].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[2].imm == 13);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 17);
  CHECK(instructions[4].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[4].imm == 17);
  CHECK(instructions[5].op == primec::IrOpcode::PushI64);
  CHECK(instructions[5].imm == 0);
  CHECK(instructions[6].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[6].imm == 0);
  CHECK(instructions[7].op == primec::IrOpcode::PushI64);
  CHECK(instructions[7].imm == 0);
  CHECK(instructions[8].op == primec::IrOpcode::CmpEqI64);
  CHECK(instructions[8].imm == 0);

  instructions.clear();
  allocCounter = 0;
  emitCalls = 0;
  error.clear();
  expr.mutableArgs().resize(1);
  const EmitResult badCall = primec::ir_lowerer::tryEmitResultErrorCall(
      expr,
      locals,
      defMap,
      resolveResultExprInfo,
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
        return nullptr;
      },
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      [&]() { return 0; },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);
  CHECK(badCall == EmitResult::Error);
  CHECK(error == "Result.error requires exactly one argument");
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer Result.error direct calls prefer semantic-product query facts") {
  using EmitResult = primec::ir_lowerer::ResultErrorMethodCallEmitResult;

  primec::Expr resultType;
  resultType.setKind(primec::Expr::Kind::Name);
  resultType.setName("Result");

  primec::Expr callExpr;
  callExpr.setKind(primec::Expr::Kind::Call);
  callExpr.setName("loadStatus");
  callExpr.semanticNodeId = 91;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.isMethodCall = true;
  expr.setName("error");
  expr.mutableArgs() = {resultType, callExpr};

  primec::Definition stdlibResultDef;
  stdlibResultDef.fullPath = "/std/result/Result";
  const std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap{
      {"/std/result/Result", &stdlibResultDef},
  };

  const auto resolveResultExprInfo = [](const primec::ir_lowerer::HirExprView &valueExpr,
                                        const primec::ir_lowerer::LocalMap &,
                                        primec::ir_lowerer::ResultExprInfo &resultInfoOut) {
    if (valueExpr.kind() != primec::Expr::Kind::Call || valueExpr.name() != "loadStatus") {
      return false;
    }
    resultInfoOut = primec::ir_lowerer::ResultExprInfo{};
    resultInfoOut.isResult = true;
    resultInfoOut.hasValue = false;
    resultInfoOut.errorType = "ParseError";
    return true;
  };

  primec::SemanticProgram semanticProgram;
  semanticProgram.queryFacts.push_back(primec::SemanticProgramQueryFact{
      .scopePath = "/main",
      .callName = "loadStatus",
      .queryTypeText = "Result<ParseError>",
      .bindingTypeText = "Result<ParseError>",
      .receiverBindingTypeText = "",
      .hasResultType = true,
      .resultTypeHasValue = false,
      .resultValueType = "",
      .resultErrorType = "ParseError",
      .sourceLine = 4,
      .sourceColumn = 9,
      .semanticNodeId = 91,
  });
  semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr.insert_or_assign(91, 0);
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  HirCallTargetsScope hirCallTargets(semanticProgram);

  std::vector<primec::IrInstruction> instructions;
  int resolverCalls = 0;
  int emitCalls = 0;
  int allocCounter = 0;
  std::string error;

  const EmitResult emitted = primec::ir_lowerer::tryEmitResultErrorCall(
      expr,
      {},
      defMap,
      resolveResultExprInfo,
      [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
        ++resolverCalls;
        return nullptr;
      },
      [&](const primec::ir_lowerer::HirExprView &valueExpr, const primec::ir_lowerer::LocalMap &) {
        ++emitCalls;
        CHECK(valueExpr.semanticNodeId == 91);
        instructions.push_back({primec::IrOpcode::LoadLocal, 5});
        return true;
      },
      [&]() {
        ++allocCounter;
        return 17;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);
  CHECK(emitted == EmitResult::Emitted);
  CHECK(error.empty());
  CHECK(resolverCalls == 0);
  CHECK(emitCalls == 1);
  CHECK(allocCounter == 1);
  REQUIRE(instructions.size() == 8);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 17);
  CHECK(instructions[2].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[2].imm == 17);
  CHECK(instructions[3].op == primec::IrOpcode::PushI64);
  CHECK(instructions[3].imm == primec::IrSlotBytes);
  CHECK(instructions[4].op == primec::IrOpcode::AddI64);
  CHECK(instructions[5].op == primec::IrOpcode::LoadIndirect);
  CHECK(instructions[6].op == primec::IrOpcode::PushI32);
  CHECK(instructions[6].imm == 1);
  CHECK(instructions[7].op == primec::IrOpcode::CmpEqI32);

  primec::SemanticProgram staleSemanticProgram = semanticProgram;
  staleSemanticProgram.queryFacts.front().resultErrorType = "OtherError";
  const auto staleSemanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&staleSemanticProgram);
  hirCallTargets.refresh(staleSemanticProgram);
  instructions.clear();
  resolverCalls = 0;
  emitCalls = 0;
  allocCounter = 0;
  error.clear();
  const EmitResult staleResult = primec::ir_lowerer::tryEmitResultErrorCall(
      expr,
      {},
      defMap,
      resolveResultExprInfo,
      [&](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
        ++resolverCalls;
        return nullptr;
      },
      [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        ++emitCalls;
        return true;
      },
      [&]() {
        ++allocCounter;
        return 0;
      },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      error);
  CHECK(staleResult == EmitResult::Error);
  CHECK(error == "stale semantic-product Result.error source query metadata: loadStatus");
  CHECK(resolverCalls == 0);
  CHECK(emitCalls == 0);
  CHECK(allocCounter == 0);
  CHECK(instructions.empty());

  primec::SemanticProgram missingSemanticProgram;
  const auto missingSemanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&missingSemanticProgram);
  hirCallTargets.refresh(missingSemanticProgram);
  error.clear();
  const EmitResult missingResult = primec::ir_lowerer::tryEmitResultErrorCall(
      expr,
      {},
      defMap,
      resolveResultExprInfo,
      [](const primec::ir_lowerer::HirExprView &) -> primec::ir_lowerer::HirDefinitionPtr {
        return nullptr;
      },
      [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
        return true;
      },
      []() { return 0; },
      [](primec::IrOpcode, uint64_t) {},
      error);
  CHECK(missingResult == EmitResult::Error);
  CHECK(error == "missing semantic-product Result.error source query fact: loadStatus");
}


TEST_SUITE_END();
