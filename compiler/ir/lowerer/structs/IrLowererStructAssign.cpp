#include "core/IrLowererFunctionEmitter.h"
#include "structs/IrLowererStructAssign.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "collections/IrLowererReturnedArray.h"

namespace primec::ir_lowerer {

namespace {

using DropEntry = LowerSetupStageState::DropEntry;

HirDefinitionPtr findCopyHelper(const StructAssignServices &services, const std::string &path) {
  auto helperIt = services.defMap.find(path + "/Copy");
  if (helperIt != services.defMap.end() && helperIt->second != nullptr) {
    return helperIt->second;
  }
  return nullptr;
}

HirDefinitionPtr findDestroyHelper(const StructAssignServices &services, const std::string &path) {
  return findStackDestroyHelper(services.defMap, path);
}

void emit(const StructAssignServices &services, IrOpcode op, uint64_t imm) {
  IrLowererFunctionEmitter(services.setupStage.function.instructions).emit(op, imm);
}

// Copies the `slotCount` slots `srcPtrLocal` points at into a hidden record and leaves a pointer to the record in
// `newPtrLocal`, so the source is read once before anything the assignment destroys.
bool stageCopyOfSource(const StructAssignServices &services,
                       int32_t srcPtrLocal,
                       int32_t slotCount,
                       int32_t &newPtrLocal) {
  int32_t &nextLocal = services.setupStage.nextLocal;
  const int32_t newBaseLocal = nextLocal;
  nextLocal += slotCount;
  if (!services.emitStructCopySlots(newBaseLocal, srcPtrLocal, slotCount)) {
    return false;
  }
  newPtrLocal = services.allocTempLocal();
  emit(services, IrOpcode::AddressOfLocal, static_cast<uint64_t>(newBaseLocal));
  emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(newPtrLocal));
  return true;
}

// Whether the value `rhsExpr` makes is a fresh builtin vector, which the assignment takes over instead of copying.
bool isFreshVectorSource(const StructAssignServices &services,
                         const HirExprView &rhsExpr,
                         const LocalMap &locals) {
  return isFreshBuiltinVectorExpr(rhsExpr,
                                  makeCallOrMethodResolver(services.resolveDefinitionCall,
                                                           services.resolveMethodCallDefinition,
                                                           locals),
                                  &services.setupStage.inferredVectorResults);
}

// A builtin vector local that owns its record (`destPtrLocal` is the local holding the record pointer): a fresh
// vector is taken over, a place is copied with a buffer of its own first (so `kept = kept` stays valid), then the
// vector the local held is destroyed.
bool assignOwnedArrayLocal(const StructAssignServices &services,
                           const LocalMap &locals,
                           int32_t destPtrLocal,
                           int32_t srcPtrLocal,
                           int32_t slotCount,
                           const std::string &structPath,
                           const HirExprView &rhsExpr,
                           int32_t destDropFlagLocal) {
  const std::string_view prefix = OwnedArrayLocalAssignPath;
  return emitOwnedArrayLocalElementsAssign(
      services.setupStage.function.instructions,
      services.allocTempLocal,
      destPtrLocal,
      destDropFlagLocal,
      srcPtrLocal,
      rhsExpr,
      locals,
      slotCount,
      services.setupStage.ownedArrayElementHelpers(structPath.substr(prefix.size()), locals),
      [&]() { services.emitArrayIndexOutOfBounds(); });
}

bool assignOwnedArrayField(const StructAssignServices &services,
                           const LocalMap &locals,
                           int32_t destPtrLocal,
                           int32_t srcPtrLocal,
                           int32_t slotCount,
                           const std::string &structPath,
                           const HirExprView &rhsExpr) {
  const std::string_view prefix = OwnedArrayFieldAssignPath;
  // An element struct whose copy or destroy runs code gets its helpers run per element.
  const std::string elementPath = structPath.substr(prefix.size());
  const OwnedArrayElementHelpers elementHelpers =
      services.setupStage.ownedArrayElementHelpers(elementPath, locals);
  const bool elementsNeedLifecycle =
      !elementPath.empty() &&
      arrayElementNeedsLifecycleCode(
          elementPath,
          [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            return services.resolveStructSlotLayout(path, layoutOut);
          },
          [&](const std::string &path) { return services.defMap.count(path) > 0; });
  return emitOwnedArrayFieldAssign(services.setupStage.function.instructions,
                                   services.allocTempLocal,
                                   services.setupStage.returnedArrayResult,
                                   rhsExpr,
                                   services.resolveDefinitionCall,
                                   destPtrLocal,
                                   srcPtrLocal,
                                   slotCount,
                                   elementsNeedLifecycle ? &elementHelpers : nullptr);
}

// A builtin vector field: its record is replaced where it is, as for a mutable borrow of a vector local.
bool assignBuiltinVectorField(const StructAssignServices &services,
                              const LocalMap &locals,
                              int32_t destPtrLocal,
                              int32_t srcPtrLocal,
                              int32_t slotCount,
                              const std::string &structPath,
                              const HirExprView &rhsExpr) {
  const std::string_view prefix = BuiltinVectorFieldAssignPath;
  const std::string fieldPath = structPath.substr(prefix.size());
  const size_t fieldSplit = fieldPath.find_last_of('/');
  StructSlotFieldInfo fieldInfo;
  if (fieldSplit == std::string::npos ||
      !services.resolveStructFieldSlot(
          fieldPath.substr(0, fieldSplit), fieldPath.substr(fieldSplit + 1), fieldInfo) ||
      !fieldInfo.builtinVectorElementKnown) {
    // An element type that is not known keeps sharing the buffer, as a struct copy does.
    return services.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
  }
  const auto resolveLayout = [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
    return services.resolveStructSlotLayout(path, layoutOut);
  };
  const auto findDestroy = [&](const std::string &path) {
    return findDestroyHelper(services, path);
  };
  const auto findCopy = [&](const std::string &path) { return findCopyHelper(services, path); };
  const std::string &elementPath = fieldInfo.builtinVectorElementStructPath;
  DropEntry entry{destPtrLocal, -1, std::string{}};
  StructSlotLayoutInfo elementLayout;
  entry.builtinVectorElementSlots =
      !elementPath.empty() && resolveLayout(elementPath, elementLayout)
          ? std::max<int32_t>(1, elementLayout.totalSlots)
          : 1;
  entry.builtinVectorElementCopyPath = elementPath;
  if (!elementPath.empty() && structNeedsDestroyHelpers(elementPath, findDestroy, resolveLayout)) {
    entry.structPath = elementPath;
  }
  int32_t newPtrLocal = 0;
  if (!stageCopyOfSource(services, srcPtrLocal, slotCount, newPtrLocal)) {
    return false;
  }
  // A temporary or a moved local is taken over; a place is copied first, so `this.items = this.items` stays valid.
  if (!isSimpleCallName(rhsExpr, "move") && !isFreshVectorSource(services, rhsExpr, locals) &&
      !emitBuiltinVectorCopyFromPtrs(newPtrLocal,
                                     srcPtrLocal,
                                     elementPath,
                                     findCopy,
                                     resolveLayout,
                                     services.allocTempLocal,
                                     services.setupStage.function.instructions,
                                     locals,
                                     services.emitInlineDefinitionCall,
                                     services.error,
                                     fieldInfo.valueKind == LocalInfo::ValueKind::UInt8)) {
    return false;
  }
  if (!services.emitBuiltinVectorDrop(entry)) {
    return false;
  }
  return services.emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount);
}

// The local of `locals` that holds the vector record `destPtrLocal` and knows its element copy path, or null.
const LocalInfo *findTargetVectorLocal(const LocalMap &locals, int32_t destPtrLocal) {
  for (const auto &[localName, localInfo] : locals) {
    if (localInfo.index == destPtrLocal && localInfo.kind == LocalInfo::Kind::Vector &&
        localInfo.vectorElementLifecyclePath.has_value()) {
      return &localInfo;
    }
  }
  return nullptr;
}

enum class MovedVectorKind { NotMoved, TakenOver, MovedIntoItself };

// `move(other)` of a local that owns its vector hands the record over (the move released the local's drop flag):
// nothing is copied. Moving the target into itself keeps it.
MovedVectorKind classifyMovedVector(const HirExprView &rhsExpr,
                                    const LocalMap &locals,
                                    int32_t destPtrLocal,
                                    int32_t destDropFlagLocal) {
  if (isSimpleCallName(rhsExpr, "move") && rhsExpr.args().size() == 1 &&
      rhsExpr.args().front().kind() == HirExprKind::Name) {
    const auto movedIt = locals.find(rhsExpr.args().front().name());
    if (movedIt != locals.end() && movedIt->second.kind == LocalInfo::Kind::Vector &&
        movedIt->second.dropFlagLocal >= 0) {
      if (movedIt->second.index == destPtrLocal && destDropFlagLocal >= 0) {
        return MovedVectorKind::MovedIntoItself;
      }
      return movedIt->second.index != destPtrLocal ? MovedVectorKind::TakenOver
                                                   : MovedVectorKind::NotMoved;
    }
  }
  return MovedVectorKind::NotMoved;
}

// The target is a builtin vector local; its element type comes from its binding, and a vector whose element copy is
// not known is only repointed.
bool assignBuiltinVectorLocal(const StructAssignServices &services,
                              const LocalMap &locals,
                              int32_t destPtrLocal,
                              int32_t srcPtrLocal,
                              int32_t slotCount,
                              const HirExprView &rhsExpr,
                              int32_t destDropFlagLocal) {
  const LocalInfo *targetInfo = findTargetVectorLocal(locals, destPtrLocal);
  if (targetInfo == nullptr) {
    emit(services, IrOpcode::LoadLocal, static_cast<uint64_t>(srcPtrLocal));
    emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
    return true;
  }
  const MovedVectorKind moved =
      classifyMovedVector(rhsExpr, locals, destPtrLocal, destDropFlagLocal);
  if (moved == MovedVectorKind::MovedIntoItself) {
    emit(services, IrOpcode::PushI32, 1);
    emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
    return true;
  }
  const bool takesOverMovedLocal = moved == MovedVectorKind::TakenOver;
  const auto resolveLayout = [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
    return services.resolveStructSlotLayout(path, layoutOut);
  };
  const auto findDestroy = [&](const std::string &path) {
    return findDestroyHelper(services, path);
  };
  const auto findCopy = [&](const std::string &path) { return findCopyHelper(services, path); };
  std::vector<IrInstruction> &instructions = services.setupStage.function.instructions;
  DropEntry entry{destPtrLocal, destDropFlagLocal, std::string{}};
  entry.builtinVectorElementSlots = std::max<int32_t>(1, targetInfo->vectorStructElementSlotCount);
  entry.builtinVectorElementCopyPath = targetInfo->vectorElementLifecyclePath;
  if (!entry.builtinVectorElementCopyPath->empty() &&
      structNeedsDestroyHelpers(*entry.builtinVectorElementCopyPath, findDestroy, resolveLayout)) {
    entry.structPath = *entry.builtinVectorElementCopyPath;
  }
  int32_t newPtrLocal = 0;
  if (!stageCopyOfSource(services, srcPtrLocal, slotCount, newPtrLocal)) {
    return false;
  }
  if (!takesOverMovedLocal && !isFreshVectorSource(services, rhsExpr, locals) &&
      !emitBuiltinVectorCopyFromPtrs(newPtrLocal,
                                     srcPtrLocal,
                                     *entry.builtinVectorElementCopyPath,
                                     findCopy,
                                     resolveLayout,
                                     services.allocTempLocal,
                                     instructions,
                                     locals,
                                     services.emitInlineDefinitionCall,
                                     services.error,
                                     targetInfo->valueKind == LocalInfo::ValueKind::UInt8)) {
    return false;
  }
  if (destDropFlagLocal < 0) {
    // A mutable borrow (a `mut` parameter given a place): the owner's record is replaced where it is, so the owner
    // sees and later destroys the new vector.
    if (!services.emitBuiltinVectorDrop(entry)) {
      return false;
    }
    return services.emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount);
  }
  emit(services, IrOpcode::LoadLocal, static_cast<uint64_t>(destDropFlagLocal));
  const size_t skipJump = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(services, IrOpcode::JumpIfZero, 0);
  if (!services.emitBuiltinVectorDrop(entry)) {
    return false;
  }
  patchJumpToHere(instructions, skipJump);
  // The record the local holds from here on: not the temporary above, which the next run of this assignment
  // overwrites before the old vector is destroyed.
  int32_t &nextLocal = services.setupStage.nextLocal;
  const int32_t homeBaseLocal = nextLocal;
  nextLocal += slotCount;
  const int32_t homePtrLocal = services.allocTempLocal();
  emit(services, IrOpcode::AddressOfLocal, static_cast<uint64_t>(homeBaseLocal));
  emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(homePtrLocal));
  if (!services.emitStructCopyFromPtrs(homePtrLocal, newPtrLocal, slotCount)) {
    return false;
  }
  emit(services, IrOpcode::LoadLocal, static_cast<uint64_t>(homePtrLocal));
  emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
  emit(services, IrOpcode::PushI32, 1);
  emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
  return true;
}

// A sum local that owns its payload: the new value is taken over from a temporary or copied from a place first (so
// `held = held` stays valid), then the payload the local held is destroyed.
bool assignOwningSum(const StructAssignServices &services,
                     const LocalMap &locals,
                     const HirDefinitionView &sumDef,
                     int32_t destPtrLocal,
                     int32_t srcPtrLocal,
                     int32_t slotCount,
                     const HirExprView &rhsExpr,
                     int32_t destDropFlagLocal) {
  std::vector<IrInstruction> &instructions = services.setupStage.function.instructions;
  int32_t newPtrLocal = 0;
  if (!stageCopyOfSource(services, srcPtrLocal, slotCount, newPtrLocal)) {
    return false;
  }
  if (!services.isTemporaryStructCopySource(rhsExpr, locals) &&
      !services.sumHelpers.emitActiveSumPayloadCopyFromSumPtrs(
          sumDef, newPtrLocal, srcPtrLocal, locals)) {
    return false;
  }
  emit(services, IrOpcode::LoadLocal, static_cast<uint64_t>(destDropFlagLocal));
  const size_t skipJump = IrLowererFunctionEmitter(instructions).currentPosition();
  emit(services, IrOpcode::JumpIfZero, 0);
  if (!services.sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(sumDef, destPtrLocal, locals)) {
    return false;
  }
  patchJumpToHere(instructions, skipJump);
  if (!services.emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount)) {
    return false;
  }
  emit(services, IrOpcode::PushI32, 1);
  emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
  return true;
}

// Any other struct: copied slot by slot when it has no copy or destroy helpers; otherwise the new value is copied
// first (so assigning a value to itself stays valid), then the old one is destroyed and the copy installed.
bool assignStruct(const StructAssignServices &services,
                  const LocalMap &locals,
                  int32_t destPtrLocal,
                  int32_t srcPtrLocal,
                  int32_t slotCount,
                  const std::string &structPath,
                  const HirExprView &rhsExpr,
                  int32_t destDropFlagLocal) {
  const auto resolveLayout = [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
    return services.resolveStructSlotLayout(path, layoutOut);
  };
  const auto findDestroy = [&](const std::string &path) {
    return findDestroyHelper(services, path);
  };
  const auto findCopy = [&](const std::string &path) { return findCopyHelper(services, path); };
  std::vector<IrInstruction> &instructions = services.setupStage.function.instructions;
  const bool needsDestroy = structNeedsDestroyHelpers(structPath, findDestroy, resolveLayout);
  const bool needsCopy = structNeedsCopyHelpersOrVectorCopies(structPath, findCopy, resolveLayout);
  if (!needsDestroy && !needsCopy) {
    return services.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
  }
  int32_t newPtrLocal = 0;
  if (!stageCopyOfSource(services, srcPtrLocal, slotCount, newPtrLocal)) {
    return false;
  }
  const auto emitInstruction = [&](IrOpcode op, uint64_t imm) { emit(services, op, imm); };
  if (services.isTemporaryStructCopySource(rhsExpr, locals)) {
    emitDisarmTemporaryStructAfterCopy(emitInstruction, srcPtrLocal, structPath);
  } else {
    bool ranCopyHelper = false;
    if (!emitStructCopyHelpersFromPtrs(newPtrLocal,
                                       srcPtrLocal,
                                       structPath,
                                       findCopy,
                                       resolveLayout,
                                       services.allocTempLocal,
                                       instructions,
                                       locals,
                                       services.emitInlineDefinitionCall,
                                       ranCopyHelper,
                                       services.error)) {
      return false;
    }
  }
  if (needsDestroy) {
    size_t skipJump = 0;
    if (destDropFlagLocal >= 0) {
      emit(services, IrOpcode::LoadLocal, static_cast<uint64_t>(destDropFlagLocal));
      skipJump = IrLowererFunctionEmitter(instructions).currentPosition();
      emit(services, IrOpcode::JumpIfZero, 0);
    }
    if (!emitStructDestroyHelpersFromPtr(destPtrLocal,
                                         structPath,
                                         findDestroy,
                                         resolveLayout,
                                         services.allocTempLocal,
                                         instructions,
                                         locals,
                                         services.emitInlineDefinitionCall,
                                         services.error)) {
      return false;
    }
    if (destDropFlagLocal >= 0) {
      patchJumpToHere(instructions, skipJump);
    }
  }
  if (!services.emitStructCopyFromPtrs(destPtrLocal, newPtrLocal, slotCount)) {
    return false;
  }
  if (destDropFlagLocal >= 0) {
    emit(services, IrOpcode::PushI32, 1);
    emit(services, IrOpcode::StoreLocal, static_cast<uint64_t>(destDropFlagLocal));
  }
  return true;
}

bool hasPrefix(const std::string &path, const char *prefix) {
  return path.rfind(prefix, 0) == 0;
}

} // namespace

bool emitStructAssign(const StructAssignServices &services,
                      const LocalMap &locals,
                      int32_t destPtrLocal,
                      int32_t srcPtrLocal,
                      int32_t slotCount,
                      const std::string &structPath,
                      const HirExprView &rhsExpr,
                      int32_t destDropFlagLocal) {
  if (hasPrefix(structPath, OwnedArrayLocalAssignPath)) {
    return assignOwnedArrayLocal(services,
                                 locals,
                                 destPtrLocal,
                                 srcPtrLocal,
                                 slotCount,
                                 structPath,
                                 rhsExpr,
                                 destDropFlagLocal);
  }
  if (hasPrefix(structPath, OwnedArrayFieldAssignPath)) {
    return assignOwnedArrayField(
        services, locals, destPtrLocal, srcPtrLocal, slotCount, structPath, rhsExpr);
  }
  if (hasPrefix(structPath, BuiltinVectorFieldAssignPath)) {
    return assignBuiltinVectorField(
        services, locals, destPtrLocal, srcPtrLocal, slotCount, structPath, rhsExpr);
  }
  if (structPath == BuiltinVectorAssignPath) {
    return assignBuiltinVectorLocal(
        services, locals, destPtrLocal, srcPtrLocal, slotCount, rhsExpr, destDropFlagLocal);
  }
  if (HirDefinitionPtr sumDef = services.sumHelpers.resolveSumDefinitionByPath(structPath);
      sumDef != nullptr && destDropFlagLocal >= 0 &&
      services.sumHelpers.sumPayloadsNeedDestroy(*sumDef)) {
    return assignOwningSum(services,
                           locals,
                           *sumDef,
                           destPtrLocal,
                           srcPtrLocal,
                           slotCount,
                           rhsExpr,
                           destDropFlagLocal);
  }
  return assignStruct(services,
                      locals,
                      destPtrLocal,
                      srcPtrLocal,
                      slotCount,
                      structPath,
                      rhsExpr,
                      destDropFlagLocal);
}

} // namespace primec::ir_lowerer
