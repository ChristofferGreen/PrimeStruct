#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer flow helpers resolve buffer load info") {
  using ValueKind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr bufferLoadExpr;
  bufferLoadExpr.setKind(primec::Expr::Kind::Call);
  bufferLoadExpr.setName("buffer_load");

  primec::Expr bufferNameExpr;
  bufferNameExpr.setKind(primec::Expr::Kind::Name);
  bufferNameExpr.setName("buf");
  bufferLoadExpr.mutableArgs().push_back(bufferNameExpr);

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  bufferLoadExpr.mutableArgs().push_back(indexExpr);

  primec::ir_lowerer::BufferLoadInfo info;
  std::string error;
  CHECK(primec::ir_lowerer::resolveBufferLoadInfo(
      bufferLoadExpr,
      [](const primec::ir_lowerer::HirExprView &candidate) -> std::optional<ValueKind> {
        if (candidate.kind() == primec::Expr::Kind::Name && candidate.name() == "buf") {
          return ValueKind::Int64;
        }
        return std::nullopt;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Int32; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.elemKind == ValueKind::Int64);
  CHECK(info.indexKind == ValueKind::Int32);

  primec::Expr inlineBufferExpr = bufferLoadExpr;
  inlineBufferExpr.mutableArgs().front().setKind(primec::Expr::Kind::Call);
  inlineBufferExpr.mutableArgs().front().setName("buffer");
  inlineBufferExpr.mutableArgs().front().mutableTemplateArgs() = {"f32"};
  CHECK(primec::ir_lowerer::resolveBufferLoadInfo(
      inlineBufferExpr,
      [](const primec::ir_lowerer::HirExprView &) -> std::optional<ValueKind> {
        return std::nullopt;
      },
      [](const std::string &typeName) {
        if (typeName == "f32") {
          return ValueKind::Float32;
        }
        return ValueKind::Unknown;
      },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::UInt64; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.elemKind == ValueKind::Float32);
  CHECK(info.indexKind == ValueKind::UInt64);

  primec::Expr wrongArityExpr = bufferLoadExpr;
  wrongArityExpr.mutableArgs().pop_back();
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveBufferLoadInfo(
      wrongArityExpr,
      [](const primec::ir_lowerer::HirExprView &) -> std::optional<ValueKind> {
        return std::nullopt;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Int32; },
      info,
      error));
  CHECK(error == "buffer_load requires buffer and index");

  primec::Expr unknownBufferExpr = bufferLoadExpr;
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveBufferLoadInfo(
      unknownBufferExpr,
      [](const primec::ir_lowerer::HirExprView &) -> std::optional<ValueKind> {
        return std::nullopt;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Int32; },
      info,
      error));
  CHECK(error == "buffer_load requires numeric/bool buffer");

  primec::Expr packedBuffersName;
  packedBuffersName.setKind(primec::Expr::Kind::Name);
  packedBuffersName.setName("buffers");
  primec::Expr packedBufferIndex;
  packedBufferIndex.setKind(primec::Expr::Kind::Literal);
  packedBufferIndex.intWidth = 32;
  packedBufferIndex.setLiteralValue(0);
  primec::Expr packedBufferAccess;
  packedBufferAccess.setKind(primec::Expr::Kind::Call);
  packedBufferAccess.setName("at");
  packedBufferAccess.mutableArgs() = {packedBuffersName, packedBufferIndex};
  primec::Expr indexedArgsPackExpr = bufferLoadExpr;
  indexedArgsPackExpr.mutableArgs().front() = packedBufferAccess;
  error.clear();
  CHECK(primec::ir_lowerer::resolveBufferLoadInfo(
      indexedArgsPackExpr,
      [](const primec::ir_lowerer::HirExprView &candidate) -> std::optional<ValueKind> {
        if (candidate.kind() == primec::Expr::Kind::Call && candidate.name() == "at" &&
            candidate.args().size() == 2 &&
            candidate.args().front().kind() == primec::Expr::Kind::Name &&
            candidate.args().front().name() == "buffers") {
          return ValueKind::Int32;
        }
        return std::nullopt;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Int32; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.elemKind == ValueKind::Int32);
  CHECK(info.indexKind == ValueKind::Int32);

  primec::Expr borrowedBuffersName;
  borrowedBuffersName.setKind(primec::Expr::Kind::Name);
  borrowedBuffersName.setName("borrowedBuffers");
  primec::Expr borrowedBufferIndex;
  borrowedBufferIndex.setKind(primec::Expr::Kind::Literal);
  borrowedBufferIndex.intWidth = 32;
  borrowedBufferIndex.setLiteralValue(0);
  primec::Expr borrowedBufferAccess;
  borrowedBufferAccess.setKind(primec::Expr::Kind::Call);
  borrowedBufferAccess.setName("at");
  borrowedBufferAccess.mutableArgs() = {borrowedBuffersName, borrowedBufferIndex};
  primec::Expr borrowedBufferDeref;
  borrowedBufferDeref.setKind(primec::Expr::Kind::Call);
  borrowedBufferDeref.setName("dereference");
  borrowedBufferDeref.mutableArgs() = {borrowedBufferAccess};
  primec::Expr borrowedArgsPackExpr = bufferLoadExpr;
  borrowedArgsPackExpr.mutableArgs().front() = borrowedBufferDeref;
  error.clear();
  CHECK(primec::ir_lowerer::resolveBufferLoadInfo(
      borrowedArgsPackExpr,
      [](const primec::ir_lowerer::HirExprView &candidate) -> std::optional<ValueKind> {
        if (candidate.kind() == primec::Expr::Kind::Call && candidate.name() == "dereference" &&
            candidate.args().size() == 1 &&
            candidate.args().front().kind() == primec::Expr::Kind::Call &&
            candidate.args().front().name() == "at" &&
            candidate.args().front().args().size() == 2 &&
            candidate.args().front().args().front().kind() == primec::Expr::Kind::Name &&
            candidate.args().front().args().front().name() == "borrowedBuffers") {
          return ValueKind::Float32;
        }
        return std::nullopt;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Int32; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.elemKind == ValueKind::Float32);
  CHECK(info.indexKind == ValueKind::Int32);

  primec::Expr pointerBuffersName;
  pointerBuffersName.setKind(primec::Expr::Kind::Name);
  pointerBuffersName.setName("pointerBuffers");
  primec::Expr pointerBufferIndex;
  pointerBufferIndex.setKind(primec::Expr::Kind::Literal);
  pointerBufferIndex.intWidth = 32;
  pointerBufferIndex.setLiteralValue(0);
  primec::Expr pointerBufferAccess;
  pointerBufferAccess.setKind(primec::Expr::Kind::Call);
  pointerBufferAccess.setName("at");
  pointerBufferAccess.mutableArgs() = {pointerBuffersName, pointerBufferIndex};
  primec::Expr pointerBufferDeref;
  pointerBufferDeref.setKind(primec::Expr::Kind::Call);
  pointerBufferDeref.setName("dereference");
  pointerBufferDeref.mutableArgs() = {pointerBufferAccess};
  primec::Expr pointerArgsPackExpr = bufferLoadExpr;
  pointerArgsPackExpr.mutableArgs().front() = pointerBufferDeref;
  error.clear();
  CHECK(primec::ir_lowerer::resolveBufferLoadInfo(
      pointerArgsPackExpr,
      [](const primec::ir_lowerer::HirExprView &candidate) -> std::optional<ValueKind> {
        if (candidate.kind() == primec::Expr::Kind::Call && candidate.name() == "dereference" &&
            candidate.args().size() == 1 &&
            candidate.args().front().kind() == primec::Expr::Kind::Call &&
            candidate.args().front().name() == "at" &&
            candidate.args().front().args().size() == 2 &&
            candidate.args().front().args().front().kind() == primec::Expr::Kind::Name &&
            candidate.args().front().args().front().name() == "pointerBuffers") {
          return ValueKind::UInt64;
        }
        return std::nullopt;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Int32; },
      info,
      error));
  CHECK(error.empty());
  CHECK(info.elemKind == ValueKind::UInt64);
  CHECK(info.indexKind == ValueKind::Int32);

  error.clear();
  CHECK_FALSE(primec::ir_lowerer::resolveBufferLoadInfo(
      bufferLoadExpr,
      [](const primec::ir_lowerer::HirExprView &) -> std::optional<ValueKind> {
        return ValueKind::Int32;
      },
      [](const std::string &) { return ValueKind::Unknown; },
      [](const primec::ir_lowerer::HirExprView &) { return ValueKind::Float32; },
      info,
      error));
  CHECK(error == "buffer_load requires integer index");
}

TEST_CASE("ir lowerer flow helpers emit buffer load calls") {
  primec::Expr bufferLoadExpr;
  bufferLoadExpr.setKind(primec::Expr::Kind::Call);
  bufferLoadExpr.setName("buffer_load");

  primec::Expr targetExpr;
  targetExpr.setKind(primec::Expr::Kind::Name);
  targetExpr.setName("buf");
  bufferLoadExpr.mutableArgs().push_back(targetExpr);

  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(2);
  bufferLoadExpr.mutableArgs().push_back(indexExpr);

  std::vector<primec::IrInstruction> instructions;
  int emitStep = 0;
  int nextLocal = 40;
  CHECK(primec::ir_lowerer::emitBufferLoadCall(
      bufferLoadExpr,
      primec::ir_lowerer::LocalInfo::ValueKind::Int32,
      [&](const primec::ir_lowerer::HirExprView &) {
        if (emitStep == 0) {
          instructions.push_back({primec::IrOpcode::PushI64, 123});
        } else {
          instructions.push_back({primec::IrOpcode::PushI32, 7});
        }
        ++emitStep;
        return true;
      },
      [&]() { return nextLocal++; },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); }));
  REQUIRE(instructions.size() == 12);
  CHECK(instructions[0].op == primec::IrOpcode::PushI64);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 40);
  CHECK(instructions[2].op == primec::IrOpcode::PushI32);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 41);
  CHECK(instructions[4].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[5].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[6].op == primec::IrOpcode::PushI32);
  CHECK(instructions[7].op == primec::IrOpcode::AddI32);
  CHECK(instructions[8].op == primec::IrOpcode::PushI32);
  CHECK(instructions[9].op == primec::IrOpcode::MulI32);
  CHECK(instructions[10].op == primec::IrOpcode::AddI64);
  CHECK(instructions[11].op == primec::IrOpcode::LoadIndirect);

  instructions.clear();
  emitStep = 0;
  nextLocal = 10;
  CHECK_FALSE(primec::ir_lowerer::emitBufferLoadCall(
      bufferLoadExpr,
      primec::ir_lowerer::LocalInfo::ValueKind::Int32,
      [&](const primec::ir_lowerer::HirExprView &) {
        ++emitStep;
        return false;
      },
      [&]() { return nextLocal++; },
      [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); }));
  CHECK(emitStep == 1);
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer flow helpers emit buffer builtin calls") {
  using Result = primec::ir_lowerer::BufferBuiltinCallEmitResult;
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::Expr expr;
  expr.setKind(primec::Expr::Kind::Call);
  expr.setName("upload");

  std::vector<primec::IrInstruction> instructions;
  primec::ir_lowerer::LocalMap locals;
  std::string error = "stale";

  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &) { return Kind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [](int32_t) { return 0; },
            []() { return 0; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::NotMatched);
  CHECK(error == "stale");
  CHECK(instructions.empty());

  instructions.clear();
  error.clear();
  expr.setName("buffer");
  expr.mutableTemplateArgs() = {"i32"};
  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Literal);
  countExpr.intWidth = 32;
  countExpr.setLiteralValue(2);
  expr.mutableArgs() = {countExpr};
  int32_t nextLocal = 20;
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &typeName) {
              if (typeName == "i32") {
                return Kind::Int32;
              }
              return Kind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [&](int32_t localCount) {
              const int32_t baseLocal = nextLocal;
              nextLocal += localCount;
              return baseLocal;
            },
            []() { return 0; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(nextLocal == 23);
  REQUIRE(instructions.size() == 7);
  CHECK(instructions[0].op == primec::IrOpcode::PushI32);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 20);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 21);
  CHECK(instructions[5].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[5].imm == 22);
  CHECK(instructions[6].op == primec::IrOpcode::AddressOfLocal);
  CHECK(instructions[6].imm == 20);

  instructions.clear();
  error.clear();
  expr.setName("buffer_load");
  expr.mutableTemplateArgs().clear();
  primec::Expr bufferName;
  bufferName.setKind(primec::Expr::Kind::Name);
  bufferName.setName("buf");
  primec::Expr indexExpr;
  indexExpr.setKind(primec::Expr::Kind::Literal);
  indexExpr.intWidth = 32;
  indexExpr.setLiteralValue(1);
  expr.mutableArgs() = {bufferName, indexExpr};
  primec::ir_lowerer::LocalInfo bufferInfo;
  bufferInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferInfo.valueKind = Kind::Int64;
  locals.emplace("buf", bufferInfo);
  int emitStep = 0;
  bool allocRangeCalled = false;
  int32_t nextTemp = 40;
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &typeName) {
              if (typeName == "i64") {
                return Kind::Int64;
              }
              return Kind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [&](int32_t) {
              allocRangeCalled = true;
              return 0;
            },
            [&]() { return nextTemp++; },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              if (emitStep == 0) {
                instructions.push_back({primec::IrOpcode::PushI64, 555});
              } else {
                instructions.push_back({primec::IrOpcode::PushI32, 3});
              }
              ++emitStep;
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(allocRangeCalled);
  CHECK(emitStep == 2);
  REQUIRE(instructions.size() == 12);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 40);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 41);
  CHECK(instructions.back().op == primec::IrOpcode::LoadIndirect);

  instructions.clear();
  error.clear();
  locals.clear();
  primec::ir_lowerer::LocalInfo bufferArgsInfo;
  bufferArgsInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  bufferArgsInfo.isArgsPack = true;
  bufferArgsInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Buffer;
  bufferArgsInfo.valueKind = Kind::Int32;
  locals.emplace("values", bufferArgsInfo);
  primec::Expr valuesName;
  valuesName.setKind(primec::Expr::Kind::Name);
  valuesName.setName("values");
  primec::Expr accessIndex;
  accessIndex.setKind(primec::Expr::Kind::Literal);
  accessIndex.intWidth = 32;
  accessIndex.setLiteralValue(0);
  primec::Expr valuesAccess;
  valuesAccess.setKind(primec::Expr::Kind::Call);
  valuesAccess.setName("at");
  valuesAccess.mutableArgs() = {valuesName, accessIndex};
  expr.mutableArgs() = {valuesAccess, indexExpr};
  emitStep = 0;
  nextTemp = 60;
  // A bare `at(values, i)` receiver into an `args<Buffer<T>>` pack element
  // resolves its numeric element kind straight from the pack's own
  // LocalInfo (see tryEmitBufferBuiltinCall's resolveBufferElemKind
  // lambda), matching real GPU buffer-pack programs
  // (test_compile_run_vm_gpu.cpp's "runs vm with gpu dispatch fallback and
  // variadic Buffer packs" case) - this must succeed, not error.
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &) { return Kind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [](int32_t) { return 0; },
            [&]() { return nextTemp++; },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              if (emitStep == 0) {
                instructions.push_back({primec::IrOpcode::PushI64, 777});
              } else {
                instructions.push_back({primec::IrOpcode::PushI32, 2});
              }
              ++emitStep;
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(emitStep == 2);
  REQUIRE(instructions.size() == 12);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 60);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 61);
  CHECK(instructions.back().op == primec::IrOpcode::LoadIndirect);

  instructions.clear();
  error.clear();
  locals.clear();
  primec::ir_lowerer::LocalInfo borrowedBufferArgsInfo;
  borrowedBufferArgsInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  borrowedBufferArgsInfo.isArgsPack = true;
  borrowedBufferArgsInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Reference;
  borrowedBufferArgsInfo.referenceToBuffer = true;
  borrowedBufferArgsInfo.valueKind = Kind::Float32;
  locals.emplace("borrowedValues", borrowedBufferArgsInfo);
  primec::Expr borrowedValuesName;
  borrowedValuesName.setKind(primec::Expr::Kind::Name);
  borrowedValuesName.setName("borrowedValues");
  primec::Expr borrowedAccessIndex;
  borrowedAccessIndex.setKind(primec::Expr::Kind::Literal);
  borrowedAccessIndex.intWidth = 32;
  borrowedAccessIndex.setLiteralValue(0);
  primec::Expr borrowedValuesAccess;
  borrowedValuesAccess.setKind(primec::Expr::Kind::Call);
  borrowedValuesAccess.setName("at");
  borrowedValuesAccess.mutableArgs() = {borrowedValuesName, borrowedAccessIndex};
  primec::Expr borrowedValuesDeref;
  borrowedValuesDeref.setKind(primec::Expr::Kind::Call);
  borrowedValuesDeref.setName("dereference");
  borrowedValuesDeref.mutableArgs() = {borrowedValuesAccess};
  expr.mutableArgs() = {borrowedValuesDeref, indexExpr};
  emitStep = 0;
  nextTemp = 80;
  // A `dereference(at(values, i))` receiver into an
  // `args<Reference<Buffer<T>>>` pack element resolves its numeric element
  // kind from the pack's own LocalInfo the same way, matching real GPU
  // programs (test_compile_run_vm_gpu.cpp's "runs vm variadic
  // Reference<Buffer> packs through location/dereference" case) - this
  // must succeed, not error.
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &) { return Kind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [](int32_t) { return 0; },
            [&]() { return nextTemp++; },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              if (emitStep == 0) {
                instructions.push_back({primec::IrOpcode::PushI64, 999});
              } else {
                instructions.push_back({primec::IrOpcode::PushI32, 4});
              }
              ++emitStep;
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(emitStep == 2);
  REQUIRE(instructions.size() == 12);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 80);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 81);
  CHECK(instructions.back().op == primec::IrOpcode::LoadIndirect);

  instructions.clear();
  error.clear();
  locals.clear();
  primec::ir_lowerer::LocalInfo pointerBufferArgsInfo;
  pointerBufferArgsInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  pointerBufferArgsInfo.isArgsPack = true;
  pointerBufferArgsInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  pointerBufferArgsInfo.pointerToBuffer = true;
  pointerBufferArgsInfo.valueKind = Kind::UInt64;
  locals.emplace("pointerValues", pointerBufferArgsInfo);
  primec::Expr pointerValuesName;
  pointerValuesName.setKind(primec::Expr::Kind::Name);
  pointerValuesName.setName("pointerValues");
  primec::Expr pointerAccessIndex;
  pointerAccessIndex.setKind(primec::Expr::Kind::Literal);
  pointerAccessIndex.intWidth = 32;
  pointerAccessIndex.setLiteralValue(0);
  primec::Expr pointerValuesAccess;
  pointerValuesAccess.setKind(primec::Expr::Kind::Call);
  pointerValuesAccess.setName("at");
  pointerValuesAccess.mutableArgs() = {pointerValuesName, pointerAccessIndex};
  primec::Expr pointerValuesDeref;
  pointerValuesDeref.setKind(primec::Expr::Kind::Call);
  pointerValuesDeref.setName("dereference");
  pointerValuesDeref.mutableArgs() = {pointerValuesAccess};
  expr.mutableArgs() = {pointerValuesDeref, indexExpr};
  emitStep = 0;
  nextTemp = 90;
  // A `dereference(at(values, i))` receiver into an
  // `args<Pointer<Buffer<T>>>` pack element resolves its numeric element
  // kind from the pack's own LocalInfo the same way, matching real GPU
  // programs (test_compile_run_vm_gpu.cpp's "runs vm variadic
  // Pointer<Buffer> packs with dereference helpers" case) - this must
  // succeed, not error.
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &) { return Kind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [](int32_t) { return 0; },
            [&]() { return nextTemp++; },
            [&](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              if (emitStep == 0) {
                instructions.push_back({primec::IrOpcode::PushI64, 111});
              } else {
                instructions.push_back({primec::IrOpcode::PushI32, 5});
              }
              ++emitStep;
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  CHECK(emitStep == 2);
  REQUIRE(instructions.size() == 12);
  CHECK(instructions[1].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[1].imm == 90);
  CHECK(instructions[3].op == primec::IrOpcode::StoreLocal);
  CHECK(instructions[3].imm == 91);
  CHECK(instructions.back().op == primec::IrOpcode::LoadIndirect);

  instructions.clear();
  error.clear();
  locals.clear();
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &) { return Kind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [](int32_t) { return 0; },
            []() { return 0; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Error);
  CHECK(error == "buffer_load requires numeric/bool buffer");
  CHECK(instructions.empty());

  instructions.clear();
  error.clear();
  locals.emplace("buf", bufferInfo);
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            expr,
            locals,
            [](const std::string &) { return Kind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return Kind::Int32;
            },
            [](int32_t) { return 0; },
            []() { return 70; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Error);
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer flow helpers use semantic buffer facts before stale locals") {
  using Result = primec::ir_lowerer::BufferBuiltinCallEmitResult;
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;

  primec::SemanticProgram semanticProgram;
  auto intern = [](primec::SemanticProgram &program, const std::string &text) {
    return primec::semanticProgramInternCallTargetString(program, text);
  };
  auto addBindingFact = [&](uint64_t semanticNodeId,
                            const std::string &name,
                            const std::string &typeText) {
    primec::SemanticProgramBindingFact fact;
    fact.scopePath = "/main";
    fact.siteKind = "local";
    fact.name = name;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.siteKindId = intern(semanticProgram, "local");
    fact.nameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.bindingFacts.size();
    semanticProgram.bindingFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addLocalAutoFact = [&](uint64_t semanticNodeId,
                              const std::string &name,
                              const std::string &typeText) {
    primec::SemanticProgramLocalAutoFact fact;
    fact.scopePath = "/main";
    fact.bindingName = name;
    fact.bindingTypeText = typeText;
    fact.initializerBindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.bindingNameId = intern(semanticProgram, name);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.localAutoFacts.size();
    semanticProgram.localAutoFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.localAutoFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };
  auto addQueryFact = [&](uint64_t semanticNodeId,
                          const std::string &name,
                          const std::string &typeText) {
    primec::SemanticProgramQueryFact fact;
    fact.scopePath = "/main";
    fact.callName = name;
    fact.queryTypeText = typeText;
    fact.bindingTypeText = typeText;
    fact.semanticNodeId = semanticNodeId;
    fact.scopePathId = intern(semanticProgram, "/main");
    fact.callNameId = intern(semanticProgram, name);
    fact.resolvedPathId = intern(semanticProgram, "/main/" + name);
    fact.queryTypeTextId = intern(semanticProgram, typeText);
    fact.bindingTypeTextId = intern(semanticProgram, typeText);
    const size_t index = semanticProgram.queryFacts.size();
    semanticProgram.queryFacts.push_back(fact);
    semanticProgram.publishedRoutingLookups.queryFactIndicesByExpr
        .insert_or_assign(semanticNodeId, index);
  };

  addBindingFact(901, "staleBuffer", "i32");
  addLocalAutoFact(902, "semanticBuffer", "Buffer<f32>");
  addQueryFact(903, "semanticBufferRef", "Reference<Buffer<u64>>");
  const auto semanticTargets =
      primec::ir_lowerer::buildSemanticProductTargetAdapter(&semanticProgram);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  auto makeName = [](const std::string &name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makeIndex = []() {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Literal);
    expr.intWidth = 32;
    expr.setLiteralValue(1);
    return expr;
  };
  auto makeBufferLoad = [&](primec::Expr bufferExpr) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName("buffer_load");
    expr.mutableArgs() = {bufferExpr, makeIndex()};
    return expr;
  };
  auto makeLocal = [](primec::ir_lowerer::LocalInfo::Kind kind, Kind valueKind) {
    primec::ir_lowerer::LocalInfo info;
    info.kind = kind;
    info.valueKind = valueKind;
    return info;
  };

  primec::ir_lowerer::LocalMap staleLocals;
  staleLocals.emplace("staleBuffer",
                      makeLocal(primec::ir_lowerer::LocalInfo::Kind::Buffer, Kind::Int64));
  staleLocals.emplace("semanticBuffer",
                      makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::Int32));
  staleLocals.emplace("semanticBufferRef",
                      makeLocal(primec::ir_lowerer::LocalInfo::Kind::Value, Kind::Int32));

  auto resolveType = [](const std::string &typeName) {
    return primec::ir_lowerer::valueKindFromTypeName(typeName);
  };
  auto inferIndex = [](const primec::ir_lowerer::HirExprView &,
                       const primec::ir_lowerer::LocalMap &) { return Kind::Int32; };
  auto emitExpr = [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return true; };

  std::vector<primec::IrInstruction> instructions;
  std::string error;
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            makeBufferLoad(makeName("staleBuffer", 901)),
            staleLocals,
            resolveType,
            inferIndex,
            [](int32_t) { return 0; },
            []() { return 0; },
            emitExpr,
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Error);
  CHECK(error == "buffer_load requires numeric/bool buffer");
  CHECK(instructions.empty());

  error.clear();
  instructions.clear();
  int32_t nextTemp = 30;
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            makeBufferLoad(makeName("semanticBuffer", 902)),
            staleLocals,
            resolveType,
            inferIndex,
            [](int32_t) { return 0; },
            [&]() { return nextTemp++; },
            emitExpr,
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 10);
  CHECK(instructions.back().op == primec::IrOpcode::LoadIndirect);

  error.clear();
  instructions.clear();
  nextTemp = 40;
  primec::Expr derefExpr;
  derefExpr.setKind(primec::Expr::Kind::Call);
  derefExpr.setName("dereference");
  derefExpr.mutableArgs() = {makeName("semanticBufferRef", 903)};
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinCall(
            makeBufferLoad(derefExpr),
            staleLocals,
            resolveType,
            inferIndex,
            [](int32_t) { return 0; },
            [&]() { return nextTemp++; },
            emitExpr,
            [&](primec::IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
            error) == Result::Emitted);
  CHECK(error.empty());
  REQUIRE(instructions.size() == 10);
  CHECK(instructions.back().op == primec::IrOpcode::LoadIndirect);
}

TEST_CASE("ir lowerer string call helpers emit literal and binding values") {
  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto internString = [](const std::string &text) -> int32_t {
    if (text == "hello") {
      return 7;
    }
    return 9;
  };

  primec::Expr literalArg;
  literalArg.setKind(primec::Expr::Kind::StringLiteral);
  literalArg.setStringValue("\"hello\"utf8");

  primec::ir_lowerer::StringCallSource source = primec::ir_lowerer::StringCallSource::None;
  int32_t stringIndex = -1;
  bool argvChecked = true;
  std::string error;

  CHECK(primec::ir_lowerer::emitLiteralOrBindingStringCallValue(
            literalArg,
            internString,
            emitInstruction,
            [](const std::string &) { return primec::ir_lowerer::StringBindingInfo{}; },
            source,
            stringIndex,
            argvChecked,
            error) == primec::ir_lowerer::StringCallEmitResult::Handled);
  CHECK(source == primec::ir_lowerer::StringCallSource::TableIndex);
  CHECK(stringIndex == 7);
  CHECK(argvChecked);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::ir_lowerer::stringLiteralPushOp(primec::IrOpcode::PushI64));
  CHECK(instructions[0].imm == 7);

  instructions.clear();
  primec::Expr nameArg;
  nameArg.setKind(primec::Expr::Kind::Name);
  nameArg.setName("text");
  CHECK(primec::ir_lowerer::emitLiteralOrBindingStringCallValue(
            nameArg,
            internString,
            emitInstruction,
            [](const std::string &name) {
              primec::ir_lowerer::StringBindingInfo binding;
              if (name == "text") {
                binding.found = true;
                binding.isString = true;
                binding.localIndex = 42;
                binding.source = primec::ir_lowerer::StringCallSource::RuntimeIndex;
                binding.argvChecked = true;
              }
              return binding;
            },
            source,
            stringIndex,
            argvChecked,
            error) == primec::ir_lowerer::StringCallEmitResult::Handled);
  CHECK(source == primec::ir_lowerer::StringCallSource::RuntimeIndex);
  REQUIRE(instructions.size() == 1);
  CHECK(instructions[0].op == primec::IrOpcode::LoadLocal);
  CHECK(instructions[0].imm == 42);
}


TEST_SUITE_END();
