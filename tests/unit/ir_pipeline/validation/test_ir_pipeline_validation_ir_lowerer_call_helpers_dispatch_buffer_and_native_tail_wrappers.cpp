#include "test_ir_pipeline_validation_helpers.h"
#include "tests/support/IrLowererCollectionSurfaceContracts.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer call helpers dispatch buffer and native tail wrappers") {
  using BufferResult = primec::ir_lowerer::BufferBuiltinDispatchResult;
  using NativeResult = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo arrayInfo{};
  arrayInfo.kind = LocalInfo::Kind::Array;
  arrayInfo.index = 9;
  arrayInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("arr", arrayInfo);

  LocalInfo vectorInfo{};
  vectorInfo.kind = LocalInfo::Kind::Vector;
  vectorInfo.index = 11;
  vectorInfo.valueKind = LocalInfo::ValueKind::Unknown;
  locals.emplace("vec", vectorInfo);

  LocalInfo experimentalVectorInfo{};
  experimentalVectorInfo.kind = LocalInfo::Kind::Value;
  experimentalVectorInfo.index = 13;
  experimentalVectorInfo.valueKind = LocalInfo::ValueKind::Int32;
  experimentalVectorInfo.structTypeName =
      "/std/collections/vector/Vector__t25a78a513414c3bf";
  locals.emplace("experimentalVec", experimentalVectorInfo);

  LocalInfo soaInfo;
  soaInfo.kind = LocalInfo::Kind::Value;
  soaInfo.index = 12;
  soaInfo.valueKind = LocalInfo::ValueKind::Unknown;
  soaInfo.isSoaVector = true;
  locals.emplace("soa", soaInfo);

  primec::Expr arrName;
  arrName.setKind(primec::Expr::Kind::Name);
  arrName.setName("arr");

  primec::Expr vecName;
  vecName.setKind(primec::Expr::Kind::Name);
  vecName.setName("vec");

  primec::Expr experimentalVecName;
  experimentalVecName.setKind(primec::Expr::Kind::Name);
  experimentalVecName.setName("experimentalVec");

  primec::Expr soaName;
  soaName.setKind(primec::Expr::Kind::Name);
  soaName.setName("soa");

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) { instructions.at(index).imm = imm; };

  int nextLocal = 20;
  int nextTempLocal = 100;
  std::string error;

  primec::Expr bufferExpr;
  bufferExpr.setKind(primec::Expr::Kind::Call);
  bufferExpr.setName("buffer");
  bufferExpr.mutableTemplateArgs() = {"i32"};
  primec::Expr twoLiteral;
  twoLiteral.setKind(primec::Expr::Kind::Literal);
  twoLiteral.setLiteralValue(2);
  bufferExpr.mutableArgs() = {twoLiteral};

  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinDispatchWithLocals(
            bufferExpr,
            locals,
            [](const std::string &typeName) {
              return typeName == "i32" ? LocalInfo::ValueKind::Int32 : LocalInfo::ValueKind::Unknown;
            },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return LocalInfo::ValueKind::Int32;
            },
            [&](int32_t localCount) {
              const int32_t base = nextLocal;
              nextLocal += localCount;
              return base;
            },
            [&]() { return nextTempLocal++; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            emitInstruction,
            error) == BufferResult::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(instructions.empty());

  instructions.clear();
  primec::Expr plainExpr;
  plainExpr.setKind(primec::Expr::Kind::Call);
  plainExpr.setName("plain");
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinDispatchWithLocals(
            plainExpr,
            locals,
            [](const std::string &) { return LocalInfo::ValueKind::Unknown; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return LocalInfo::ValueKind::Unknown;
            },
            [](int32_t) { return 0; },
            []() { return 0; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return false;
            },
            emitInstruction,
            error) == BufferResult::NotHandled);
  CHECK(instructions.empty());

  primec::Expr badBufferExpr = bufferExpr;
  badBufferExpr.mutableTemplateArgs() = {"string"};
  error.clear();
  CHECK(primec::ir_lowerer::tryEmitBufferBuiltinDispatchWithLocals(
            badBufferExpr,
            locals,
            [](const std::string &) { return LocalInfo::ValueKind::String; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return LocalInfo::ValueKind::Int32;
            },
            [](int32_t) { return 0; },
            []() { return 0; },
            [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
              return true;
            },
            emitInstruction,
            error) == BufferResult::Error);
  CHECK(error == "buffer requires numeric/bool element type");

  primec::Expr countExpr;
  countExpr.setKind(primec::Expr::Kind::Call);
  countExpr.setName("count");
  countExpr.mutableArgs() = {arrName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          countExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &) { return callExpr.name() == "count"; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(instructions.empty());

  primec::Expr toSoaExpr;
  toSoaExpr.setKind(primec::Expr::Kind::Call);
  toSoaExpr.setName("to_soa");
  toSoaExpr.mutableArgs() = {vecName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          toSoaExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::NotHandled);
  CHECK(error.empty());

  primec::Expr toAosExpr;
  toAosExpr.setKind(primec::Expr::Kind::Call);
  toAosExpr.setName("to_aos");
  toAosExpr.mutableArgs() = {soaName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          toAosExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::NotHandled);
  CHECK(error.empty());

  primec::Expr experimentalVectorAtExpr;
  experimentalVectorAtExpr.setKind(primec::Expr::Kind::Call);
  experimentalVectorAtExpr.setName(
      "/std/collections/experimental_vector/vectorAt__t25a78a513414c3bf");
  experimentalVectorAtExpr.mutableArgs() = {experimentalVecName, twoLiteral};

  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          experimentalVectorAtExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(instructions.empty());

  primec::Expr experimentalVectorMethodAtExpr;
  experimentalVectorMethodAtExpr.setKind(primec::Expr::Kind::Call);
  experimentalVectorMethodAtExpr.setName("at");
  experimentalVectorMethodAtExpr.isMethodCall = true;
  experimentalVectorMethodAtExpr.mutableArgs() = {experimentalVecName, twoLiteral};

  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          experimentalVectorMethodAtExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());

  primec::Expr experimentalVectorAtUnsafeExpr = experimentalVectorAtExpr;
  experimentalVectorAtUnsafeExpr.setName(
      "/std/collections/experimental_vector/vectorAtUnsafe__t25a78a513414c3bf");
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          experimentalVectorAtUnsafeExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());

  primec::Expr tempReceiverCall;
  tempReceiverCall.setKind(primec::Expr::Kind::Call);
  tempReceiverCall.setName("wrapValues");
  tempReceiverCall.mutableArgs() = {vecName};

  primec::Expr tempReceiverAccessExpr;
  tempReceiverAccessExpr.setKind(primec::Expr::Kind::Call);
  tempReceiverAccessExpr.setName("at_unsafe");
  tempReceiverAccessExpr.isMethodCall = true;
  tempReceiverAccessExpr.mutableArgs() = {tempReceiverCall, twoLiteral};

  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          tempReceiverAccessExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_CASE("ir lowerer call helpers resolve and validate map access targets") {
  primec::ir_lowerer::LocalMap locals;
  primec::ir_lowerer::LocalInfo mapInfo;
  mapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  mapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Float64;
  locals.emplace("items", mapInfo);

  primec::Expr mapName;
  mapName.setKind(primec::Expr::Kind::Name);
  mapName.setName("items");
  auto resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapName, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Float64);
  CHECK(resolved.structTypeName.empty());

  std::string error;
  CHECK(primec::ir_lowerer::validateCollectionPairTypeInfo(resolved, "at", error));
  CHECK(error.empty());

  primec::Expr mapCtor;
  mapCtor.setKind(primec::Expr::Kind::Call);
  mapCtor.setName("map");
  mapCtor.mutableTemplateArgs() = {"bool", "i32"};
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapCtor, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.structTypeName.empty());

  primec::ir_lowerer::LocalInfo experimentalMapInfo;
  experimentalMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  experimentalMapInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  experimentalMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  experimentalMapInfo.structTypeName = "/std/collections/experimental_map/Map";
  locals.emplace("experimentalValues", experimentalMapInfo);

  primec::Expr experimentalMapName;
  experimentalMapName.setKind(primec::Expr::Kind::Name);
  experimentalMapName.setName("experimentalValues");
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(experimentalMapName, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.structTypeName == "/std/collections/experimental_map/Map");

  primec::ir_lowerer::LocalInfo mapArgsInfo;
  mapArgsInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  mapArgsInfo.isArgsPack = true;
  mapArgsInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Value;
  mapArgsInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapArgsInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  mapArgsInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
  locals.emplace("mapArgs", mapArgsInfo);

  primec::Expr mapArgsName;
  mapArgsName.setKind(primec::Expr::Kind::Name);
  mapArgsName.setName("mapArgs");
  primec::Expr mapArgsIndex;
  mapArgsIndex.setKind(primec::Expr::Kind::Literal);
  mapArgsIndex.setLiteralValue(0);
  primec::Expr mapArgsAccess;
  mapArgsAccess.setKind(primec::Expr::Kind::Call);
  mapArgsAccess.setName("at");
  mapArgsAccess.mutableArgs() = {mapArgsName, mapArgsIndex};
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapArgsAccess, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(resolved.structTypeName.empty());

  primec::Expr canonicalMapArgsAccess;
  canonicalMapArgsAccess.setKind(primec::Expr::Kind::Call);
  canonicalMapArgsAccess.setName("at");
  canonicalMapArgsAccess.setNamespacePrefix("/std/collections/map");
  canonicalMapArgsAccess.mutableArgs() = {mapArgsName, mapArgsIndex};
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(canonicalMapArgsAccess, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  CHECK(resolved.structTypeName.empty());

  primec::ir_lowerer::LocalInfo mapPointerInfo;
  mapPointerInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  mapPointerInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  mapPointerInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapPointerInfo.structTypeName = "/std/collections/experimental_map/Map";
  locals.emplace("mapPtr", mapPointerInfo);

  primec::Expr mapPtrName;
  mapPtrName.setKind(primec::Expr::Kind::Name);
  mapPtrName.setName("mapPtr");
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapPtrName, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.isWrappedKeyValueTarget);
  CHECK(resolved.structTypeName == "/std/collections/experimental_map/Map");

  primec::Expr mapPtrDeref;
  mapPtrDeref.setKind(primec::Expr::Kind::Call);
  mapPtrDeref.setName("dereference");
  mapPtrDeref.mutableArgs() = {mapPtrName};
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapPtrDeref, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);

  primec::ir_lowerer::LocalInfo mapPtrArgsInfo;
  mapPtrArgsInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Array;
  mapPtrArgsInfo.isArgsPack = true;
  mapPtrArgsInfo.argsPackElementKind = primec::ir_lowerer::LocalInfo::Kind::Pointer;
  mapPtrArgsInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  mapPtrArgsInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  mapPtrArgsInfo.valueKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
  mapPtrArgsInfo.structTypeName = "/std/collections/experimental_map/Map";
  locals.emplace("mapPtrArgs", mapPtrArgsInfo);

  primec::Expr mapPtrArgsName;
  mapPtrArgsName.setKind(primec::Expr::Kind::Name);
  mapPtrArgsName.setName("mapPtrArgs");
  primec::Expr mapPtrArgsIndex;
  mapPtrArgsIndex.setKind(primec::Expr::Kind::Literal);
  mapPtrArgsIndex.setLiteralValue(0);
  primec::Expr mapPtrArgsAccess;
  mapPtrArgsAccess.setKind(primec::Expr::Kind::Call);
  mapPtrArgsAccess.setName("at");
  mapPtrArgsAccess.mutableArgs() = {mapPtrArgsName, mapPtrArgsIndex};
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapPtrArgsAccess, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK(resolved.isWrappedKeyValueTarget);
  CHECK(resolved.structTypeName == "/std/collections/experimental_map/Map");

  primec::Expr mapPtrArgsDeref;
  mapPtrArgsDeref.setKind(primec::Expr::Kind::Call);
  mapPtrArgsDeref.setName("dereference");
  mapPtrArgsDeref.mutableArgs() = {mapPtrArgsAccess};
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(mapPtrArgsDeref, locals);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);
  CHECK_FALSE(resolved.isWrappedKeyValueTarget);
  CHECK(resolved.structTypeName == "/std/collections/experimental_map/Map");

  primec::Expr plain;
  plain.setKind(primec::Expr::Kind::Name);
  plain.setName("other");
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(plain, locals);
  CHECK_FALSE(resolved.isKeyValueTarget);
  primec::Expr helperMapName;
  helperMapName.setKind(primec::Expr::Kind::Name);
  helperMapName.setName("/wrapMap__ti32_i64");
  bool helperMapCallbackInvoked = false;
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(
      helperMapName,
      locals,
      [&](const primec::ir_lowerer::HirExprView &targetExpr,
          primec::ir_lowerer::CollectionPairTypeInfo &targetInfoOut) {
        helperMapCallbackInvoked = true;
        if (targetExpr.kind() != primec::Expr::Kind::Name ||
            targetExpr.name() != "/wrapMap__ti32_i64") {
          return false;
        }
        targetInfoOut.isKeyValueTarget = true;
        targetInfoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
        targetInfoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int64;
        return true;
      });
  CHECK(helperMapCallbackInvoked);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::Int32);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Int64);
  error = "stale";
  CHECK(primec::ir_lowerer::validateCollectionPairTypeInfo(resolved, "get", error));
  CHECK(error == "stale");

  primec::ir_lowerer::LocalInfo staleMapInfo;
  staleMapInfo.kind = primec::ir_lowerer::LocalInfo::Kind::Value;
  staleMapInfo.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  staleMapInfo.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  locals.emplace("staleSemanticMap", staleMapInfo);

  primec::Expr semanticMapName;
  semanticMapName.setKind(primec::Expr::Kind::Name);
  semanticMapName.setName("staleSemanticMap");
  semanticMapName.semanticNodeId = 42;
  bool semanticMapCallbackInvoked = false;
  resolved = primec::ir_lowerer::resolveCollectionPairTypeInfo(
      semanticMapName,
      locals,
      [&](const primec::ir_lowerer::HirExprView &targetExpr,
          primec::ir_lowerer::CollectionPairTypeInfo &targetInfoOut) {
        semanticMapCallbackInvoked = true;
        CHECK(targetExpr.semanticNodeId == 42);
        targetInfoOut.isKeyValueTarget = true;
        targetInfoOut.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
        targetInfoOut.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Bool;
        return true;
      });
  CHECK(semanticMapCallbackInvoked);
  CHECK(resolved.isKeyValueTarget);
  CHECK(resolved.keyValueKeyKind == primec::ir_lowerer::LocalInfo::ValueKind::String);
  CHECK(resolved.keyValueValueKind == primec::ir_lowerer::LocalInfo::ValueKind::Bool);

  primec::ir_lowerer::CollectionPairTypeInfo untyped;
  untyped.isKeyValueTarget = true;
  untyped.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Unknown;
  untyped.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::validateCollectionPairTypeInfo(untyped, "at", error));
  CHECK(error == "native backend requires typed map bindings for at");

  primec::ir_lowerer::CollectionPairTypeInfo stringValue;
  stringValue.isKeyValueTarget = true;
  stringValue.keyValueKeyKind = primec::ir_lowerer::LocalInfo::ValueKind::Int32;
  stringValue.keyValueValueKind = primec::ir_lowerer::LocalInfo::ValueKind::String;
  error = "stale";
  CHECK(primec::ir_lowerer::validateCollectionPairTypeInfo(stringValue, "at", error));
  CHECK(error == "stale");
}

TEST_CASE("ir lowerer call helpers resolve and validate array vector access targets") {
  using Kind = primec::ir_lowerer::LocalInfo::ValueKind;
  using LocalInfo = primec::ir_lowerer::LocalInfo;
  const std::string soaVectorStructTypePrefix =
      "/std/collections/soa/SoaVector__";

  primec::ir_lowerer::LocalMap locals;
  LocalInfo arrayInfo;
  arrayInfo.kind = LocalInfo::Kind::Array;
  arrayInfo.valueKind = Kind::Int32;
  locals.emplace("arr", arrayInfo);

  LocalInfo vectorInfo;
  vectorInfo.kind = LocalInfo::Kind::Vector;
  vectorInfo.valueKind = Kind::Float64;
  locals.emplace("vec", vectorInfo);

  LocalInfo experimentalVectorInfo;
  experimentalVectorInfo.kind = LocalInfo::Kind::Value;
  experimentalVectorInfo.valueKind = Kind::Int32;
  experimentalVectorInfo.structTypeName =
      "/std/collections/vector/Vector__t25a78a513414c3bf";
  locals.emplace("experimentalVec", experimentalVectorInfo);

  LocalInfo refArrayInfo{};
  refArrayInfo.kind = LocalInfo::Kind::Reference;
  refArrayInfo.referenceToArray = true;
  refArrayInfo.valueKind = Kind::Bool;
  locals.emplace("refArr", refArrayInfo);

  LocalInfo bufferInfo{};
  bufferInfo.kind = LocalInfo::Kind::Buffer;
  bufferInfo.valueKind = Kind::Int32;
  locals.emplace("buffer", bufferInfo);

  LocalInfo refBufferInfo{};
  refBufferInfo.kind = LocalInfo::Kind::Reference;
  refBufferInfo.referenceToBuffer = true;
  refBufferInfo.valueKind = Kind::Int32;
  locals.emplace("refBuffer", refBufferInfo);

  LocalInfo soaValuesInfo{};
  soaValuesInfo.kind = LocalInfo::Kind::Value;
  soaValuesInfo.isSoaVector = true;
  soaValuesInfo.structTypeName = soaVectorStructTypePrefix + "tfc1e251518ef318d";
  locals.emplace("soaValues", soaValuesInfo);

  LocalInfo structArgsInfo{};
  structArgsInfo.kind = LocalInfo::Kind::Array;
  structArgsInfo.isArgsPack = true;
  structArgsInfo.argsPackElementKind = LocalInfo::Kind::Value;
  structArgsInfo.structTypeName = "/pkg/Pair";
  structArgsInfo.structSlotCount = 2;
  locals.emplace("structArgs", structArgsInfo);

  LocalInfo vectorArgsInfo{};
  vectorArgsInfo.kind = LocalInfo::Kind::Array;
  vectorArgsInfo.isArgsPack = true;
  vectorArgsInfo.argsPackElementKind = LocalInfo::Kind::Vector;
  locals.emplace("vectorArgs", vectorArgsInfo);

  LocalInfo borrowedArrayArgsInfo{};
  borrowedArrayArgsInfo.kind = LocalInfo::Kind::Array;
  borrowedArrayArgsInfo.isArgsPack = true;
  borrowedArrayArgsInfo.argsPackElementKind = LocalInfo::Kind::Reference;
  borrowedArrayArgsInfo.referenceToArray = true;
  borrowedArrayArgsInfo.valueKind = Kind::Int32;
  locals.emplace("borrowedArrayArgs", borrowedArrayArgsInfo);

  LocalInfo pointerArrayArgsInfo{};
  pointerArrayArgsInfo.kind = LocalInfo::Kind::Array;
  pointerArrayArgsInfo.isArgsPack = true;
  pointerArrayArgsInfo.argsPackElementKind = LocalInfo::Kind::Pointer;
  pointerArrayArgsInfo.pointerToArray = true;
  pointerArrayArgsInfo.valueKind = Kind::Int32;
  locals.emplace("pointerArrayArgs", pointerArrayArgsInfo);

  LocalInfo borrowedVectorArgsInfo{};
  borrowedVectorArgsInfo.kind = LocalInfo::Kind::Array;
  borrowedVectorArgsInfo.isArgsPack = true;
  borrowedVectorArgsInfo.argsPackElementKind = LocalInfo::Kind::Reference;
  borrowedVectorArgsInfo.referenceToVector = true;
  borrowedVectorArgsInfo.valueKind = Kind::Int32;
  locals.emplace("borrowedVectorArgs", borrowedVectorArgsInfo);

  LocalInfo pointerVectorArgsInfo{};
  pointerVectorArgsInfo.kind = LocalInfo::Kind::Array;
  pointerVectorArgsInfo.isArgsPack = true;
  pointerVectorArgsInfo.argsPackElementKind = LocalInfo::Kind::Pointer;
  pointerVectorArgsInfo.pointerToVector = true;
  pointerVectorArgsInfo.valueKind = Kind::Int32;
  locals.emplace("pointerVectorArgs", pointerVectorArgsInfo);

  LocalInfo borrowedBufferArgsInfo{};
  borrowedBufferArgsInfo.kind = LocalInfo::Kind::Array;
  borrowedBufferArgsInfo.isArgsPack = true;
  borrowedBufferArgsInfo.argsPackElementKind = LocalInfo::Kind::Reference;
  borrowedBufferArgsInfo.referenceToBuffer = true;
  borrowedBufferArgsInfo.valueKind = Kind::Int32;
  locals.emplace("borrowedBufferArgs", borrowedBufferArgsInfo);

  LocalInfo pointerBufferArgsInfo{};
  pointerBufferArgsInfo.kind = LocalInfo::Kind::Array;
  pointerBufferArgsInfo.isArgsPack = true;
  pointerBufferArgsInfo.argsPackElementKind = LocalInfo::Kind::Pointer;
  pointerBufferArgsInfo.pointerToBuffer = true;
  pointerBufferArgsInfo.valueKind = Kind::Int32;
  locals.emplace("pointerBufferArgs", pointerBufferArgsInfo);

  LocalInfo scalarRefArgsInfo{};
  scalarRefArgsInfo.kind = LocalInfo::Kind::Array;
  scalarRefArgsInfo.isArgsPack = true;
  scalarRefArgsInfo.argsPackElementKind = LocalInfo::Kind::Reference;
  scalarRefArgsInfo.valueKind = Kind::Int32;
  locals.emplace("scalarRefArgs", scalarRefArgsInfo);

  LocalInfo scalarPtrArgsInfo{};
  scalarPtrArgsInfo.kind = LocalInfo::Kind::Array;
  scalarPtrArgsInfo.isArgsPack = true;
  scalarPtrArgsInfo.argsPackElementKind = LocalInfo::Kind::Pointer;
  scalarPtrArgsInfo.valueKind = Kind::Int32;
  locals.emplace("scalarPtrArgs", scalarPtrArgsInfo);

  primec::Expr arrName;
  arrName.setKind(primec::Expr::Kind::Name);
  arrName.setName("arr");
  auto resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(arrName, locals);
  std::string error;
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);

  primec::Expr vecName;
  vecName.setKind(primec::Expr::Kind::Name);
  vecName.setName("vec");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(vecName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Float64);
  CHECK(resolved.isVectorTarget);

  primec::Expr experimentalVecName;
  experimentalVecName.setKind(primec::Expr::Kind::Name);
  experimentalVecName.setName("experimentalVec");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      experimentalVecName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK(resolved.isVectorTarget);
  CHECK(resolved.structTypeName ==
        "/std/collections/vector/Vector__t25a78a513414c3bf");

  primec::Expr refArrName;
  refArrName.setKind(primec::Expr::Kind::Name);
  refArrName.setName("refArr");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(refArrName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Bool);
  CHECK_FALSE(resolved.isVectorTarget);

  primec::Expr bufferName;
  bufferName.setKind(primec::Expr::Kind::Name);
  bufferName.setName("buffer");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(bufferName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);

  primec::Expr refBufferName;
  refBufferName.setKind(primec::Expr::Kind::Name);
  refBufferName.setName("refBuffer");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(refBufferName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);

  primec::Expr soaValuesName;
  soaValuesName.setKind(primec::Expr::Kind::Name);
  soaValuesName.setName("soaValues");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(soaValuesName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Unknown);
  CHECK_FALSE(resolved.isVectorTarget);
  CHECK(resolved.isSoaVector);
  CHECK(resolved.structTypeName.rfind(soaVectorStructTypePrefix, 0) == 0);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  primec::Expr vectorCtor;
  vectorCtor.setKind(primec::Expr::Kind::Call);
  vectorCtor.setName("vector");
  vectorCtor.mutableTemplateArgs() = {"u64"};
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(vectorCtor, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::UInt64);
  CHECK(resolved.isVectorTarget);

  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  primec::Expr soaVectorCtor;
  soaVectorCtor.setKind(primec::Expr::Kind::Call);
  soaVectorCtor.setName("soa");
  soaVectorCtor.mutableTemplateArgs() = {"Particle"};
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(soaVectorCtor, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Unknown);
  CHECK_FALSE(resolved.isVectorTarget);
  CHECK(resolved.isSoaVector);
  CHECK(resolved.structTypeName.rfind(soaVectorStructTypePrefix, 0) == 0);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  primec::Expr structArgsName;
  structArgsName.setKind(primec::Expr::Kind::Name);
  structArgsName.setName("structArgs");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(structArgsName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Unknown);
  CHECK_FALSE(resolved.isVectorTarget);
  CHECK(resolved.isArgsPackTarget);
  CHECK(resolved.argsPackElementKind == LocalInfo::Kind::Value);
  CHECK(resolved.structTypeName == "/pkg/Pair");
  CHECK(resolved.elemSlotCount == 2);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  primec::Expr vectorArgsName;
  vectorArgsName.setKind(primec::Expr::Kind::Name);
  vectorArgsName.setName("vectorArgs");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(vectorArgsName, locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Unknown);
  CHECK_FALSE(resolved.isVectorTarget);
  CHECK(resolved.isArgsPackTarget);
  CHECK(resolved.argsPackElementKind == LocalInfo::Kind::Vector);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  auto makeDereferencedArgsPackAccess = [](const char *name) {
    primec::Expr receiverName;
    receiverName.setKind(primec::Expr::Kind::Name);
    receiverName.setName(name);

    primec::Expr indexExpr;
    indexExpr.setKind(primec::Expr::Kind::Literal);
    indexExpr.setLiteralValue(0);

    primec::Expr accessExpr;
    accessExpr.setKind(primec::Expr::Kind::Call);
    accessExpr.setName("/std/collections/vector/at");
    accessExpr.mutableArgs() = {receiverName, indexExpr};

    primec::Expr derefExpr;
    derefExpr.setKind(primec::Expr::Kind::Call);
    derefExpr.setName("dereference");
    derefExpr.mutableArgs() = {accessExpr};
    return derefExpr;
  };

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("borrowedArrayArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("pointerArrayArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("borrowedVectorArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK(resolved.isVectorTarget);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("pointerVectorArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK(resolved.isVectorTarget);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("borrowedBufferArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("pointerBufferArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("scalarRefArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);
  CHECK_FALSE(resolved.isArgsPackTarget);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      makeDereferencedArgsPackAccess("scalarPtrArgs"), locals);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  CHECK_FALSE(resolved.isVectorTarget);
  CHECK_FALSE(resolved.isArgsPackTarget);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  primec::Expr plain;
  plain.setKind(primec::Expr::Kind::Name);
  plain.setName("other");
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(plain, locals);
  CHECK_FALSE(resolved.isArrayOrVectorTarget);
  primec::Expr helperVectorName;
  helperVectorName.setKind(primec::Expr::Kind::Name);
  helperVectorName.setName("/wrapVector__ti32");
  bool helperVectorCallbackInvoked = false;
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      helperVectorName,
      locals,
      [&](const primec::ir_lowerer::HirExprView &targetExpr,
          primec::ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
        helperVectorCallbackInvoked = true;
        if (targetExpr.kind() != primec::Expr::Kind::Name ||
            targetExpr.name() != "/wrapVector__ti32") {
          return false;
        }
        targetInfoOut.isArrayOrVectorTarget = true;
        targetInfoOut.isVectorTarget = true;
        targetInfoOut.elemKind = Kind::Int32;
        return true;
      });
  CHECK(helperVectorCallbackInvoked);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.isVectorTarget);
  CHECK(resolved.elemKind == Kind::Int32);
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error.empty());

  LocalInfo staleVectorInfo;
  staleVectorInfo.kind = LocalInfo::Kind::Vector;
  staleVectorInfo.valueKind = Kind::Int32;
  locals.emplace("staleSemanticVector", staleVectorInfo);

  primec::Expr semanticVectorName;
  semanticVectorName.setKind(primec::Expr::Kind::Name);
  semanticVectorName.setName("staleSemanticVector");
  semanticVectorName.semanticNodeId = 77;
  bool semanticVectorCallbackInvoked = false;
  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(
      semanticVectorName,
      locals,
      [&](const primec::ir_lowerer::HirExprView &targetExpr,
          primec::ir_lowerer::ArrayVectorAccessTargetInfo &targetInfoOut) {
        semanticVectorCallbackInvoked = true;
        CHECK(targetExpr.semanticNodeId == 77);
        targetInfoOut.isArrayOrVectorTarget = true;
        targetInfoOut.isVectorTarget = true;
        targetInfoOut.elemKind = Kind::Float64;
        return true;
      });
  CHECK(semanticVectorCallbackInvoked);
  CHECK(resolved.isArrayOrVectorTarget);
  CHECK(resolved.isVectorTarget);
  CHECK(resolved.elemKind == Kind::Float64);

  resolved = primec::ir_lowerer::resolveArrayVectorAccessTargetInfo(plain, locals);
  CHECK_FALSE(resolved.isArrayOrVectorTarget);
  error.clear();
  CHECK_FALSE(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(resolved, error));
  CHECK(error ==
        "native backend only supports at() on numeric/bool/string arrays or vectors, plus args<Struct>/args<map<K, V>>/args<Pointer<T>>/args<Reference<T>>/args<Pointer<Struct>>/args<Reference<Struct>>/args<Pointer<map<K, V>>>/args<Reference<map<K, V>>>/args<vector<T>>/args<Pointer<vector<T>>>/args<Reference<vector<T>>>/args<Pointer<soa<T>>>/args<Reference<soa<T>>> packs");

  primec::ir_lowerer::ArrayVectorAccessTargetInfo stringElem;
  stringElem.isArrayOrVectorTarget = true;
  stringElem.elemKind = Kind::String;
  error.clear();
  CHECK(primec::ir_lowerer::validateArrayVectorAccessTargetInfo(stringElem, error));
  CHECK(error.empty());
}

TEST_CASE("ir lowerer native tail wrapper leaves temporary vector receiver to helper lowering") {
  using NativeResult = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo vectorInfo{};
  vectorInfo.kind = LocalInfo::Kind::Vector;
  vectorInfo.index = 11;
  vectorInfo.valueKind = LocalInfo::ValueKind::Unknown;
  locals.emplace("vec", vectorInfo);

  primec::Expr vecName;
  vecName.setKind(primec::Expr::Kind::Name);
  vecName.setName("vec");

  primec::Expr twoLiteral;
  twoLiteral.setKind(primec::Expr::Kind::Literal);
  twoLiteral.setLiteralValue(2);

  primec::Expr tempReceiverCall;
  tempReceiverCall.setKind(primec::Expr::Kind::Call);
  tempReceiverCall.setName("wrapValues");
  tempReceiverCall.mutableArgs() = {vecName};

  primec::Expr tempReceiverAccessExpr;
  tempReceiverAccessExpr.setKind(primec::Expr::Kind::Call);
  tempReceiverAccessExpr.setName("at_unsafe");
  tempReceiverAccessExpr.isMethodCall = true;
  tempReceiverAccessExpr.mutableArgs() = {tempReceiverCall, twoLiteral};

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) {
    instructions.at(index).imm = imm;
  };

  int nextTempLocal = 100;
  std::string error;
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          tempReceiverAccessExpr,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall = [](const primec::ir_lowerer::HirExprView &,
                                     const primec::ir_lowerer::LocalMap &) { return false; },
              .isVectorCapacityCall = [](const primec::ir_lowerer::HirExprView &,
                                         const primec::ir_lowerer::LocalMap &) { return false; },
              .isStringCountCall = [](const primec::ir_lowerer::HirExprView &,
                                      const primec::ir_lowerer::LocalMap &) { return false; },
              .isEntryArgsName = [](const primec::ir_lowerer::HirExprView &,
                                    const primec::ir_lowerer::LocalMap &) { return false; },
              .resolveStringTableTarget = [](const primec::ir_lowerer::HirExprView &,
                                             const primec::ir_lowerer::LocalMap &,
                                             int32_t &,
                                             size_t &) { return false; },
              .emitExpr = [](const primec::ir_lowerer::HirExprView &,
                             const primec::ir_lowerer::LocalMap &) { return true; },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextTempLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == NativeResult::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());
}

TEST_SUITE_END();
