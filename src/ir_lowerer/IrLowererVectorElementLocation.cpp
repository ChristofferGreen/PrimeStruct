#include "IrLowererVectorElementLocation.h"

#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererIndexKindHelpers.h"
#include "primec/ir_lowerer/IrLowererSemanticProductTargetAdapters.h"

#include <algorithm>

namespace primec::ir_lowerer {

bool emitVectorElementLocation(const Expr &target,
                               ConversionsAndCallsOperatorContext &context,
                               bool &handled) {
  handled = false;
  std::string accessName;
  if (target.kind() != Expr::Kind::Call || target.isMethodCall || target.args().size() != 2 ||
      !getBuiltinArrayAccessName(target, accessName) ||
      (accessName != "at" && accessName != "at_unsafe")) {
    return true;
  }
  const Expr &receiver = target.args().front();
  const SemanticProductTargetAdapter *targets = context.semanticProductTargets;
  const bool hasSemanticProduct = targets != nullptr && targets->hasSemanticProduct;
  const ArrayVectorAccessTargetInfo targetInfo =
      resolveArrayVectorAccessTargetInfo(receiver,
                                         context.localsIn,
                                         {},
                                         hasSemanticProduct ? targets->semanticProgram : nullptr,
                                         hasSemanticProduct ? &targets->semanticIndex : nullptr);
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
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal)});
  if (!context.emitExpr(target.args()[1], context.localsIn)) {
    return false;
  }
  const int32_t indexLocal = context.allocTempLocal();
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal)});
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
      [&]() { return instructions.size(); },
      [&](IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); },
      [&](size_t index, uint64_t imm) { instructions[index].imm = imm; });
  return true;
}

} // namespace primec::ir_lowerer
