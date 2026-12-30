#include "core/IrLowererFunctionEmitter.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "collections/IrLowererOwnedArrayField.h"

#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererMadeStructNames.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

#include <string_view>
#include "primec/support/StdlibCollectionPaths.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

void emitFileCloseIfValid(std::vector<IrInstruction> &instructions, int32_t localIndex) {
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIndex));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpGeI64, 0);
  const size_t jumpSkip = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIndex));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::FileClose, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  const size_t skipIndex = IrLowererFunctionEmitter(instructions).currentPosition();
  patchJumpTarget(instructions, jumpSkip, static_cast<uint64_t>(static_cast<int32_t>(skipIndex)));
}

void emitSetI32Local(std::vector<IrInstruction> &instructions, int32_t localIndex, int32_t value) {
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, static_cast<uint64_t>(value));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(localIndex));
}

int32_t emitClosedFileHandleLocal(std::vector<IrInstruction> &instructions, int32_t &nextLocal) {
  const int32_t localIndex = nextLocal++;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI64, static_cast<uint64_t>(static_cast<int64_t>(-1)));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(localIndex));
  return localIndex;
}

void emitFileScopeCleanup(std::vector<IrInstruction> &instructions, const std::vector<int32_t> &scope) {
  for (auto it = scope.rbegin(); it != scope.rend(); ++it) {
    emitFileCloseIfValid(instructions, *it);
  }
}

void emitAllFileScopeCleanup(std::vector<IrInstruction> &instructions,
                             const std::vector<std::vector<int32_t>> &fileScopeStack) {
  for (auto it = fileScopeStack.rbegin(); it != fileScopeStack.rend(); ++it) {
    emitFileScopeCleanup(instructions, *it);
  }
}

bool emitDestroyHelperFromPtr(
    int32_t valuePtrLocal,
    const std::string &structPath,
    HirDefinitionPtr destroyHelper,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error) {
  if (destroyHelper == nullptr) {
    return true;
  }
  if (structPath.empty()) {
    error = "internal error: destroy helper requires concrete struct path";
    return false;
  }

  LocalMap destroyLocals = localsIn;
  std::string receiverName = "__primec_destroy_slot";
  while (destroyLocals.count(receiverName) > 0) {
    receiverName += "_";
  }

  LocalInfo receiverInfo;
  receiverInfo.index = valuePtrLocal;
  receiverInfo.kind = LocalInfo::Kind::Reference;
  receiverInfo.isMutable = true;
  receiverInfo.structTypeName = structPath;
  destroyLocals.emplace(receiverName, receiverInfo);

  HirBuiltExpr receiverExpr;
  receiverExpr.setKind(HirExprKind::Name);
  receiverExpr.setName(receiverName);
  markLowererMadeStructName(receiverExpr, structPath);

  HirBuiltExpr destroyCallExpr;
  destroyCallExpr.setKind(HirExprKind::Call);
  destroyCallExpr.isMethodCall = true;
  const size_t slash = destroyHelper->fullPath.find_last_of('/');
  destroyCallExpr.setName(slash == std::string::npos ? destroyHelper->fullPath
                                                     : destroyHelper->fullPath.substr(slash + 1));
  destroyCallExpr.mutableArgs().push_back(receiverExpr);
  destroyCallExpr.mutableArgNames().resize(1);

  return emitInlineDefinitionCall(destroyCallExpr, *destroyHelper, destroyLocals, false);
}

bool emitMoveHelperFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &structPath,
    HirDefinitionPtr moveHelper,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error) {
  if (moveHelper == nullptr) {
    error = "internal error: move helper requires concrete helper definition";
    return false;
  }
  if (structPath.empty()) {
    error = "internal error: move helper requires concrete struct path";
    return false;
  }

  LocalMap moveLocals = localsIn;
  std::string receiverName = "__primec_move_dest";
  while (moveLocals.count(receiverName) > 0) {
    receiverName += "_";
  }
  std::string sourceName = "__primec_move_src";
  while (moveLocals.count(sourceName) > 0 || sourceName == receiverName) {
    sourceName += "_";
  }

  LocalInfo receiverInfo;
  receiverInfo.index = destPtrLocal;
  receiverInfo.kind = LocalInfo::Kind::Reference;
  receiverInfo.isMutable = true;
  receiverInfo.structTypeName = structPath;
  moveLocals.emplace(receiverName, receiverInfo);

  LocalInfo sourceInfo;
  sourceInfo.index = srcPtrLocal;
  sourceInfo.kind = LocalInfo::Kind::Reference;
  sourceInfo.isMutable = true;
  sourceInfo.structTypeName = structPath;
  moveLocals.emplace(sourceName, sourceInfo);

  HirBuiltExpr receiverExpr;
  receiverExpr.setKind(HirExprKind::Name);
  receiverExpr.setName(receiverName);
  markLowererMadeStructName(receiverExpr, structPath);

  HirBuiltExpr sourceExpr;
  sourceExpr.setKind(HirExprKind::Name);
  sourceExpr.setName(sourceName);
  markLowererMadeStructName(sourceExpr, structPath);

  HirBuiltExpr moveCallExpr;
  moveCallExpr.setKind(HirExprKind::Call);
  moveCallExpr.isMethodCall = true;
  const size_t slash = moveHelper->fullPath.find_last_of('/');
  moveCallExpr.setName(slash == std::string::npos ? moveHelper->fullPath
                                                  : moveHelper->fullPath.substr(slash + 1));
  moveCallExpr.mutableArgs().push_back(receiverExpr);
  moveCallExpr.mutableArgs().push_back(sourceExpr);
  moveCallExpr.mutableArgNames().resize(2);

  return emitInlineDefinitionCall(moveCallExpr, *moveHelper, moveLocals, false);
}

namespace {

bool isCopyableBuiltinVectorField(const StructSlotFieldInfo &field) {
  return !field.isUninitializedStorage && field.builtinVectorElementKnown && field.slotCount == 5 &&
         field.structPath == vectorBuiltinStructNormalizedPath();
}

// The struct path a copy or destroy of `field` goes through: none for raw `uninitialized<T>` storage.
const std::string &lifecyclePath(const StructSlotFieldInfo &field) {
  static const std::string none;
  return field.isUninitializedStorage ? none : field.structPath;
}

// `withBuiltinVectors` also counts builtin `vector<T>` fields, which a copy gives their own
// buffer and a destroy frees.
bool structNeedsCopyHelpers(
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    int depth,
    bool withBuiltinVectors) {
  if (structPath.empty() || depth > 16) {
    return false;
  }
  if (isNestedBuiltinVectorElementPath(structPath)) {
    return withBuiltinVectors;
  }
  if (findCopyHelper(structPath) != nullptr) {
    return true;
  }
  StructSlotLayoutInfo layout;
  if (!resolveStructSlotLayout(structPath, layout)) {
    return false;
  }
  for (const StructSlotFieldInfo &field : layout.fields) {
    if (withBuiltinVectors && (isCopyableBuiltinVectorField(field) || isOwnedArrayField(field))) {
      return true;
    }
    if (structNeedsCopyHelpers(lifecyclePath(field),
                               findCopyHelper,
                               resolveStructSlotLayout,
                               depth + 1,
                               withBuiltinVectors)) {
      return true;
    }
  }
  // A sum needs what the payload of any of its variants needs.
  for (const SumPayloadLayoutInfo &payload : layout.sumPayloads) {
    if (structNeedsCopyHelpers(payload.lifecyclePath,
                               findCopyHelper,
                               resolveStructSlotLayout,
                               depth + 1,
                               withBuiltinVectors)) {
      return true;
    }
  }
  return false;
}

// Runs `body(payload)` for the payload of the active variant of the sum at `sumPtrLocal` (tag in
// slot 1), for the variants `needs(payload)` holds for.
bool emitForActiveSumPayload(int32_t sumPtrLocal,
                             const std::vector<SumPayloadLayoutInfo> &payloads,
                             std::vector<IrInstruction> &instructions,
                             const std::function<bool(const SumPayloadLayoutInfo &)> &needs,
                             const std::function<bool(const SumPayloadLayoutInfo &)> &body) {
  std::vector<size_t> endJumps;
  for (const SumPayloadLayoutInfo &payload : payloads) {
    if (!needs(payload)) {
      continue;
    }
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, IrSlotBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(payload.tagValue));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI32, 0);
    const size_t nextVariantJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    if (!body(payload)) {
      return false;
    }
    endJumps.push_back(IrLowererFunctionEmitter(instructions).currentPosition());
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    patchJumpToHere(instructions, nextVariantJump);
  }
  for (size_t jumpIndex : endJumps) {
    patchJumpToHere(instructions, jumpIndex);
  }
  return true;
}

// Stores the address of the payload (slot 2) of the sum at `sumPtrLocal` in a new local.
int32_t emitSumPayloadAddress(int32_t sumPtrLocal,
                              const Int32ProviderFn &allocTempLocal,
                              std::vector<IrInstruction> &instructions) {
  const int32_t payloadPtrLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(sumPtrLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI64, static_cast<uint64_t>(2) * IrSlotBytes);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(payloadPtrLocal));
  return payloadPtrLocal;
}

bool emitStructCopyHelpersAtDepth(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error,
    int depth);

// The `array<T>` field at `destFieldPtrLocal` is a slot copy of the one at `srcFieldPtrLocal`: give it a buffer of its
// own, and when the elements need copy code run their copy helpers, element by element.
bool emitOwnedArrayFieldCopyAtDepth(
    int32_t destFieldPtrLocal,
    int32_t srcFieldPtrLocal,
    const StructSlotFieldInfo &field,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error,
    int depth) {
  emitOwnedArrayFieldCopy(instructions,
                          allocTempLocal,
                          destFieldPtrLocal,
                          srcFieldPtrLocal,
                          field.arrayElementSlotCount);
  if (!field.arrayElementNeedsLifecycle) {
    return true;
  }
  return emitOwnedArrayElementLoop(instructions,
                                   allocTempLocal,
                                   destFieldPtrLocal,
                                   srcFieldPtrLocal,
                                   field.arrayElementSlotCount,
                                   [&](int32_t destElementPtrLocal, int32_t srcElementPtrLocal) {
                                     return emitStructCopyHelpersAtDepth(
                                         destElementPtrLocal,
                                         srcElementPtrLocal,
                                         field.arrayElementStructPath,
                                         findCopyHelper,
                                         resolveStructSlotLayout,
                                         allocTempLocal,
                                         instructions,
                                         localsIn,
                                         emitInlineDefinitionCall,
                                         ranHelper,
                                         error,
                                         depth + 1);
                                   });
}

// The record at `destPtrLocal` (count, capacity, data and ownsData in slots 1-4) is a slot copy of
// the one at `srcPtrLocal`, so both name one buffer. Give `dest` a buffer of its own that holds a
// copy of each element (docs/spec/value-lifecycle.md, Copies).
bool emitBuiltinVectorCopyAtDepth(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &elementStructPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error,
    int depth,
    bool packedBytes = false) {
  int32_t elementSlots = 1;
  bool elementNeedsCopy = false;
  if (!elementStructPath.empty()) {
    StructSlotLayoutInfo elementLayout;
    if (!resolveStructSlotLayout(elementStructPath, elementLayout) ||
        elementLayout.totalSlots <= 0) {
      error = "native backend cannot resolve vector element layout: " + elementStructPath;
      return false;
    }
    elementSlots = elementLayout.totalSlots;
    elementNeedsCopy = structNeedsCopyHelpers(
        elementStructPath, findCopyHelper, resolveStructSlotLayout, depth + 1, true);
  }
  auto emit = [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(instructions).emit(op, imm);
  };
  auto pushFieldAddress = [&](int32_t recordPtrLocal, uint64_t slot) {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(recordPtrLocal));
    emit(IrOpcode::PushI64, slot * IrSlotBytes);
    emit(IrOpcode::AddI64, 0);
  };
  auto storeDestField = [&](uint64_t slot, int32_t valueLocal) {
    pushFieldAddress(destPtrLocal, slot);
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valueLocal));
    emit(IrOpcode::StoreIndirect, 0);
    emit(IrOpcode::Pop, 0);
  };
  // The address of slot `indexLocal * stride` in the buffer at `dataLocal`.
  auto pushSlotAddress = [&](int32_t dataLocal, int32_t indexLocal, int32_t strideSlots) {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emit(IrOpcode::PushI32, static_cast<uint64_t>(strideSlots * IrSlotBytesI32));
    emit(IrOpcode::MulI32, 0);
    emit(IrOpcode::AddI64, 0);
  };
  // for (index = 0; index < limit; ++index) body()
  auto emitCountedLoop =
      [&](int32_t indexLocal, int32_t limitLocal, const std::function<bool()> &body) {
        emit(IrOpcode::PushI32, 0);
        emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
        const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
        emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
        emit(IrOpcode::LoadLocal, static_cast<uint64_t>(limitLocal));
        emit(IrOpcode::CmpLtI32, 0);
        const size_t loopExit = IrLowererFunctionEmitter(instructions).currentPosition();
        emit(IrOpcode::JumpIfZero, 0);
        if (!body()) {
          return false;
        }
        emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
        emit(IrOpcode::PushI32, 1);
        emit(IrOpcode::AddI32, 0);
        emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
        emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));
        patchJumpToHere(instructions, loopExit);
        return true;
      };
  const int32_t countLocal = allocTempLocal();
  const int32_t capacityLocal = allocTempLocal();
  const int32_t slotTotalLocal = allocTempLocal();
  const int32_t srcDataLocal = allocTempLocal();
  const int32_t destDataLocal = allocTempLocal();
  const int32_t indexLocal = allocTempLocal();
  const int32_t ownsLocal = allocTempLocal();
  pushFieldAddress(srcPtrLocal, 1);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));
  pushFieldAddress(srcPtrLocal, 3);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcDataLocal));
  // capacity = count, or 1 for an empty vector, so the new buffer is never empty.
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  emit(IrOpcode::PushI32, 0);
  emit(IrOpcode::CmpEqI32, 0);
  emit(IrOpcode::AddI32, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(capacityLocal));
  if (packedBytes && elementStructPath.empty()) {
    // Packed vector<u8> storage counts bytes, not slots.
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
    emit(IrOpcode::HeapAllocBytes, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destDataLocal));
    emit(IrOpcode::PushI32, 1);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ownsLocal));
    storeDestField(2, capacityLocal);
    storeDestField(3, destDataLocal);
    storeDestField(4, ownsLocal);
    return emitCountedLoop(indexLocal, countLocal, [&]() {
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destDataLocal));
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
      emit(IrOpcode::AddI64, 0);
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcDataLocal));
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
      emit(IrOpcode::AddI64, 0);
      emit(IrOpcode::LoadU8, 0);
      emit(IrOpcode::StoreU8, 0);
      emit(IrOpcode::Pop, 0);
      return true;
    });
  }
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(capacityLocal));
  emit(IrOpcode::PushI32, static_cast<uint64_t>(elementSlots));
  emit(IrOpcode::MulI32, 0);
  emit(IrOpcode::HeapAlloc, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destDataLocal));
  emit(IrOpcode::PushI32, 1);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(ownsLocal));
  storeDestField(2, capacityLocal);
  storeDestField(3, destDataLocal);
  storeDestField(4, ownsLocal);
  // Copy the element slots, then run each element's copy helpers on its copy.
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
  emit(IrOpcode::PushI32, static_cast<uint64_t>(elementSlots));
  emit(IrOpcode::MulI32, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(slotTotalLocal));
  if (!emitCountedLoop(indexLocal, slotTotalLocal, [&]() {
        pushSlotAddress(destDataLocal, indexLocal, 1);
        pushSlotAddress(srcDataLocal, indexLocal, 1);
        emit(IrOpcode::LoadIndirect, 0);
        emit(IrOpcode::StoreIndirect, 0);
        emit(IrOpcode::Pop, 0);
        return true;
      })) {
    return false;
  }
  if (!elementNeedsCopy) {
    return true;
  }
  const int32_t elementDestPtrLocal = allocTempLocal();
  const int32_t elementSrcPtrLocal = allocTempLocal();
  return emitCountedLoop(indexLocal, countLocal, [&]() {
    pushSlotAddress(destDataLocal, indexLocal, elementSlots);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(elementDestPtrLocal));
    pushSlotAddress(srcDataLocal, indexLocal, elementSlots);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(elementSrcPtrLocal));
    return emitStructCopyHelpersAtDepth(elementDestPtrLocal,
                                        elementSrcPtrLocal,
                                        elementStructPath,
                                        findCopyHelper,
                                        resolveStructSlotLayout,
                                        allocTempLocal,
                                        instructions,
                                        localsIn,
                                        emitInlineDefinitionCall,
                                        ranHelper,
                                        error,
                                        depth + 1);
  });
}

thread_local OutlinedLifecycleOutliner *activeOutlinedLifecycle = nullptr;

bool structHasCompoundLifecycle(
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    int depth) {
  if (depth > 16) {
    return false;
  }
  StructSlotLayoutInfo layout;
  if (!resolveStructSlotLayout(structPath, layout)) {
    return false;
  }
  if (!layout.sumPayloads.empty()) {
    for (const SumPayloadLayoutInfo &payload : layout.sumPayloads) {
      if (structNeedsCopyHelpers(
              payload.lifecyclePath, findHelper, resolveStructSlotLayout, depth + 1, true)) {
        return true;
      }
    }
  }
  for (const StructSlotFieldInfo &field : layout.fields) {
    if (isCopyableBuiltinVectorField(field) || isOwnedArrayField(field)) {
      return true;
    }
    if (!field.structPath.empty() &&
        structNeedsCopyHelpers(
            field.structPath, findHelper, resolveStructSlotLayout, depth + 1, true)) {
      return true;
    }
  }
  return false;
}

bool emitStructCopyHelpersAtDepth(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error,
    int depth) {
  // A builtin vector element of a builtin vector gets a buffer of its own.
  bool innerPackedBytes = false;
  if (std::string innerElementPath;
      isNestedBuiltinVectorElementPath(structPath, &innerElementPath, &innerPackedBytes)) {
    return emitBuiltinVectorCopyAtDepth(destPtrLocal,
                                        srcPtrLocal,
                                        innerElementPath,
                                        findCopyHelper,
                                        resolveStructSlotLayout,
                                        allocTempLocal,
                                        instructions,
                                        localsIn,
                                        emitInlineDefinitionCall,
                                        ranHelper,
                                        error,
                                        depth + 1,
                                        innerPackedBytes);
  }
  if (activeOutlinedLifecycle != nullptr && activeOutlinedLifecycle->tryEmitCopyCall &&
      structHasCompoundLifecycle(structPath, findCopyHelper, resolveStructSlotLayout, depth) &&
      activeOutlinedLifecycle->tryEmitCopyCall(destPtrLocal, srcPtrLocal, structPath, instructions)) {
    ranHelper = true;
    return true;
  }
  // `dest` starts as a slot copy of `src`. Copy the fields that have helpers of their own first,
  // so a user `Copy` helper starts from a `this` that owns its fields instead of aliasing the
  // source's storage (docs/spec/value-lifecycle.md).
  HirDefinitionPtr copyHelper = findCopyHelper(structPath);
  StructSlotLayoutInfo layout;
  if (depth > 16 || !resolveStructSlotLayout(structPath, layout)) {
    layout.fields.clear();
  }
  for (const StructSlotFieldInfo &field : layout.fields) {
    const bool builtinVector = isCopyableBuiltinVectorField(field);
    const bool ownedArray = isOwnedArrayField(field);
    if (!builtinVector && !ownedArray &&
        !structNeedsCopyHelpers(
            lifecyclePath(field), findCopyHelper, resolveStructSlotLayout, depth + 1, true)) {
      continue;
    }
    const uint64_t offsetBytes = static_cast<uint64_t>(field.slotOffset) * IrSlotBytes;
    const int32_t fieldDestPtrLocal = allocTempLocal();
    const int32_t fieldSrcPtrLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(fieldDestPtrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, offsetBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(fieldSrcPtrLocal));
    if (ownedArray) {
      if (!emitOwnedArrayFieldCopyAtDepth(fieldDestPtrLocal,
                                          fieldSrcPtrLocal,
                                          field,
                                          findCopyHelper,
                                          resolveStructSlotLayout,
                                          allocTempLocal,
                                          instructions,
                                          localsIn,
                                          emitInlineDefinitionCall,
                                          ranHelper,
                                          error,
                                          depth)) {
        return false;
      }
      continue;
    }
    const bool copied =
        builtinVector ? emitBuiltinVectorCopyAtDepth(fieldDestPtrLocal,
                                                     fieldSrcPtrLocal,
                                                     field.builtinVectorElementStructPath,
                                                     findCopyHelper,
                                                     resolveStructSlotLayout,
                                                     allocTempLocal,
                                                     instructions,
                                                     localsIn,
                                                     emitInlineDefinitionCall,
                                                     ranHelper,
                                                     error,
                                                     depth + 1,
                                                     field.valueKind == LocalInfo::ValueKind::UInt8)
                      : emitStructCopyHelpersAtDepth(fieldDestPtrLocal,
                                                     fieldSrcPtrLocal,
                                                     field.structPath,
                                                     findCopyHelper,
                                                     resolveStructSlotLayout,
                                                     allocTempLocal,
                                                     instructions,
                                                     localsIn,
                                                     emitInlineDefinitionCall,
                                                     ranHelper,
                                                     error,
                                                     depth + 1);
    if (!copied) {
      return false;
    }
  }
  // A sum is a slot copy of its source so far: the payload of its active variant gets its own
  // resources.
  if (!emitForActiveSumPayload(
          destPtrLocal,
          layout.sumPayloads,
          instructions,
          [&](const SumPayloadLayoutInfo &payload) {
            return structNeedsCopyHelpers(
                payload.lifecyclePath, findCopyHelper, resolveStructSlotLayout, depth + 1, true);
          },
          [&](const SumPayloadLayoutInfo &payload) {
            const int32_t payloadDestPtrLocal =
                emitSumPayloadAddress(destPtrLocal, allocTempLocal, instructions);
            const int32_t payloadSrcPtrLocal =
                emitSumPayloadAddress(srcPtrLocal, allocTempLocal, instructions);
            return emitStructCopyHelpersAtDepth(payloadDestPtrLocal,
                                                payloadSrcPtrLocal,
                                                payload.lifecyclePath,
                                                findCopyHelper,
                                                resolveStructSlotLayout,
                                                allocTempLocal,
                                                instructions,
                                                localsIn,
                                                emitInlineDefinitionCall,
                                                ranHelper,
                                                error,
                                                depth + 1);
          })) {
    return false;
  }
  if (copyHelper != nullptr) {
    ranHelper = true;
    return emitMoveHelperFromPtrs(destPtrLocal,
                                  srcPtrLocal,
                                  structPath,
                                  copyHelper,
                                  localsIn,
                                  emitInlineDefinitionCall,
                                  error);
  }
  return true;
}

bool emitStructDestroyHelpersAtDepth(
    int32_t valuePtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error,
    int depth);

// Destroys the builtin vector record at `recordPtrLocal` (count, data and ownsData in slots 1, 3
// and 4) when it owns its buffer: destroys each element, frees the buffer and clears ownsData and
// data, so a second destroy of the record is a no-op. A record that does not own its buffer (a
// view, a disarmed temporary) is left alone (docs/spec/value-lifecycle.md).
bool emitBuiltinVectorDestroyAtDepth(
    int32_t recordPtrLocal,
    const std::string &elementStructPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error,
    int depth) {
  int32_t elementSlots = 1;
  bool elementNeedsDestroy = false;
  if (!elementStructPath.empty()) {
    StructSlotLayoutInfo elementLayout;
    if (!resolveStructSlotLayout(elementStructPath, elementLayout) ||
        elementLayout.totalSlots <= 0) {
      error = "native backend cannot resolve vector element layout: " + elementStructPath;
      return false;
    }
    elementSlots = elementLayout.totalSlots;
    elementNeedsDestroy = structNeedsCopyHelpers(
        elementStructPath, findDestroyHelper, resolveStructSlotLayout, depth + 1, true);
  }
  auto emit = [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(instructions).emit(op, imm);
  };
  auto pushFieldAddress = [&](uint64_t slot) {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(recordPtrLocal));
    emit(IrOpcode::PushI64, slot * IrSlotBytes);
    emit(IrOpcode::AddI64, 0);
  };
  auto storeZeroField = [&](uint64_t slot) {
    pushFieldAddress(slot);
    emit(IrOpcode::PushI64, 0);
    emit(IrOpcode::StoreIndirect, 0);
    emit(IrOpcode::Pop, 0);
  };
  const int32_t dataLocal = allocTempLocal();
  // if (ownsData && data != 0) { destroy the elements; free(data) } then ownsData = data = 0
  pushFieldAddress(4);
  emit(IrOpcode::LoadIndirect, 0);
  const size_t skipNotOwned = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(IrOpcode::JumpIfZero, 0);
  pushFieldAddress(3);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dataLocal));
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
  emit(IrOpcode::PushI64, 0);
  emit(IrOpcode::CmpNeI64, 0);
  const size_t skipEmpty = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(IrOpcode::JumpIfZero, 0);
  if (elementNeedsDestroy) {
    const int32_t countLocal = allocTempLocal();
    const int32_t indexLocal = allocTempLocal();
    const int32_t elementPtrLocal = allocTempLocal();
    pushFieldAddress(1);
    emit(IrOpcode::LoadIndirect, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::PushI32, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
    const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(countLocal));
    emit(IrOpcode::CmpLtI32, 0);
    const size_t loopExit = IrLowererFunctionEmitter(instructions).currentPosition();
    emit(IrOpcode::JumpIfZero, 0);
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emit(IrOpcode::PushI32, static_cast<uint64_t>(elementSlots * IrSlotBytesI32));
    emit(IrOpcode::MulI32, 0);
    emit(IrOpcode::AddI64, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(elementPtrLocal));
    if (!emitStructDestroyHelpersAtDepth(elementPtrLocal,
                                         elementStructPath,
                                         findDestroyHelper,
                                         resolveStructSlotLayout,
                                         allocTempLocal,
                                         instructions,
                                         localsIn,
                                         emitInlineDefinitionCall,
                                         error,
                                         depth + 1)) {
      return false;
    }
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emit(IrOpcode::PushI32, 1);
    emit(IrOpcode::AddI32, 0);
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
    emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));
    patchJumpToHere(instructions, loopExit);
  }
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dataLocal));
  emit(IrOpcode::HeapFree, 0);
  patchJumpToHere(instructions, skipEmpty);
  storeZeroField(4);
  storeZeroField(3);
  patchJumpToHere(instructions, skipNotOwned);
  return true;
}

bool emitStructDestroyHelpersAtDepth(
    int32_t valuePtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error,
    int depth) {
  // A builtin vector element of a builtin vector frees its buffer.
  if (std::string innerElementPath;
      isNestedBuiltinVectorElementPath(structPath, &innerElementPath)) {
    return depth > 16 || emitBuiltinVectorDestroyAtDepth(valuePtrLocal,
                                                         innerElementPath,
                                                         findDestroyHelper,
                                                         resolveStructSlotLayout,
                                                         allocTempLocal,
                                                         instructions,
                                                         localsIn,
                                                         emitInlineDefinitionCall,
                                                         error,
                                                         depth + 1);
  }
  if (activeOutlinedLifecycle != nullptr && activeOutlinedLifecycle->tryEmitDestroyCall &&
      structHasCompoundLifecycle(structPath, findDestroyHelper, resolveStructSlotLayout, depth) &&
      activeOutlinedLifecycle->tryEmitDestroyCall(valuePtrLocal, structPath, instructions)) {
    return true;
  }
  // A user `Destroy` helper runs first; the fields it leaves are destroyed after it, last
  // declared first (docs/spec/value-lifecycle.md).
  if (HirDefinitionPtr destroyHelper = findDestroyHelper(structPath);
      destroyHelper != nullptr &&
      !emitDestroyHelperFromPtr(
          valuePtrLocal, structPath, destroyHelper, localsIn, emitInlineDefinitionCall, error)) {
    return false;
  }
  StructSlotLayoutInfo layout;
  if (depth > 16 || !resolveStructSlotLayout(structPath, layout)) {
    return true;
  }
  for (auto fieldIt = layout.fields.rbegin(); fieldIt != layout.fields.rend(); ++fieldIt) {
    const bool builtinVector = isCopyableBuiltinVectorField(*fieldIt);
    const bool ownedArray = isOwnedArrayField(*fieldIt);
    if (!builtinVector && !ownedArray &&
        !structNeedsCopyHelpers(
            lifecyclePath(*fieldIt), findDestroyHelper, resolveStructSlotLayout, depth + 1, true)) {
      continue;
    }
    const int32_t fieldPtrLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(valuePtrLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI64, static_cast<uint64_t>(fieldIt->slotOffset) * IrSlotBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(fieldPtrLocal));
    if (ownedArray) {
      // Elements that need destroy code are destroyed before the buffer goes.
      if (fieldIt->arrayElementNeedsLifecycle &&
          !emitOwnedArrayElementLoop(instructions,
                                     allocTempLocal,
                                     fieldPtrLocal,
                                     -1,
                                     fieldIt->arrayElementSlotCount,
                                     [&](int32_t elementPtrLocal, int32_t) {
                                       return emitStructDestroyHelpersAtDepth(
                                           elementPtrLocal,
                                           fieldIt->arrayElementStructPath,
                                           findDestroyHelper,
                                           resolveStructSlotLayout,
                                           allocTempLocal,
                                           instructions,
                                           localsIn,
                                           emitInlineDefinitionCall,
                                           error,
                                           depth + 1);
                                     })) {
        return false;
      }
      emitOwnedArrayFieldDestroy(instructions, allocTempLocal, fieldPtrLocal);
      continue;
    }
    const bool destroyed =
        builtinVector ? emitBuiltinVectorDestroyAtDepth(fieldPtrLocal,
                                                        fieldIt->builtinVectorElementStructPath,
                                                        findDestroyHelper,
                                                        resolveStructSlotLayout,
                                                        allocTempLocal,
                                                        instructions,
                                                        localsIn,
                                                        emitInlineDefinitionCall,
                                                        error,
                                                        depth + 1)
                      : emitStructDestroyHelpersAtDepth(fieldPtrLocal,
                                                        fieldIt->structPath,
                                                        findDestroyHelper,
                                                        resolveStructSlotLayout,
                                                        allocTempLocal,
                                                        instructions,
                                                        localsIn,
                                                        emitInlineDefinitionCall,
                                                        error,
                                                        depth + 1);
    if (!destroyed) {
      return false;
    }
  }
  // A sum destroys the payload of its active variant.
  return emitForActiveSumPayload(
      valuePtrLocal,
      layout.sumPayloads,
      instructions,
      [&](const SumPayloadLayoutInfo &payload) {
        return structNeedsCopyHelpers(
            payload.lifecyclePath, findDestroyHelper, resolveStructSlotLayout, depth + 1, true);
      },
      [&](const SumPayloadLayoutInfo &payload) {
        return emitStructDestroyHelpersAtDepth(
            emitSumPayloadAddress(valuePtrLocal, allocTempLocal, instructions),
            payload.lifecyclePath,
            findDestroyHelper,
            resolveStructSlotLayout,
            allocTempLocal,
            instructions,
            localsIn,
            emitInlineDefinitionCall,
            error,
            depth + 1);
      });
}

} // namespace

OutlinedLifecycleScope::OutlinedLifecycleScope(OutlinedLifecycleOutliner *outliner)
    : previous_(activeOutlinedLifecycle) {
  activeOutlinedLifecycle = outliner;
}

OutlinedLifecycleScope::~OutlinedLifecycleScope() {
  activeOutlinedLifecycle = previous_;
}

HirDefinitionPtr
findStackDestroyHelper(const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                       const std::string &structPath) {
  for (const char *helperName : {"/DestroyStack", "/Destroy"}) {
    auto helperIt = defMap.find(structPath + helperName);
    if (helperIt == defMap.end() || helperIt->second == nullptr) {
      continue;
    }
    const HirDefinitionView &helper = *helperIt->second;
    return helper.statements.empty() && !helper.returnExpr.has_value() ? nullptr
                                                                       : HirDefinitionPtr(helper);
  }
  return nullptr;
}

bool parameterHasTransform(const HirExprView &param, std::string_view name) {
  for (const HirExprTransformView transform : param.transforms()) {
    if (transform.name == name) {
      return true;
    }
  }
  return false;
}

void emitReleaseDropFlag(const LocalMap &locals,
                         const std::string &name,
                         const std::function<void(IrOpcode, uint64_t)> &emitInstruction) {
  auto localIt = locals.find(name);
  if (localIt != locals.end() && localIt->second.dropFlagLocal >= 0) {
    emitInstruction(IrOpcode::PushI32, 0);
    emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(localIt->second.dropFlagLocal));
  }
}

bool structNeedsDestroyHelpers(
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)>
        &resolveStructSlotLayout) {
  return structNeedsCopyHelpers(structPath, findDestroyHelper, resolveStructSlotLayout, 0, true);
}

bool emitStructDestroyHelpersFromPtr(
    int32_t valuePtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDestroyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error) {
  return emitStructDestroyHelpersAtDepth(valuePtrLocal,
                                         structPath,
                                         findDestroyHelper,
                                         resolveStructSlotLayout,
                                         allocTempLocal,
                                         instructions,
                                         localsIn,
                                         emitInlineDefinitionCall,
                                         error,
                                         0);
}

bool emitStructCopyHelpersFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error) {
  ranHelper = false;
  return emitStructCopyHelpersAtDepth(destPtrLocal,
                                      srcPtrLocal,
                                      structPath,
                                      findCopyHelper,
                                      resolveStructSlotLayout,
                                      allocTempLocal,
                                      instructions,
                                      localsIn,
                                      emitInlineDefinitionCall,
                                      ranHelper,
                                      error,
                                      0);
}

bool emitStructFieldCopyHelpersFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const StructSlotFieldInfo &field,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    bool &ranHelper,
    std::string &error) {
  if (isOwnedArrayField(field)) {
    ranHelper = false;
    return emitOwnedArrayFieldCopyAtDepth(destPtrLocal,
                                          srcPtrLocal,
                                          field,
                                          findCopyHelper,
                                          resolveStructSlotLayout,
                                          allocTempLocal,
                                          instructions,
                                          localsIn,
                                          emitInlineDefinitionCall,
                                          ranHelper,
                                          error,
                                          0);
  }
  if (!isCopyableBuiltinVectorField(field)) {
    return emitStructCopyHelpersFromPtrs(destPtrLocal,
                                         srcPtrLocal,
                                         field.structPath,
                                         findCopyHelper,
                                         resolveStructSlotLayout,
                                         allocTempLocal,
                                         instructions,
                                         localsIn,
                                         emitInlineDefinitionCall,
                                         ranHelper,
                                         error);
  }
  ranHelper = false;
  return emitBuiltinVectorCopyAtDepth(destPtrLocal,
                                      srcPtrLocal,
                                      field.builtinVectorElementStructPath,
                                      findCopyHelper,
                                      resolveStructSlotLayout,
                                      allocTempLocal,
                                      instructions,
                                      localsIn,
                                      emitInlineDefinitionCall,
                                      ranHelper,
                                      error,
                                      0,
                                      field.valueKind == LocalInfo::ValueKind::UInt8);
}

bool emitBuiltinVectorCopyFromPtrs(
    int32_t destPtrLocal,
    int32_t srcPtrLocal,
    const std::string &elementStructPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &localsIn,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error,
    bool packedBytes) {
  bool ranHelper = false;
  return emitBuiltinVectorCopyAtDepth(destPtrLocal,
                                      srcPtrLocal,
                                      elementStructPath,
                                      findCopyHelper,
                                      resolveStructSlotLayout,
                                      allocTempLocal,
                                      instructions,
                                      localsIn,
                                      emitInlineDefinitionCall,
                                      ranHelper,
                                      error,
                                      0,
                                      packedBytes);
}

bool structNeedsCopyHelpersOrVectorCopies(
    const std::string &structPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findCopyHelper,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)>
        &resolveStructSlotLayout) {
  return structNeedsCopyHelpers(structPath, findCopyHelper, resolveStructSlotLayout, 0, true);
}

} // namespace primec::ir_lowerer
