#include "test_ir_pipeline_validation_hir_locals_scope.h"
#include "test_ir_pipeline_validation_helpers.h"

TEST_SUITE_BEGIN("primestruct.ir.pipeline.validation");

TEST_CASE("ir lowerer call helpers dispatch native call tail orchestration") {
  using Result = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo arrayInfo;
  arrayInfo.kind = LocalInfo::Kind::Array;
  arrayInfo.index = 9;
  arrayInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("arr", arrayInfo);

  LocalInfo indexInfo;
  indexInfo.kind = LocalInfo::Kind::Value;
  indexInfo.index = 3;
  indexInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("idx", indexInfo);

  LocalInfo soaInfo;
  soaInfo.kind = LocalInfo::Kind::Value;
  soaInfo.index = 7;
  soaInfo.valueKind = LocalInfo::ValueKind::Unknown;
  soaInfo.isSoaVector = true;
  locals.emplace("soa", soaInfo);

  LocalInfo soaPackInfo;
  soaPackInfo.kind = LocalInfo::Kind::Value;
  soaPackInfo.index = 11;
  soaPackInfo.isArgsPack = true;
  soaPackInfo.argsPackElementKind = LocalInfo::Kind::Vector;
  soaPackInfo.isSoaVector = true;
  locals.emplace("soaPack", soaPackInfo);

  primec::Expr arrName;
  arrName.setKind(primec::Expr::Kind::Name);
  arrName.setName("arr");

  primec::Expr idxName;
  idxName.setKind(primec::Expr::Kind::Name);
  idxName.setName("idx");

  primec::Expr soaName;
  soaName.setKind(primec::Expr::Kind::Name);
  soaName.setName("soa");

  primec::Expr soaPackName;
  soaPackName.setKind(primec::Expr::Kind::Name);
  soaPackName.setName("soaPack");

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) { instructions.at(index).imm = imm; };

  int nextLocal = 20;
  std::string error;

  primec::Expr mathCall;
  mathCall.setKind(primec::Expr::Kind::Call);
  mathCall.setName("sin");
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          mathCall,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName =
                  [](const primec::ir_lowerer::HirExprView &, std::string &mathName) {
                    mathName = "sin";
                    return true;
                  },
              .isSupportedMathBuiltinName = [](const std::string &) { return false; },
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::Error);
  CHECK(error == "native backend does not support math builtin: sin");

  primec::Expr countCall;
  countCall.setKind(primec::Expr::Kind::Call);
  countCall.setName("count");
  countCall.mutableArgs() = {arrName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          countCall,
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(instructions.empty());

  primec::Expr soaCountCall;
  soaCountCall.setKind(primec::Expr::Kind::Call);
  soaCountCall.setName("count");
  soaCountCall.mutableArgs() = {soaName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          soaCountCall,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &callLocals) {
                    return primec::ir_lowerer::isArrayCountCall(
                        callExpr, callLocals, false, "argv");
                  },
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(instructions.empty());

  primec::Expr soaPackAccess;
  soaPackAccess.setKind(primec::Expr::Kind::Call);
  soaPackAccess.setName("at");
  soaPackAccess.mutableArgs() = {soaPackName, idxName};

  primec::Expr soaPackIndexedCountCall;
  soaPackIndexedCountCall.setKind(primec::Expr::Kind::Call);
  soaPackIndexedCountCall.setName("count");
  soaPackIndexedCountCall.mutableArgs() = {soaPackAccess};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          soaPackIndexedCountCall,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &callLocals) {
                    return primec::ir_lowerer::isArrayCountCall(
                        callExpr, callLocals, false, "argv");
                  },
              .isVectorCapacityCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &callLocals) {
                    return primec::ir_lowerer::isVectorCapacityCall(callExpr, callLocals);
                  },
              .isStringCountCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &callLocals) {
                    return primec::ir_lowerer::isStringCountCall(callExpr, callLocals);
                  },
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::Emitted);
  CHECK(error.empty());
  CHECK_FALSE(instructions.empty());

  primec::Expr soaVectorAliasCountCall = soaCountCall;
  soaVectorAliasCountCall.setName("/vector/count");
  instructions.clear();
  error = "stale";
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          soaVectorAliasCountCall,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &callLocals) {
                    return primec::ir_lowerer::isArrayCountCall(
                        callExpr, callLocals, false, "argv");
                  },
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(instructions.empty());

  primec::Expr soaStdlibAliasCountCall = soaCountCall;
  soaStdlibAliasCountCall.setName("/std/collections/vector/count");
  instructions.clear();
  error = "stale";
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          soaStdlibAliasCountCall,
          locals,
          primec::ir_lowerer::NativeCallTailDispatchHooks{
              .tryGetMathBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                          std::string &) { return false; },
              .isSupportedMathBuiltinName = [](const std::string &) { return true; },
              .isArrayCountCall =
                  [](const primec::ir_lowerer::HirExprView &callExpr,
                     const primec::ir_lowerer::LocalMap &callLocals) {
                    return primec::ir_lowerer::isArrayCountCall(
                        callExpr, callLocals, false, "argv");
                  },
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
  CHECK(error == "stale");
  CHECK(instructions.empty());

  primec::Expr soaGetCall;
  soaGetCall.setKind(primec::Expr::Kind::Call);
  soaGetCall.setName("get");
  soaGetCall.mutableArgs() = {soaName, idxName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          soaGetCall,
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
  CHECK(error.empty());

  primec::Expr soaRefCall;
  soaRefCall.setKind(primec::Expr::Kind::Call);
  soaRefCall.setName("ref");
  soaRefCall.mutableArgs() = {soaName, idxName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          soaRefCall,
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
  CHECK(error.empty());

  primec::Expr printCall;
  printCall.setKind(primec::Expr::Kind::Call);
  printCall.setName("print");
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          printCall,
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
              .tryGetPrintBuiltinName =
                  [](const primec::ir_lowerer::HirExprView &, std::string &builtinName) {
                    builtinName = "print";
                    return true;
                  },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::Error);
  CHECK(error == "print is only supported as a statement in the native backend");

  primec::Expr badAccessCall;
  badAccessCall.setKind(primec::Expr::Kind::Call);
  badAccessCall.setName("at");
  badAccessCall.mutableArgs() = {arrName};
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          badAccessCall,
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
  CHECK(error.empty());

  primec::Expr accessCall;
  accessCall.setKind(primec::Expr::Kind::Call);
  accessCall.setName("at");
  accessCall.mutableArgs() = {arrName, idxName};
  instructions.clear();
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          accessCall,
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
              .emitExpr =
                  [&](const primec::ir_lowerer::HirExprView &valueExpr,
                      const primec::ir_lowerer::LocalMap &) {
                    emitInstruction(primec::IrOpcode::LoadLocal, valueExpr.name() == "arr" ? 9 : 3);
                    return true;
                  },
              .tryGetPrintBuiltinName = [](const primec::ir_lowerer::HirExprView &,
                                           std::string &) { return false; },
              .inferExprKind =
                  [](const primec::ir_lowerer::HirExprView &,
                     const primec::ir_lowerer::LocalMap &) { return LocalInfo::ValueKind::Int32; },
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
  CHECK(error.empty());
  CHECK(instructions.empty());

  primec::Expr plainCall;
  plainCall.setKind(primec::Expr::Kind::Call);
  plainCall.setName("plain");
  error.clear();
  CHECK(
      primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
          plainCall,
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
              .allocTempLocal = [&]() { return nextLocal++; },
              .emitStringIndexOutOfBounds = []() {},
              .emitMapKeyNotFound = []() {},
              .emitArrayIndexOutOfBounds = []() {},
              .instructionCount = instructionCount,
              .emitInstruction = emitInstruction,
              .patchInstructionImm = patchInstructionImm},
          error) == Result::NotHandled);
}

TEST_CASE("ir lowerer native unsupported count diagnostics prefer semantic facts") {
  using Result = primec::ir_lowerer::NativeCallTailDispatchResult;
  using LocalInfo = primec::ir_lowerer::LocalInfo;

  primec::ir_lowerer::LocalMap locals;
  LocalInfo staleVectorInfo;
  staleVectorInfo.kind = LocalInfo::Kind::Vector;
  staleVectorInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("scalarTarget", staleVectorInfo);
  LocalInfo staleScalarInfo;
  staleScalarInfo.kind = LocalInfo::Kind::Value;
  staleScalarInfo.valueKind = LocalInfo::ValueKind::Int32;
  locals.emplace("vectorTarget", staleScalarInfo);

  primec::SemanticProgram semanticProgram;
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "local",
      .name = "scalarTarget",
      .bindingTypeText = "vector<i32>",
      .semanticNodeId = 8101,
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "i32"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(8101, 0);
  semanticProgram.bindingFacts.push_back(primec::SemanticProgramBindingFact{
      .scopePath = "/main",
      .siteKind = "local",
      .name = "vectorTarget",
      .bindingTypeText = "i32",
      .semanticNodeId = 8102,
      .bindingTypeTextId =
          primec::semanticProgramInternCallTargetString(semanticProgram, "vector<i32>"),
  });
  semanticProgram.publishedRoutingLookups.bindingFactIndicesByExpr.insert_or_assign(8102, 1);
  const HirCallTargetsScope hirCallTargets(semanticProgram);

  std::vector<primec::IrInstruction> instructions;
  auto emitInstruction = [&](primec::IrOpcode op, uint64_t imm) {
    instructions.push_back({op, imm});
  };
  auto instructionCount = [&]() { return instructions.size(); };
  auto patchInstructionImm = [&](size_t index, uint64_t imm) { instructions.at(index).imm = imm; };
  int nextLocal = 20;
  std::string error;

  auto makeSemanticName = [](const char *name, uint64_t semanticNodeId) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Name);
    expr.setName(name);
    expr.semanticNodeId = semanticNodeId;
    return expr;
  };
  auto makeDirectCall = [](const char *name, const primec::Expr &target) {
    primec::Expr expr;
    expr.setKind(primec::Expr::Kind::Call);
    expr.setName(name);
    expr.mutableArgs() = {target};
    return expr;
  };
  const HirCallTargetsScope hirScope1(semanticProgram);
  auto dispatch = [&](const primec::Expr &expr) {
    instructions.clear();
    error.clear();
    return primec::ir_lowerer::tryEmitNativeCallTailDispatchWithLocals(
        expr,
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
                [](const primec::ir_lowerer::HirExprView &, const primec::ir_lowerer::LocalMap &) {
                  return LocalInfo::ValueKind::Int32;
                },
            .allocTempLocal = [&]() { return nextLocal++; },
            .emitStringIndexOutOfBounds = []() {},
            .emitMapKeyNotFound = []() {},
            .emitArrayIndexOutOfBounds = []() {},
            .instructionCount = instructionCount,
            .emitInstruction = emitInstruction,
            .patchInstructionImm = patchInstructionImm},
        error);
  };

  const primec::Expr semanticScalar = makeSemanticName("scalarTarget", 8101);
  // The published type is a scalar, so counting it is the unsupported-count diagnostic, whatever the stale local says.
  CHECK(dispatch(makeDirectCall("/std/collections/vector/count", semanticScalar)) == Result::Error);
  CHECK(!error.empty());
  CHECK(dispatch(makeDirectCall("/std/collections/vector/capacity", semanticScalar)) ==
        Result::Error);
  CHECK(!error.empty());

  const primec::Expr semanticVector = makeSemanticName("vectorTarget", 8102);
  // The published type is a builtin vector, so the native count is emitted, whatever the stale local says.
  CHECK(dispatch(makeDirectCall("/std/collections/vector/count", semanticVector)) ==
        Result::Emitted);
  CHECK(error.empty());
  CHECK(dispatch(makeDirectCall("/std/collections/vector/capacity", semanticVector)) ==
        Result::Emitted);
  CHECK(error.empty());
}

TEST_SUITE_END();
