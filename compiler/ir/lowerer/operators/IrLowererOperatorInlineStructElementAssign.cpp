#include "core/IrLowererFunctionEmitter.h"
#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"
#include "core/IrLowererHirExprView.h"
#include "structs/IrLowererCLayoutStruct.h"

namespace primec::ir_lowerer {

CLayoutSlotLayout cLayoutSlotLayoutOfContext(ConversionsAndCallsOperatorContext &context) {
  CLayoutSlotLayout slots;
  slots.fieldInfo = [&context](const std::string &path,
                               const std::string &field,
                               int32_t &slotOffset,
                               int32_t &slotCount,
                               std::string &fieldStructPath) {
    return context.resolveStructFieldInfo(path, field, slotOffset, slotCount, fieldStructPath);
  };
  return slots;
}

// The path of the struct an element of `collectionTarget` holds: what a vector or array local records for its
// elements, else what the assigned value says.
static std::string elementStructOf(ConversionsAndCallsOperatorContext &context,
                                   const HirExprView &collectionTarget,
                                   const HirExprView &rhsExpr) {
  if (collectionTarget.kind() == HirExprKind::Name) {
    if (const auto localIt = context.localsIn.find(collectionTarget.name());
        localIt != context.localsIn.end()) {
      if (localIt->second.vectorElementLifecyclePath.has_value()) {
        return *localIt->second.vectorElementLifecyclePath;
      }
      if (!localIt->second.arrayElementLifecyclePath.empty()) {
        return localIt->second.arrayElementLifecyclePath;
      }
    }
  }
  return context.inferStructExprPath(rhsExpr, context.localsIn);
}

bool emitInlineStructElementAssign(ConversionsAndCallsOperatorContext &context,
                                   const HirExprView &rhsExpr,
                                   const HirExprView &collectionTarget,
                                   int32_t slotCount,
                                   int32_t destPtrLocal) {
  std::vector<IrInstruction> &instructions = context.instructions;
  const std::string elementStruct = elementStructOf(context, collectionTarget, rhsExpr);
  if (elementStruct.empty()) {
    context.error = "assign requires matching struct value";
    return false;
  }
  const auto slotCountOf = [&](const std::string &path) {
    int32_t count = 1;
    context.resolveStructSlotCount(path, count);
    return count;
  };
  if (const auto converted = tryEmitCLayoutValueIntoSlots(cLayoutSlotLayoutOfContext(context),
                                                          slotCountOf,
                                                          rhsExpr,
                                                          elementStruct,
                                                          context.localsIn,
                                                          context.nextLocal,
                                                          destPtrLocal,
                                                          instructions,
                                                          context.emitExpr,
                                                          context.allocTempLocal,
                                                          context.inferStructExprPath,
                                                          context.resolveDefinitionCall,
                                                          context.error)) {
    if (!*converted) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
    return true;
  }
  if (!context.emitExpr(rhsExpr, context.localsIn)) {
    return false;
  }
  const int32_t srcPtrLocal = context.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  const bool copied =
      context.emitOwnedStructAssign
          ? context.emitOwnedStructAssign(
                destPtrLocal, srcPtrLocal, slotCount, elementStruct, rhsExpr, -1)
          : context.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
  if (!copied) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
  return true;
}

} // namespace primec::ir_lowerer
