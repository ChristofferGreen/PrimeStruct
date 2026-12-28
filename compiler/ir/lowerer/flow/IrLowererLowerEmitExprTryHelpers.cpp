#include "core/IrLowererFunctionEmitter.h"
#include "flow/IrLowererLowerEmitExprTryHelpers.h"
#include "core/IrLowererHirExprView.h"

#include "flow/IrLowererTryContext.h"
#include "flow/IrLowererTryResultEmitter.h"
#include "flow/IrLowererTryResultInfo.h"
#include "core/IrLowererHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "primec/support/Diagnostics.h"

namespace primec::ir_lowerer {

std::optional<bool> tryLowerEmitExprTryHelper(LowerSetupStageState &setupStage,
                                              LowerReturnEmitStageState &stateOut,
                                              const CallResolutionAdapters &callResolutionAdapters,
                                              SumHelpersContext &sumHelpers,
                                              const HirExprView &expr,
                                              const LocalMap &localsIn,
                                              std::string &error) {
  if (expr.isMethodCall || !isSimpleCallName(expr, "try")) {
    return std::nullopt;
  }
  const TryContext context(
      setupStage, stateOut, callResolutionAdapters, sumHelpers, expr, localsIn, error);
  auto &function = context.function;
  auto &nextLocal = context.nextLocal;
  auto &allocTempLocal = context.allocTempLocal;
  auto &resolveStructSlotLayout = context.resolveStructSlotLayout;
  if (expr.args().size() != 1) {
    error = "try requires exactly one argument";
    return false;
  }
  if (!context.currentOnError.has_value()) {
    error = "missing on_error for ? usage";
    return false;
  }
  if (!context.currentReturnResult.has_value() && context.returnsVoid) {
    error = "try requires Result or int return type";
    return false;
  }
  ResultExprInfo resultInfo;
  if (!resolveTryOperandResultInfo(context, resultInfo)) {
    return false;
  }
  TryResultEmitter emitter(context, resultInfo);
  if (!emitter.emitOperand()) {
    return false;
  }
  const int32_t resultLocal = emitter.resultLocal();
  const auto emitOnErrorReturn = [&](int32_t errorLocal) {
    return emitter.emitOnErrorReturn(errorLocal);
  };
  bool emittedStdlibResultSumTry = false;
  if (!emitter.tryEmitStdlibResultSumTry(emittedStdlibResultSumTry)) {
    return false;
  }
  if (emittedStdlibResultSumTry) {
    return true;
  }

  if (resultInfo.hasValue) {
    if (!ir_lowerer::isSupportedPackedResultValueInfo(
            resultInfo, [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
              return resolveStructSlotLayout(structPath, layoutOut);
            })) {
      error = ir_lowerer::unsupportedPackedResultValueKindError("try");
      return false;
    }
    const int32_t errorLocal = allocTempLocal();
    ir_lowerer::emitResultWhyErrorLocalFromResult(
        resultLocal, resultInfo, errorLocal, allocTempLocal, [&](IrOpcode op, uint64_t imm) {
          function.instructions.push_back({op, imm});
        });
    function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal)});
    function.instructions.push_back({IrOpcode::PushI64, 0});
    function.instructions.push_back({IrOpcode::CmpEqI64, 0});
    size_t jumpError = function.instructions.size();
    function.instructions.push_back({IrOpcode::JumpIfZero, 0});
    if (ir_lowerer::usesInlineBufferResultErrorDiscriminator(resultInfo)) {
      function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
    } else {
      function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
      function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal)});
      function.instructions.push_back({IrOpcode::PushI64, 4294967296ull});
      function.instructions.push_back({IrOpcode::MulI64, 0});
      function.instructions.push_back({IrOpcode::SubI64, 0});
    }
    if (!resultInfo.valueStructType.empty()) {
      ir_lowerer::PackedResultStructPayloadInfo payloadInfo;
      if (!ir_lowerer::resolvePackedResultStructPayloadInfo(
              resultInfo.valueStructType,
              [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
                return resolveStructSlotLayout(structPath, layoutOut);
              },
              payloadInfo)) {
        error = ir_lowerer::unsupportedPackedResultValueKindError("try");
        return false;
      }
      if (payloadInfo.isPackedSingleSlot) {
        const int32_t baseLocal = nextLocal;
        nextLocal += payloadInfo.slotCount;
        const int32_t ptrLocal = nextLocal++;
        function.instructions.push_back(
            {IrOpcode::PushI32,
             static_cast<uint64_t>(static_cast<int32_t>(payloadInfo.slotCount - 1))});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back(
            {IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal + payloadInfo.fieldOffset)});
        function.instructions.push_back(
            {IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal)});
        function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
        function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal)});
      }
    }
    size_t jumpEnd = function.instructions.size();
    function.instructions.push_back({IrOpcode::Jump, 0});
    size_t errorIndex = function.instructions.size();
    patchJumpTarget(function, jumpError, static_cast<uint64_t>(static_cast<int32_t>(errorIndex)));
    if (!emitOnErrorReturn(errorLocal)) {
      return false;
    }
    size_t endIndex = function.instructions.size();
    patchJumpTarget(function, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
    return true;
  }
  const int32_t errorLocal = allocTempLocal();
  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal)});
  function.instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(errorLocal)});
  function.instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(errorLocal)});
  function.instructions.push_back({IrOpcode::PushI64, 0});
  function.instructions.push_back({IrOpcode::CmpEqI64, 0});
  size_t jumpError = function.instructions.size();
  function.instructions.push_back({IrOpcode::JumpIfZero, 0});
  function.instructions.push_back({IrOpcode::PushI32, 0});
  size_t jumpEnd = function.instructions.size();
  function.instructions.push_back({IrOpcode::Jump, 0});
  size_t errorIndex = function.instructions.size();
  patchJumpTarget(function, jumpError, static_cast<uint64_t>(static_cast<int32_t>(errorIndex)));
  if (!emitOnErrorReturn(errorLocal)) {
    return false;
  }
  size_t endIndex = function.instructions.size();
  patchJumpTarget(function, jumpEnd, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  return true;
}

} // namespace primec::ir_lowerer
