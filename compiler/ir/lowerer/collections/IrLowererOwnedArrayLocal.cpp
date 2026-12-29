#include "core/IrLowererFunctionEmitter.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "flow/IrLowererFlowHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "collections/IrLowererReturnedArray.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/TypeText.h"

namespace primec::ir_lowerer {

namespace {

// A `mut` array local owns a copy of the place it was bound from; a call result that is an owned heap buffer is
// owned by the local it is bound to, `mut` or not.
bool isOwnedArrayLocalBinding(const LocalInfo &info, bool isOwnedCallResult) {
  return (info.isMutable || isOwnedCallResult) && ownedArrayElementSlots(info) > 0;
}

bool isArrayCopySourcePlace(const HirExprView &init,
                            const LocalMap &locals,
                            bool isTemporarySource) {
  if (init.kind() == HirExprKind::Name) {
    const auto sourceIt = locals.find(init.name());
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           (sourceIt->second.structTypeName.empty() ||
            ownedArrayElementSlots(sourceIt->second) > 0);
  }
  return init.kind() == HirExprKind::Call &&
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
    IrLowererFunctionEmitter(instructions).emit(op, static_cast<uint64_t>(imm));
  };
  emit(IrOpcode::LoadLocal, srcPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::LoadLocal, destPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::CmpNeI32, 0);
  const size_t skipMismatch = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(IrOpcode::JumpIfZero, 0);
  emitCountMismatch();
  patchJumpToHere(instructions, skipMismatch);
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
  const size_t loopStart = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(IrOpcode::LoadLocal, indexLocal);
  emit(IrOpcode::LoadLocal, totalLocal);
  emit(IrOpcode::CmpLtI32, 0);
  const size_t loopExit = IrLowererFunctionEmitter(instructions).currentPosition();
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
  patchJumpToHere(instructions, loopExit);
}

// Stores the address of local `index` in a new temporary and returns it: the element loops take the address of the
// slot holding an array's pointer.
int32_t storeLocalAddress(std::vector<IrInstruction> &instructions,
                          const Int32ProviderFn &allocTempLocal,
                          int32_t index) {
  const int32_t addressLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(index));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(addressLocal));
  return addressLocal;
}

void storeFlag(std::vector<IrInstruction> &instructions,
               int32_t flagLocal,
               OwnedArrayLocalFlag flag) {
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, static_cast<uint64_t>(flag));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(flagLocal));
}

// Runs the copy code of each element of the array `destLocal` points to, whose slots were copied from the array
// `srcLocal` points to.
bool emitElementCopies(std::vector<IrInstruction> &instructions,
                       const Int32ProviderFn &allocTempLocal,
                       int32_t destLocal,
                       int32_t srcLocal,
                       int32_t elementSlots,
                       const OwnedArrayElementHelpers &helpers) {
  const int32_t destAddressLocal = storeLocalAddress(instructions, allocTempLocal, destLocal);
  const int32_t srcAddressLocal = storeLocalAddress(instructions, allocTempLocal, srcLocal);
  return emitOwnedArrayElementLoop(instructions,
                                   allocTempLocal,
                                   destAddressLocal,
                                   srcAddressLocal,
                                   elementSlots,
                                   helpers.copyElement);
}

bool emitElementDestroys(std::vector<IrInstruction> &instructions,
                         const Int32ProviderFn &allocTempLocal,
                         int32_t arrayLocal,
                         int32_t elementSlots,
                         const OwnedArrayElementHelpers &helpers) {
  const int32_t addressLocal = storeLocalAddress(instructions, allocTempLocal, arrayLocal);
  return emitOwnedArrayElementLoop(
      instructions,
      allocTempLocal,
      addressLocal,
      -1,
      elementSlots,
      [&](int32_t elementPtrLocal, int32_t) { return helpers.destroyElement(elementPtrLocal); });
}

} // namespace

int32_t ownedArrayElementSlots(const LocalInfo &info) {
  if (info.kind != LocalInfo::Kind::Array || info.isArgsPack) {
    return 0;
  }
  // A struct element: `structTypeName` does not name it, and a struct living as an array local has field counts.
  if ((info.arrayStructElementsArePlain || !info.arrayElementLifecyclePath.empty()) &&
      info.vectorStructElementSlotCount > 0 && info.structFieldCount == 0) {
    return info.vectorStructElementSlotCount;
  }
  return info.structTypeName.empty() && info.valueKind != LocalInfo::ValueKind::Unknown ? 1 : 0;
}

bool isOwnedArrayAssignTarget(const LocalInfo &info) {
  return info.isMutable && ownedArrayElementSlots(info) > 0;
}

bool emitOwnedArrayLocalAssign(const LocalInfo &target,
                               const HirExprView &rhs,
                               const LocalMap &locals,
                               const ExprLocalsPredicateFn &emitExpr,
                               std::vector<IrInstruction> &instructions,
                               const Int32ProviderFn &allocTempLocal,
                               const ActionFn &emitCountMismatch) {
  if (!emitExpr(rhs, locals)) {
    return false;
  }
  const int32_t srcPtrLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  const int32_t elementSlots = ownedArrayElementSlots(target);
  if (target.dropFlagLocal < 0) {
    // A `mut` array parameter borrows the caller's array: the new elements are copied into it, so the caller sees
    // them and a later write through the parameter never reaches the source.
    const int32_t destPtrLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(target.index));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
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
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(target.index));
  return true;
}

bool emitOwnedArrayLocalElementsAssign(std::vector<IrInstruction> &instructions,
                                       const Int32ProviderFn &allocTempLocal,
                                       int32_t localIndex,
                                       int32_t dropFlagLocal,
                                       int32_t srcPtrLocal,
                                       const HirExprView &rhs,
                                       const LocalMap &locals,
                                       int32_t elementSlots,
                                       const OwnedArrayElementHelpers &helpers,
                                       const ActionFn &emitCountMismatch) {
  auto emit = [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(instructions).emit(op, imm);
  };
  const bool literal = isArrayLiteralExpr(rhs);
  if (dropFlagLocal < 0) {
    // A `mut` parameter: the caller's elements are destroyed and the new ones copied in (a literal's elements are
    // taken over). Assigning the array to itself changes nothing.
    const int32_t destPtrLocal = allocTempLocal();
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIndex));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destPtrLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
    emit(IrOpcode::CmpNeI64, 0);
    const size_t skipSelf = IrLowererFunctionEmitter(instructions).currentPosition();
    emit(IrOpcode::JumpIfZero, 0);
    if (!emitElementDestroys(instructions, allocTempLocal, destPtrLocal, elementSlots, helpers)) {
      return false;
    }
    emitArrayElementsCopyInPlace(
        instructions, allocTempLocal, destPtrLocal, srcPtrLocal, elementSlots, emitCountMismatch);
    if (!literal &&
        !emitElementCopies(
            instructions, allocTempLocal, destPtrLocal, srcPtrLocal, elementSlots, helpers)) {
      return false;
    }
    patchJumpToHere(instructions, skipSelf);
    return true;
  }
  // The source is read before the old elements go: `a = a` copies, then destroys the old elements.
  const bool copiesPlace = isArrayCopySourcePlace(rhs, locals, false);
  const int32_t oldBufferLocal = allocTempLocal();
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIndex));
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(oldBufferLocal));
  if (copiesPlace) {
    const int32_t destAddressLocal = storeLocalAddress(instructions, allocTempLocal, localIndex);
    emitOwnedArrayClone(instructions, allocTempLocal, destAddressLocal, srcPtrLocal, elementSlots);
    if (!emitElementCopies(
            instructions, allocTempLocal, localIndex, srcPtrLocal, elementSlots, helpers)) {
      return false;
    }
  } else {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(localIndex));
  }
  if (!emitOwnedArrayLocalRelease(
          instructions, allocTempLocal, oldBufferLocal, dropFlagLocal, elementSlots, &helpers)) {
    return false;
  }
  storeFlag(instructions,
            dropFlagLocal,
            copiesPlace ? OwnedArrayLocalFlag::Buffer
                        : (literal ? OwnedArrayLocalFlag::Elements : OwnedArrayLocalFlag::None));
  return true;
}

bool emitOwnedArrayLocalRelease(std::vector<IrInstruction> &instructions,
                                const Int32ProviderFn &allocTempLocal,
                                int32_t bufferLocal,
                                int32_t dropFlagLocal,
                                int32_t elementSlots,
                                const OwnedArrayElementHelpers *helpers) {
  auto emit = [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(instructions).emit(op, imm);
  };
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dropFlagLocal));
  const size_t skipAll = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(IrOpcode::JumpIfZero, 0);
  if (helpers != nullptr &&
      !emitElementDestroys(instructions, allocTempLocal, bufferLocal, elementSlots, *helpers)) {
    return false;
  }
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dropFlagLocal));
  emit(IrOpcode::PushI32, static_cast<uint64_t>(OwnedArrayLocalFlag::Buffer));
  emit(IrOpcode::CmpEqI32, 0);
  const size_t skipFree = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(IrOpcode::JumpIfZero, 0);
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufferLocal));
  emit(IrOpcode::HeapFree, 0);
  patchJumpToHere(instructions, skipFree);
  patchJumpToHere(instructions, skipAll);
  return true;
}

OwnedArrayElementHelpers makeOwnedArrayElementHelpers(
    const std::string &elementPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &locals,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error) {
  const std::function<HirDefinitionPtr(const std::string &)> findCopyHelper =
      [&defMap](const std::string &path) -> HirDefinitionPtr {
    const auto helperIt = defMap.find(path + "/Copy");
    return helperIt == defMap.end() ? nullptr : helperIt->second;
  };
  const std::function<HirDefinitionPtr(const std::string &)> findDestroyHelper =
      [&defMap](const std::string &path) { return findStackDestroyHelper(defMap, path); };
  return OwnedArrayElementHelpers{
      [=, &instructions, &locals, &error](int32_t destElementPtrLocal, int32_t srcElementPtrLocal) {
        bool ranHelper = false;
        return emitStructCopyHelpersFromPtrs(destElementPtrLocal,
                                             srcElementPtrLocal,
                                             elementPath,
                                             findCopyHelper,
                                             resolveLayout,
                                             allocTempLocal,
                                             instructions,
                                             locals,
                                             emitInlineDefinitionCall,
                                             ranHelper,
                                             error);
      },
      [=, &instructions, &locals, &error](int32_t elementPtrLocal) {
        return emitStructDestroyHelpersFromPtr(elementPtrLocal,
                                               elementPath,
                                               findDestroyHelper,
                                               resolveLayout,
                                               allocTempLocal,
                                               instructions,
                                               locals,
                                               emitInlineDefinitionCall,
                                               error);
      }};
}

bool isScalarStructPlaceSource(const HirExprView &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource) {
  if (init.kind() == HirExprKind::Name) {
    const auto sourceIt = locals.find(init.name());
    return sourceIt != locals.end() && sourceIt->second.kind == LocalInfo::Kind::Array &&
           sourceIt->second.structTypeName == structTypeName;
  }
  const bool isFieldPlace =
      init.kind() == HirExprKind::Call && init.isFieldAccess && init.args().size() == 1;
  return (isElementAccessCopySourceExpr(init) || isFieldPlace) && !isTemporarySource;
}

void bindOwnedArrayLocal(
    LocalInfo &info,
    const HirExprView &init,
    const LocalMap &locals,
    bool isTemporarySource,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage) {
  HirDefinitionPtr initCallee = init.kind() == HirExprKind::Call && !init.isMethodCall
                                    ? resolveDefinitionCall(init)
                                    : nullptr;
  const int32_t callResultFlagLocal =
      returnedArrayOwnedFlag(setupStage.returnedArrayResult, initCallee);
  // Elements whose copy or destroy runs code: a copy runs it per element, and a binding of a literal owns the
  // literal's elements.
  const bool elementsNeedLifecycle = !info.arrayElementLifecyclePath.empty() &&
                                     ownedArrayElementSlots(info) > 0 &&
                                     static_cast<bool>(setupStage.ownedArrayElementHelpers);
  const bool ownsLiteralElements = elementsNeedLifecycle && isArrayLiteralExpr(init);
  if ((!isOwnedArrayLocalBinding(info, callResultFlagLocal >= 0) && !ownsLiteralElements) ||
      setupStage.fileScopeStack.empty()) {
    return;
  }
  if (callResultFlagLocal >= 0) {
    // The flag of the call's expansion says whether the result is a heap buffer; the local owns it from here on.
    info.dropFlagLocal = callResultFlagLocal;
    if (info.isMutable) {
      // A result that owns nothing views the caller's array or a frame array: the `mut` local gets a copy of its
      // own, its elements copied by their copy code.
      if (elementsNeedLifecycle) {
        const OwnedArrayElementHelpers helpers =
            setupStage.ownedArrayElementHelpers(info.arrayElementLifecyclePath, locals);
        (void)emitReturnedArrayMutCopy(instructions,
                                       allocTempLocal,
                                       info.index,
                                       callResultFlagLocal,
                                       ownedArrayElementSlots(info),
                                       &helpers);
      } else {
        (void)emitReturnedArrayMutCopy(instructions,
                                       allocTempLocal,
                                       info.index,
                                       callResultFlagLocal,
                                       ownedArrayElementSlots(info));
      }
    }
  } else {
    const int32_t elementSlots = ownedArrayElementSlots(info);
    const bool copySource =
        info.isMutable && isArrayCopySourcePlace(init, locals, isTemporarySource);
    const bool copiesElements = elementsNeedLifecycle && copySource;
    const int32_t srcPtrLocal = copiesElements ? allocTempLocal() : -1;
    if (copiesElements) {
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(info.index));
      IrLowererFunctionEmitter(instructions)
          .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
    }
    info.dropFlagLocal =
        emitOwnedArrayLocalInit(instructions, allocTempLocal, info.index, copySource, elementSlots);
    if (copiesElements) {
      const OwnedArrayElementHelpers helpers =
          setupStage.ownedArrayElementHelpers(info.arrayElementLifecyclePath, locals);
      (void)emitElementCopies(
          instructions, allocTempLocal, info.index, srcPtrLocal, elementSlots, helpers);
    } else if (ownsLiteralElements) {
      storeFlag(instructions, info.dropFlagLocal, OwnedArrayLocalFlag::Elements);
    }
  }
  LowerSetupStageState::DropEntry entry{info.index, info.dropFlagLocal, std::string{}};
  entry.ownedArrayBuffer = true;
  if (elementsNeedLifecycle) {
    entry.ownedArrayElementPath = info.arrayElementLifecyclePath;
  }
  setupStage.dropEntries.push_back(std::move(entry));
  setupStage.fileScopeStack.back().push_back(-static_cast<int32_t>(setupStage.dropEntries.size()));
}

void applyArrayParameterElementInfo(
    LocalInfo &info,
    const HirExprView &param,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition) {
  if (info.kind != LocalInfo::Kind::Array || info.isArgsPack ||
      info.valueKind != LocalInfo::ValueKind::Unknown || info.structFieldCount != 0 ||
      (!info.structTypeName.empty() && !isCollectionVectorTypeText(info.structTypeName))) {
    return;
  }
  const std::string_view arrayTypeName =
      collection_helpers::formatCollectionFamily(collection_helpers::CollectionFamily::Array)
          .substr(1);
  for (const HirExprTransformView transform : param.transforms()) {
    if (transform.templateArgs.size() != 1 ||
        normalizeCollectionBindingTypeName(transform.name) != arrayTypeName) {
      continue;
    }
    std::string elementPath;
    StructSlotLayoutInfo elementLayout;
    if (!resolveStructTypeName(trimTemplateTypeText(transform.templateArgs.front()),
                               param.namespacePrefix(),
                               elementPath) ||
        !resolveLayout(elementPath, elementLayout) || elementLayout.totalSlots <= 0) {
      return;
    }
    info.structTypeName.clear();
    info.vectorStructElementSlotCount = elementLayout.totalSlots;
    info.arrayStructElementsArePlain =
        !arrayElementNeedsLifecycleCode(elementPath, resolveLayout, hasDefinition);
    info.arrayElementLifecyclePath = info.arrayStructElementsArePlain ? std::string{} : elementPath;
    return;
  }
}

void bindArrayCopyParameter(
    LocalInfo &info,
    const HirExprView &arg,
    const LocalMap &callerLocals,
    bool isTemporaryArgument,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage) {
  // The copy is the callee's own, as a `mut` binding from a place is; a read-only `copy` parameter still owns it.
  LocalInfo owned = info;
  owned.isMutable = true;
  bindOwnedArrayLocal(owned,
                      arg,
                      callerLocals,
                      isTemporaryArgument,
                      resolveDefinitionCall,
                      instructions,
                      allocTempLocal,
                      setupStage);
  info.dropFlagLocal = owned.dropFlagLocal;
}

} // namespace primec::ir_lowerer
