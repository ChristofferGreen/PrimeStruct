#include "core/IrLowererFunctionEmitter.h"
#include "structs/IrLowererRecordLocalAssign.h"
#include "core/IrLowererHirExprView.h"

#include "operators/IrLowererOperatorCollectionMutationHelpersFileLocal.h"

namespace primec::ir_lowerer {

bool emitAssignToRecordLocal(ConversionsAndCallsOperatorContext &context,
                             int32_t recordAddressLocal,
                             const std::string &structPath,
                             const HirExprView &rhsExpr,
                             int32_t destDropFlagLocal,
                             bool requireMatchingStruct) {
  auto &instructions = context.instructions;
  if (requireMatchingStruct) {
    const std::string rhsStruct = context.inferStructExprPath(rhsExpr, context.localsIn);
    if (rhsStruct.empty() ||
        !ir_lowerer_operator_collection_mutation_helpers_file_local::areCompatibleStructPaths(
            rhsStruct, structPath)) {
      context.error = "assign requires matching struct value";
      return false;
    }
  }
  int32_t slotCount = 0;
  if (!context.resolveStructSlotCount(structPath, slotCount)) {
    return false;
  }
  const int32_t destPtrLocal = context.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(recordAddressLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
  if (!context.emitExpr(rhsExpr, context.localsIn)) {
    return false;
  }
  const int32_t srcPtrLocal = context.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  const bool copied =
      context.emitOwnedStructAssign
          ? context.emitOwnedStructAssign(
                destPtrLocal, srcPtrLocal, slotCount, structPath, rhsExpr, destDropFlagLocal)
          : context.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
  if (!copied) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(recordAddressLocal));
  return true;
}

} // namespace primec::ir_lowerer
