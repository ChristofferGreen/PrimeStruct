#include "core/IrLowererFunctionEmitter.h"
#include "access/IrLowererStorageAccess.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

using RuleResult = std::optional<bool>;
using Access = UninitializedStorageAccessInfo;

std::vector<IrInstruction> &instructionsOf(const StorageAccessServices &s) {
  return s.setupStage.function.instructions;
}

// A fresh record of `slotCount` slots (its size in the first slot) and the local that holds its address.
int32_t allocateRecord(const StorageAccessServices &s, int32_t slotCount) {
  auto &instructions = instructionsOf(s);
  const int32_t baseLocal = s.nextLocal;
  s.nextLocal += slotCount;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(slotCount - 1)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
  const int32_t destPtrLocal = s.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
  return destPtrLocal;
}

bool takeFromLocal(const StorageAccessServices &s, const Access &access, bool isBorrowCall) {
  auto &instructions = instructionsOf(s);
  const LocalInfo &storageInfo = *access.local;
  if (!storageInfo.isFileHandle && !storageInfo.structTypeName.empty()) {
    if (isBorrowCall) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(storageInfo.index));
      return true;
    }
    StructSlotLayoutInfo layout;
    if (!s.resolveStructSlotLayout(storageInfo.structTypeName, layout)) {
      return false;
    }
    const int32_t destPtrLocal = allocateRecord(s, layout.totalSlots);
    const int32_t srcPtrLocal = s.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(storageInfo.index));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
    if (!s.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, layout.totalSlots)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
    return true;
  }
  if (isBorrowCall) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(storageInfo.index));
  } else {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(storageInfo.index));
  }
  return true;
}

// `ptrLocal` ends up holding the field's address, and nothing stays on the operand stack.
bool emitFieldPointer(const StorageAccessServices &s,
                      const HirExprView &receiver,
                      const LocalInfo *receiverLocal,
                      const StructSlotFieldInfo &field,
                      int32_t ptrLocal,
                      const LocalMap &localsIn) {
  auto &instructions = instructionsOf(s);
  if (receiverLocal != nullptr) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(receiverLocal->index));
  } else if (!s.emitExpr(receiver, localsIn)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  const uint64_t offsetBytes = static_cast<uint64_t>(field.slotOffset) * IrSlotBytes;
  if (offsetBytes != 0) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  }
  return true;
}

bool takeFromField(const StorageAccessServices &s,
                   const Access &access,
                   const HirExprView &storage,
                   bool isBorrowCall,
                   const LocalMap &localsIn) {
  auto &instructions = instructionsOf(s);
  const HirExprView receiver = storage.args().front();
  const StructSlotFieldInfo &field = access.fieldSlot;
  const int32_t ptrLocal = s.allocTempLocal();
  if (!emitFieldPointer(s, receiver, access.receiver, field, ptrLocal, localsIn)) {
    return false;
  }
  if (isBorrowCall) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    return true;
  }
  if (!field.structPath.empty()) {
    const int32_t baseLocal = s.nextLocal;
    s.nextLocal += field.slotCount;
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int32_t>(field.slotCount - 1)));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(baseLocal));
    const int32_t destPtrLocal = s.allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(baseLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
    if (!s.emitStructCopyFromPtrs(destPtrLocal, ptrLocal, field.slotCount)) {
      return false;
    }
    // The record moved out: its owner flag in the field is cleared, so the struct that holds the field never frees
    // the buffer the taken vector owns now.
    if (field.slotCount == 5 && field.structPath == vectorBuiltinStructNormalizedPath()) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 4 * IrSlotBytes);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
    return true;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  return true;
}

// The address a pointer or reference expression holds, stored in `ptrLocal`.
bool emitIndirectPointer(const StorageAccessServices &s,
                         const HirExprView &pointerExpr,
                         int32_t ptrLocal,
                         const LocalMap &localsIn) {
  auto &instructions = instructionsOf(s);
  if (pointerExpr.kind() == HirExprKind::Name) {
    auto it = localsIn.find(pointerExpr.name());
    if (it != localsIn.end() && (it->second.kind == LocalInfo::Kind::Pointer ||
                                 it->second.kind == LocalInfo::Kind::Reference)) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(it->second.index));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
      return true;
    }
  }
  if (!s.emitExpr(pointerExpr, localsIn)) {
    return false;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));
  return true;
}

bool takeFromIndirect(const StorageAccessServices &s,
                      const Access &access,
                      bool isBorrowCall,
                      const LocalMap &localsIn) {
  auto &instructions = instructionsOf(s);
  const int32_t ptrLocal = s.allocTempLocal();
  if (access.pointerExpr == nullptr ||
      !emitIndirectPointer(s, *access.pointerExpr, ptrLocal, localsIn)) {
    return false;
  }
  if (isBorrowCall) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
    return true;
  }
  if (!(access.pointer != nullptr && access.pointer->isFileHandle) &&
      !access.typeInfo.structPath.empty()) {
    StructSlotLayoutInfo layout;
    if (!s.resolveStructSlotLayout(access.typeInfo.structPath, layout)) {
      return false;
    }
    const int32_t destPtrLocal = allocateRecord(s, layout.totalSlots);
    if (!s.emitStructCopyFromPtrs(destPtrLocal, ptrLocal, layout.totalSlots)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
    return true;
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, static_cast<uint64_t>(ptrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  return true;
}

} // namespace

std::optional<bool> tryEmitStorageTakeOrBorrow(const StorageAccessServices &s,
                                               const HirExprView &expr,
                                               const LocalMap &localsIn) {
  if (expr.isMethodCall || !(isSimpleCallName(expr, "take") || isSimpleCallName(expr, "borrow")) ||
      expr.args().size() != 1) {
    return std::nullopt;
  }
  const bool isBorrowCall = isSimpleCallName(expr, "borrow");
  const HirExprView storage = expr.args().front();
  Access access;
  bool resolved = false;
  if (!s.resolveUninitializedStorage(storage, localsIn, access, resolved)) {
    return false;
  }
  if (!resolved) {
    return std::nullopt;
  }
  switch (access.location) {
  case Access::Location::Local:
    return takeFromLocal(s, access, isBorrowCall);
  case Access::Location::Field:
    return takeFromField(s, access, storage, isBorrowCall, localsIn);
  case Access::Location::Indirect:
    return takeFromIndirect(s, access, isBorrowCall, localsIn);
  }
  return std::nullopt;
}

std::optional<bool> tryEmitCallWithBody(const StorageAccessServices &s,
                                        const HirExprView &expr,
                                        const LocalMap &localsIn) {
  if (!((expr.hasBodyArguments || !expr.bodyArguments().empty()) && !isBlockCall(expr))) {
    return std::nullopt;
  }
  auto &instructions = instructionsOf(s);
  HirBuiltExpr callExpr = expr.toExpr();
  callExpr.mutableBodyArguments().clear();
  callExpr.hasBodyArguments = false;
  if (!s.emitExpr(callExpr, localsIn)) {
    return false;
  }
  const int32_t resultLocal = s.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultLocal));
  s.pushFileScope();
  LocalMap blockLocals = localsIn;
  for (const auto &bodyExpr : expr.bodyArguments()) {
    if (!s.emitStatement(bodyExpr, blockLocals)) {
      return false;
    }
  }
  s.emitFileScopeCleanup(s.setupStage.fileScopeStack.back());
  s.popFileScope();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(resultLocal));
  return true;
}

} // namespace primec::ir_lowerer
