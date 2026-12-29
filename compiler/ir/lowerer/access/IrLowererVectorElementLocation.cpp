#include "core/IrLowererFunctionEmitter.h"
#include "access/IrLowererVectorElementLocation.h"
#include "core/IrLowererHirExprView.h"

#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "access/IrLowererIndexKindHelpers.h"
#include "core/IrLowererHirFacts.h"

#include <algorithm>

namespace primec::ir_lowerer {

bool emitVectorElementLocation(const HirExprView &target,
                               ConversionsAndCallsOperatorContext &context,
                               bool &handled) {
  handled = false;
  std::string accessName;
  if (target.kind() != HirExprKind::Call || target.isMethodCall || target.args().size() != 2 ||
      !getBuiltinArrayAccessName(target, accessName) ||
      (accessName != "at" && accessName != "at_unsafe")) {
    return true;
  }
  const HirExprView receiver = target.args().front();
  const ArrayVectorAccessTargetInfo targetInfo =
      resolveArrayVectorAccessTargetInfo(receiver, context.localsIn, {});
  if (!targetInfo.isVectorTarget || targetInfo.isArgsPackTarget || targetInfo.isSoaVector ||
      targetInfo.isKeyValueTarget || targetInfo.isWrappedKeyValueTarget) {
    return true;
  }
  handled = true;
  if (isPackedByteVectorTarget(targetInfo)) {
    context.error = "location of a vector<u8> element is not supported";
    return false;
  }
  const LocalInfo::ValueKind indexKind =
      normalizeIndexKind(context.inferExprKind(target.args()[1], context.localsIn));
  if (!isSupportedIndexKind(indexKind)) {
    context.error = "location of a vector element requires an integer index";
    return false;
  }
  auto &instructions = context.instructions;
  if (!context.emitExpr(receiver, context.localsIn)) {
    return false;
  }
  const int32_t ptrLocal = context.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  if (!context.emitExpr(target.args()[1], context.localsIn)) {
    return false;
  }
  const int32_t indexLocal = context.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  emitArrayVectorAccessLoad(
      accessName,
      ptrLocal,
      indexLocal,
      indexKind,
      true,
      1,
      std::max(targetInfo.elemSlotCount, 1),
      false,
      context.allocTempLocal,
      context.emitArrayIndexOutOfBounds,
      [&]() { return IrLowererFunctionEmitter(instructions).currentPosition(); },
      [&](IrOpcode op, uint64_t imm) { IrLowererFunctionEmitter(instructions).emit(op, imm); },
      [&](size_t index, uint64_t imm) {
        patchJumpTarget(instructions, index, static_cast<uint64_t>(imm));
      });
  return true;
}

} // namespace primec::ir_lowerer
