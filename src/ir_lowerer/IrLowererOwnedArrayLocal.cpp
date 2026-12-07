#include "primec/ir_lowerer/IrLowererOwnedArrayLocal.h"

#include "primec/ir_lowerer/IrLowererFlowHelpers.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayField.h"
#include "primec/ir_lowerer/IrLowererReturnedArray.h"

namespace primec::ir_lowerer {

namespace {

// A `mut` array local owns a copy of the place it was bound from; a call result that is an owned heap buffer is
// owned by the local it is bound to, `mut` or not.
bool isOwnedArrayLocalBinding(const LocalInfo &info, bool isOwnedCallResult) {
  return (info.isMutable || isOwnedCallResult) && ownedArrayElementSlots(info) > 0;
}

bool isArrayCopySourcePlace(const Expr &init, const LocalMap &locals, bool isTemporarySource) {
  if (init.kind() == Expr::Kind::Name) {
    const auto sourceIt = locals.find(init.name());
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           (sourceIt->second.structTypeName.empty() ||
            ownedArrayElementSlots(sourceIt->second) > 0);
  }
  return init.kind() == Expr::Kind::Call &&
         (init.isFieldAccess || isElementAccessCopySourceExpr(init)) && !isTemporarySource;
}

// Copies the elements of the array `srcPtrLocal` points to over those of the array `destPtrLocal` points to, count
// slot included; a different count runs `emitCountMismatch` (the borrowed array keeps its size).
void emitArrayElementsCopyInPlace(std::vector<IrInstruction> &instructions,
                                  const Int32ProviderFn &allocTempLocal,
                                  int32_t destPtrLocal,
                                  int32_t srcPtrLocal,
                                  int32_t elementSlots,
                                  const ActionFn &emitCountMismatch) {
  auto emit = [&](IrOpcode op, int64_t imm) {
    instructions.push_back({op, static_cast<uint64_t>(imm)});
  };
  emit(IrOpcode::LoadLocal, srcPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::LoadLocal, destPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::CmpNeI32, 0);
  const size_t skipMismatch = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  emitCountMismatch();
  instructions[skipMismatch].imm = static_cast<uint64_t>(instructions.size());
  // total = 1 + count * elementSlots; the slots are copied front to back.
  const int32_t totalLocal = allocTempLocal();
  const int32_t indexLocal = allocTempLocal();
  emit(IrOpcode::LoadLocal, srcPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::PushI32, elementSlots);
  emit(IrOpcode::MulI32, 0);
  emit(IrOpcode::PushI32, 1);
  emit(IrOpcode::AddI32, 0);
  emit(IrOpcode::StoreLocal, totalLocal);
  emit(IrOpcode::PushI32, 0);
  emit(IrOpcode::StoreLocal, indexLocal);
  auto pushSlotAddress = [&](int32_t baseLocal) {
    emit(IrOpcode::LoadLocal, baseLocal);
    emit(IrOpcode::LoadLocal, indexLocal);
    emit(IrOpcode::PushI32, IrSlotBytesI32);
    emit(IrOpcode::MulI32, 0);
    emit(IrOpcode::AddI64, 0);
  };
  const size_t loopStart = instructions.size();
  emit(IrOpcode::LoadLocal, indexLocal);
  emit(IrOpcode::LoadLocal, totalLocal);
  emit(IrOpcode::CmpLtI32, 0);
  const size_t loopExit = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  pushSlotAddress(destPtrLocal);
  pushSlotAddress(srcPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreIndirect, 0);
  emit(IrOpcode::Pop, 0);
  emit(IrOpcode::LoadLocal, indexLocal);
  emit(IrOpcode::PushI32, 1);
  emit(IrOpcode::AddI32, 0);
  emit(IrOpcode::StoreLocal, indexLocal);
  emit(IrOpcode::Jump, static_cast<int64_t>(loopStart));
  instructions[loopExit].imm = static_cast<uint64_t>(instructions.size());
}

} // namespace

int32_t ownedArrayElementSlots(const LocalInfo &info) {
  if (info.kind != LocalInfo::Kind::Array || info.isArgsPack) {
    return 0;
  }
  // A struct element: `structTypeName` does not name it, and a struct living as an array local has field counts.
  if (info.arrayStructElementsArePlain && info.vectorStructElementSlotCount > 0 &&
      info.structFieldCount == 0) {
    return info.vectorStructElementSlotCount;
  }
  return info.structTypeName.empty() && info.valueKind != LocalInfo::ValueKind::Unknown ? 1 : 0;
}

bool isOwnedArrayAssignTarget(const LocalInfo &info) {
  return info.isMutable && ownedArrayElementSlots(info) > 0;
}

bool emitOwnedArrayLocalAssign(const LocalInfo &target,
                               const Expr &rhs,
                               const LocalMap &locals,
                               const ExprLocalsPredicateFn &emitExpr,
                               std::vector<IrInstruction> &instructions,
                               const Int32ProviderFn &allocTempLocal,
                               const ActionFn &emitCountMismatch) {
  if (!emitExpr(rhs, locals)) {
    return false;
  }
  const int32_t srcPtrLocal = allocTempLocal();
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
  const int32_t elementSlots = ownedArrayElementSlots(target);
  if (target.dropFlagLocal < 0) {
    // A `mut` array parameter borrows the caller's array: the new elements are copied into it, so the caller sees
    // them and a later write through the parameter never reaches the source.
    const int32_t destPtrLocal = allocTempLocal();
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(target.index)});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal)});
    emitArrayElementsCopyInPlace(
        instructions, allocTempLocal, destPtrLocal, srcPtrLocal, elementSlots, emitCountMismatch);
  } else {
    // A local owns its buffer: it takes a copy of an array place and frees the buffer it owned before.
    const bool copiesPlace = isArrayCopySourcePlace(rhs, locals, false);
    emitOwnedArrayAssign(instructions,
                         allocTempLocal,
                         target.index,
                         target.dropFlagLocal,
                         srcPtrLocal,
                         copiesPlace,
                         elementSlots);
  }
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(target.index)});
  return true;
}

bool isScalarStructPlaceSource(const Expr &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource) {
  if (init.kind() == Expr::Kind::Name) {
    const auto sourceIt = locals.find(init.name());
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           sourceIt->second.structTypeName == structTypeName;
  }
  return isElementAccessCopySourceExpr(init) && !isTemporarySource;
}

void bindOwnedArrayLocal(
    LocalInfo &info,
    const Expr &init,
    const LocalMap &locals,
    bool isTemporarySource,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage) {
  const Definition *initCallee =
      init.kind() == Expr::Kind::Call && !init.isMethodCall ? resolveDefinitionCall(init) : nullptr;
  const int32_t callResultFlagLocal =
      returnedArrayOwnedFlag(setupStage.returnedArrayResult, initCallee);
  if (!isOwnedArrayLocalBinding(info, callResultFlagLocal >= 0) ||
      setupStage.fileScopeStack.empty()) {
    return;
  }
  if (callResultFlagLocal >= 0) {
    // The flag of the call's expansion says whether the result is a heap buffer; the local owns it from here on.
    info.dropFlagLocal = callResultFlagLocal;
    if (info.isMutable) {
      // Any other result views the caller's array or a frame array: the `mut` local gets a copy of its own.
      emitReturnedArrayMutCopy(instructions, allocTempLocal, info.index, callResultFlagLocal);
    }
  } else {
    const bool copySource = isArrayCopySourcePlace(init, locals, isTemporarySource);
    info.dropFlagLocal = emitOwnedArrayLocalInit(
        instructions, allocTempLocal, info.index, copySource, ownedArrayElementSlots(info));
  }
  LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, std::string{}};
  entry.ownedArrayBuffer = true;
  setupStage.dropEntries.push_back(std::move(entry));
  setupStage.fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
}

} // namespace primec::ir_lowerer
