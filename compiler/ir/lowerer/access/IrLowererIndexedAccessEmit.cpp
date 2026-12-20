#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "strings/IrLowererStringPushMarks.h"

#include <limits>

#include "core/IrLowererHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "primec/support/CollectionHelperNames.h"

namespace primec::ir_lowerer {

namespace {

bool usesCollectionVectorValueStorage(const ArrayVectorAccessTargetInfo &targetInfo) {
  return targetInfo.isVectorTarget &&
         (targetInfo.structTypeName.empty() ||
          collection_helpers::isCollectionFamilyRoot(
              targetInfo.structTypeName, collection_helpers::CollectionFamily::Vector) ||
          isCollectionVectorTypeText(targetInfo.structTypeName));
}

// An array local of structs keeps each element's slots inline after the count.
bool isInlineStructArrayTarget(const ArrayVectorAccessTargetInfo &targetInfo) {
  return targetInfo.isArrayOrVectorTarget && !targetInfo.isArgsPackTarget &&
         !targetInfo.isVectorTarget && !targetInfo.isSoaVector && !targetInfo.isKeyValueTarget &&
         !targetInfo.isWrappedKeyValueTarget &&
         targetInfo.elemKind == LocalInfo::ValueKind::Unknown && targetInfo.elemSlotCount > 0 &&
         targetInfo.structTypeName.empty();
}

} // namespace

StringTableAccessEmitResult tryEmitStringTableAccessLoad(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitStringIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  int32_t stringIndex = -1;
  size_t stringLength = 0;
  if (!resolveStringTableTarget(targetExpr, localsIn, stringIndex, stringLength)) {
    return StringTableAccessEmitResult::NotHandled;
  }

  LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
  if (!resolveValidatedAccessIndexKind(
          indexExpr, localsIn, accessName, inferExprKind, indexKind, error)) {
    return StringTableAccessEmitResult::Error;
  }
  if (stringLength > static_cast<size_t>(std::numeric_limits<int32_t>::max())) {
    error = "native backend string too large for indexing";
    return StringTableAccessEmitResult::Error;
  }

  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(indexExpr, localsIn)) {
    return StringTableAccessEmitResult::Error;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));

  emitStringAccessLoad(
      accessName,
      indexLocal,
      indexKind,
      stringLength,
      stringIndex,
      emitStringIndexOutOfBounds,
      instructionCount,
      emitInstruction,
      patchInstructionImm);
  return StringTableAccessEmitResult::Emitted;
}

namespace {

enum class DynamicStringAccessEmitResult {
  NotHandled,
  Emitted,
  Error,
};

} // namespace

DynamicStringAccessEmitResult tryEmitDynamicStringAccessLoad(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    size_t stringTableCount,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isEntryArgsName,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitStringIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  bool isRuntimeStringTarget = false;
  const SemanticStringAccessTargetKind semanticTargetKind =
      classifyAccessTargetSemanticStringKind(targetExpr);
  if (semanticTargetKind == SemanticStringAccessTargetKind::NonString) {
    return DynamicStringAccessEmitResult::NotHandled;
  }
  if (targetExpr.kind() == HirExprKind::Name) {
    const LocalInfo::ValueKind targetKind =
        semanticTargetKind == SemanticStringAccessTargetKind::String
            ? LocalInfo::ValueKind::String
            : inferExprKind(targetExpr, localsIn);
    if (targetKind != LocalInfo::ValueKind::Unknown &&
        targetKind != LocalInfo::ValueKind::String) {
      return DynamicStringAccessEmitResult::NotHandled;
    }
    auto it = localsIn.find(targetExpr.name());
    if (it != localsIn.end() && it->second.kind == LocalInfo::Kind::Value &&
        it->second.valueKind == LocalInfo::ValueKind::String) {
      if (it->second.stringSource == LocalInfo::StringSource::ArgvIndex) {
        error = "native backend only supports entry argument indexing in print calls or string bindings";
        return DynamicStringAccessEmitResult::Error;
      }
      isRuntimeStringTarget = (it->second.stringSource == LocalInfo::StringSource::RuntimeIndex);
    } else if (targetKind == LocalInfo::ValueKind::String) {
      isRuntimeStringTarget = true;
    }
  } else {
    if (isEntryArgsName(targetExpr, localsIn)) {
      error = "native backend only supports entry argument indexing in print calls or string bindings";
      return DynamicStringAccessEmitResult::Error;
    }
    if (targetExpr.kind() == HirExprKind::Call) {
      std::string nestedAccessName;
      if (getBuiltinArrayAccessName(targetExpr, nestedAccessName) &&
          targetExpr.args().size() == 2 && isEntryArgsName(targetExpr.args().front(), localsIn)) {
        error = "native backend only supports entry argument indexing in print calls or string bindings";
        return DynamicStringAccessEmitResult::Error;
      }
    }
    isRuntimeStringTarget =
        semanticTargetKind == SemanticStringAccessTargetKind::String ||
        inferExprKind(targetExpr, localsIn) == LocalInfo::ValueKind::String;
  }

  const bool dynamicStrings = (stringTableCount & DynamicStringTableFlag) != 0;
  stringTableCount &= ~DynamicStringTableFlag;
  if (!isRuntimeStringTarget || (stringTableCount == 0 && !dynamicStrings)) {
    return DynamicStringAccessEmitResult::NotHandled;
  }

  LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
  if (!resolveValidatedAccessIndexKind(
          indexExpr, localsIn, accessName, inferExprKind, indexKind, error)) {
    return DynamicStringAccessEmitResult::Error;
  }

  const int32_t stringLocal = allocTempLocal();
  if (!emitExpr(targetExpr, localsIn)) {
    return DynamicStringAccessEmitResult::Error;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(stringLocal));

  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(indexExpr, localsIn)) {
    return DynamicStringAccessEmitResult::Error;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));

  std::vector<size_t> jumpToEnd;
  jumpToEnd.reserve(stringTableCount);
  for (size_t stringIndex = 0; stringIndex < stringTableCount; ++stringIndex) {
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(stringLocal));
    emitInstruction(stringLiteralPushOp(IrOpcode::PushI64), static_cast<uint64_t>(stringIndex));
    emitInstruction(IrOpcode::CmpEqI64, 0);
    const size_t jumpNext = instructionCount();
    emitInstruction(IrOpcode::JumpIfZero, 0);
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emitInstruction(IrOpcode::LoadStringByte, static_cast<uint64_t>(stringIndex));
    const size_t jumpEnd = instructionCount();
    emitInstruction(IrOpcode::Jump, 0);
    patchInstructionImm(jumpNext, static_cast<uint64_t>(instructionCount()));
    jumpToEnd.push_back(jumpEnd);
  }

  if (dynamicStrings) {
    // Not a module-table index: a dynamic (VM-owned) string has bit 63 set, i.e.
    // is negative as a signed value.
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(stringLocal));
    emitInstruction(IrOpcode::PushI64, 0);
    emitInstruction(IrOpcode::CmpLtI64, 0);
    const size_t jumpNotDynamic = instructionCount();
    emitInstruction(IrOpcode::JumpIfZero, 0);
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(stringLocal));
    emitInstruction(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emitInstruction(IrOpcode::LoadStringByteDynamic, 0);
    const size_t jumpEnd = instructionCount();
    emitInstruction(IrOpcode::Jump, 0);
    jumpToEnd.push_back(jumpEnd);
    patchInstructionImm(jumpNotDynamic, static_cast<uint64_t>(instructionCount()));
  }
  emitStringIndexOutOfBounds();
  const size_t endIndex = instructionCount();
  for (size_t jumpIndex : jumpToEnd) {
    patchInstructionImm(jumpIndex, static_cast<uint64_t>(endIndex));
  }
  return DynamicStringAccessEmitResult::Emitted;
}

bool validateArrayVectorAccessTargetInfo(const ArrayVectorAccessTargetInfo &targetInfo, std::string &error) {
  const bool isStructArgsPackTarget =
      targetInfo.isArgsPackTarget && !targetInfo.isVectorTarget && !targetInfo.structTypeName.empty();
  const bool isWrappedStructArgsPackTarget =
      targetInfo.isArgsPackTarget && !targetInfo.isVectorTarget && !targetInfo.structTypeName.empty() &&
      (targetInfo.argsPackElementKind == LocalInfo::Kind::Pointer ||
       targetInfo.argsPackElementKind == LocalInfo::Kind::Reference);
  const bool isMapArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.isKeyValueTarget && !targetInfo.isWrappedKeyValueTarget;
  const bool isWrappedMapArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.isWrappedKeyValueTarget;
  const bool isVectorArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.argsPackElementKind == LocalInfo::Kind::Vector;
  const bool isPointerVectorArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.argsPackElementKind == LocalInfo::Kind::Pointer &&
      targetInfo.isVectorTarget;
  const bool isPointerSoaVectorArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.argsPackElementKind == LocalInfo::Kind::Pointer &&
      targetInfo.isSoaVector;
  const bool isBorrowedVectorArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
      targetInfo.isVectorTarget;
  const bool isBorrowedSoaVectorArgsPackTarget =
      targetInfo.isArgsPackTarget && targetInfo.argsPackElementKind == LocalInfo::Kind::Reference &&
      targetInfo.isSoaVector;
  const bool isDirectSoaVectorStructTarget =
      !targetInfo.isArgsPackTarget && targetInfo.isSoaVector && !targetInfo.structTypeName.empty();
  const bool isDirectVectorStructTarget =
      !targetInfo.isArgsPackTarget && targetInfo.isVectorTarget && !targetInfo.structTypeName.empty();
  const bool isDirectArrayStructTarget = isInlineStructArrayTarget(targetInfo);
  if (!targetInfo.isArrayOrVectorTarget ||
      (targetInfo.elemKind == LocalInfo::ValueKind::Unknown && !isStructArgsPackTarget &&
       !isWrappedStructArgsPackTarget && !isMapArgsPackTarget && !isWrappedMapArgsPackTarget &&
       !isVectorArgsPackTarget && !isPointerVectorArgsPackTarget &&
       !isPointerSoaVectorArgsPackTarget && !isBorrowedVectorArgsPackTarget &&
       !isBorrowedSoaVectorArgsPackTarget && !isDirectSoaVectorStructTarget &&
       !isDirectVectorStructTarget && !isDirectArrayStructTarget)) {
    error =
        "native backend only supports at() on numeric/bool/string arrays or vectors, plus "
        "args<Struct>/args<map<K, V>>/args<Pointer<T>>/args<Reference<T>>/"
        "args<Pointer<Struct>>/args<Reference<Struct>>/"
        "args<Pointer<map<K, V>>>/args<Reference<map<K, V>>>/args<vector<T>>/"
        "args<Pointer<vector<T>>>/args<Reference<vector<T>>>/args<Pointer<soa<T>>>/"
        "args<Reference<soa<T>>> packs";
    return false;
  }
  return true;
}

bool emitArrayVectorIndexedAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const ResolveCallArrayVectorAccessTargetInfoFn &resolveCallArrayVectorAccessTargetInfo,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  const auto arrayVectorTargetInfo = resolveArrayVectorAccessTargetInfo(
      targetExpr, localsIn, resolveCallArrayVectorAccessTargetInfo);
  if (!validateArrayVectorAccessTargetInfo(arrayVectorTargetInfo, error)) {
    return false;
  }

  LocalInfo::ValueKind indexKind = LocalInfo::ValueKind::Unknown;
  if (!resolveValidatedAccessIndexKind(
          indexExpr, localsIn, accessName, inferExprKind, indexKind, error)) {
    return false;
  }

  const int32_t ptrLocal = allocTempLocal();
  HirExprPtr emittedTargetExpr = HirExprPtr(targetExpr);
  if (arrayVectorTargetInfo.isArgsPackTarget && isSimpleCallName(targetExpr, "dereference") &&
      targetExpr.args().size() == 1 && targetExpr.args().front().kind() == HirExprKind::Name) {
    emittedTargetExpr = HirExprPtr(targetExpr.args().front());
  }
  if (!emitExpr(*emittedTargetExpr, localsIn)) {
    return false;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(ptrLocal));

  const int32_t indexLocal = allocTempLocal();
  if (!emitExpr(indexExpr, localsIn)) {
    return false;
  }
  emitInstruction(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));

  const bool isWrappedStructArgsPackTarget =
      arrayVectorTargetInfo.isArgsPackTarget &&
      (arrayVectorTargetInfo.argsPackElementKind == LocalInfo::Kind::Pointer ||
       arrayVectorTargetInfo.argsPackElementKind == LocalInfo::Kind::Reference);
  const bool isVectorArgsPackTarget =
      arrayVectorTargetInfo.isArgsPackTarget &&
      arrayVectorTargetInfo.argsPackElementKind == LocalInfo::Kind::Vector;
  const bool isInlineStructArgsPackTarget =
      arrayVectorTargetInfo.isArgsPackTarget &&
      !arrayVectorTargetInfo.structTypeName.empty() &&
      arrayVectorTargetInfo.elemSlotCount > 0 &&
      !isWrappedStructArgsPackTarget &&
      !isVectorArgsPackTarget;
  // TODO-4760: `isSingleSlotPointerStyleKeyValueStorage` (see
  // IrLowererSharedTypes.h) names the elemSlotCount convention this depends
  // on - a key-value args-pack element with a single slot is stored as a
  // heap pointer (the same "builtin key/value map materialized as a heap
  // pointer" convention used elsewhere for map<K,V>(...) bindings - see
  // IrLowererBindingStatement.cpp's hasKeyValueKinds branch), not an
  // inline multi-slot struct needing a copy. Only treat the non-single-slot
  // case (and only when there is at least one slot at all) as the
  // inline-struct-copy case; a single slot should just be loaded like any
  // other pointer-sized value.
  const bool isInlineMapArgsPackTarget =
      arrayVectorTargetInfo.isArgsPackTarget &&
      arrayVectorTargetInfo.isKeyValueTarget &&
      !arrayVectorTargetInfo.isWrappedKeyValueTarget &&
      !isSingleSlotPointerStyleKeyValueStorage(arrayVectorTargetInfo.elemSlotCount) &&
      arrayVectorTargetInfo.elemSlotCount > 0;
  const bool targetUsesVectorStorageLayout =
      arrayVectorTargetInfo.isVectorTarget && !arrayVectorTargetInfo.isArgsPackTarget;
  const bool loadElementValue =
      !isInlineStructArgsPackTarget &&
      !isInlineMapArgsPackTarget &&
      (arrayVectorTargetInfo.structTypeName.empty() ||
       arrayVectorTargetInfo.isKeyValueTarget ||
       arrayVectorTargetInfo.isWrappedKeyValueTarget ||
       isVectorArgsPackTarget ||
       usesCollectionVectorValueStorage(arrayVectorTargetInfo) ||
       isWrappedStructArgsPackTarget);

  // A vector of structs stores each element inline in several slots: step by the element size
  // and yield the element's address.
  const bool isInlineStructVectorElement =
      targetUsesVectorStorageLayout && !arrayVectorTargetInfo.isKeyValueTarget &&
      !arrayVectorTargetInfo.isWrappedKeyValueTarget &&
      arrayVectorTargetInfo.elemKind == LocalInfo::ValueKind::Unknown &&
      arrayVectorTargetInfo.elemSlotCount > 1;
  const int32_t elementSlotCount =
      (arrayVectorTargetInfo.elemSlotCount > 0) ? arrayVectorTargetInfo.elemSlotCount : 1;
  emitArrayVectorAccessLoad(accessName,
                            ptrLocal,
                            indexLocal,
                            indexKind,
                            targetUsesVectorStorageLayout,
                            1,
                            elementSlotCount,
                            loadElementValue && !isInlineStructVectorElement &&
                                !isInlineStructArrayTarget(arrayVectorTargetInfo),
                            allocTempLocal,
                            emitArrayIndexOutOfBounds,
                            instructionCount,
                            emitInstruction,
                            patchInstructionImm,
                            isPackedByteVectorTarget(arrayVectorTargetInfo));
  return true;
}

bool emitArrayVectorIndexedAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  return emitArrayVectorIndexedAccess(accessName,
                                      targetExpr,
                                      indexExpr,
                                      localsIn,
                                      {},
                                      inferExprKind,
                                      allocTempLocal,
                                      emitExpr,
                                      emitArrayIndexOutOfBounds,
                                      instructionCount,
                                      emitInstruction,
                                      patchInstructionImm,
                                      error);
}

bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    size_t stringTableCount,
    const ResolveCallArrayVectorAccessTargetInfoFn &resolveCallArrayVectorAccessTargetInfo,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isEntryArgsName,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitStringIndexOutOfBounds,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  const auto stringTableAccessResult = tryEmitStringTableAccessLoad(accessName,
                                                                    targetExpr,
                                                                    indexExpr,
                                                                    localsIn,
                                                                    resolveStringTableTarget,
                                                                    inferExprKind,
                                                                    allocTempLocal,
                                                                    emitExpr,
                                                                    emitStringIndexOutOfBounds,
                                                                    instructionCount,
                                                                    emitInstruction,
                                                                    patchInstructionImm,
                                                                    error);
  if (stringTableAccessResult == StringTableAccessEmitResult::Error) {
    return false;
  }
  if (stringTableAccessResult == StringTableAccessEmitResult::Emitted) {
    return true;
  }

  const auto arrayVectorTargetInfo = resolveArrayVectorAccessTargetInfo(
      targetExpr, localsIn, resolveCallArrayVectorAccessTargetInfo);
  std::string nestedAccessName;
  // TODO-5287 (see docs/roadmap/todo_finished.md): this is the emission-side twin of
  // the gating check `isKeyValueAccessTarget`/
  // `isKeyValueAccessReceiverArgsPackOfMap` in IrLowererLowerStatementsExpr.h
  // (around its TODO-4760 comment). That gating check only special-cases a
  // bare `Name`-kind receiver (a direct args-pack-of-map local) and
  // disambiguates a genuine `args<map<K,V>>` pack element from the map
  // constructor's own internal `args<Entry<K,V>>` pack element via
  // structTypeName emptiness. Here, for a `Call`-kind receiver (a nested
  // pack-element access, e.g. `pack[i].at(key)`), no equivalent
  // structTypeName-emptiness check is applied - this relies solely on
  // arrayVectorTargetInfo.isKeyValueTarget/isWrappedKeyValueTarget, which
  // `resolveArrayVectorAccessTargetInfo`'s populateFromArgsPackLocal helper
  // sets purely from hasInferredTypedKeyValue(localInfo) (keyValueKeyKind/
  // keyValueValueKind populated), the same signal
  // `resolveCollectionPairTypeInfo`'s populateFromArgsPackElement helper
  // uses - neither helper consults structTypeName the way the Name-receiver
  // gating check above does. So an Entry-pack element reached via a nested
  // Call-kind receiver is not distinguished from a map-pack element here;
  // this is believed latent (no known repro) but undocumented before this
  // comment. See TODO-5292 for the concrete unification/fix this gap
  // motivates.
  const bool isMapArgsPackElementTarget =
      arrayVectorTargetInfo.isArgsPackTarget && targetExpr.kind() == HirExprKind::Call &&
      getBuiltinArrayAccessName(targetExpr, nestedAccessName) && targetExpr.args().size() == 2 &&
      (arrayVectorTargetInfo.isKeyValueTarget || arrayVectorTargetInfo.isWrappedKeyValueTarget);
  if (arrayVectorTargetInfo.isArgsPackTarget && !isMapArgsPackElementTarget) {
    return emitArrayVectorIndexedAccess(accessName,
                                        targetExpr,
                                        indexExpr,
                                        localsIn,
                                        resolveCallArrayVectorAccessTargetInfo,
                                        inferExprKind,
                                        allocTempLocal,
                                        emitExpr,
                                        emitArrayIndexOutOfBounds,
                                        instructionCount,
                                        emitInstruction,
                                        patchInstructionImm,
                                        error);
  }

  const auto dynamicStringAccessResult = tryEmitDynamicStringAccessLoad(accessName,
                                                                        targetExpr,
                                                                        indexExpr,
                                                                        localsIn,
                                                                        stringTableCount,
                                                                        inferExprKind,
                                                                        isEntryArgsName,
                                                                        allocTempLocal,
                                                                        emitExpr,
                                                                        emitStringIndexOutOfBounds,
                                                                        instructionCount,
                                                                        emitInstruction,
                                                                        patchInstructionImm,
                                                                        error);
  if (dynamicStringAccessResult == DynamicStringAccessEmitResult::Error) {
    return false;
  }
  if (dynamicStringAccessResult == DynamicStringAccessEmitResult::Emitted) {
    return true;
  }

  const auto nonLiteralStringTargetResult = validateNonLiteralStringAccessTarget(
      targetExpr, localsIn, inferExprKind, isEntryArgsName, error);
  if (nonLiteralStringTargetResult == NonLiteralStringAccessTargetResult::Stop) {
    return false;
  }
  if (nonLiteralStringTargetResult == NonLiteralStringAccessTargetResult::Error) {
    return false;
  }

  return emitArrayVectorIndexedAccess(accessName,
                                      targetExpr,
                                      indexExpr,
                                      localsIn,
                                      resolveCallArrayVectorAccessTargetInfo,
                                      inferExprKind,
                                      allocTempLocal,
                                      emitExpr,
                                      emitArrayIndexOutOfBounds,
                                      instructionCount,
                                      emitInstruction,
                                      patchInstructionImm,
                                      error);
}

bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    size_t stringTableCount,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isEntryArgsName,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitStringIndexOutOfBounds,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  return emitBuiltinArrayAccess(accessName,
                                targetExpr,
                                indexExpr,
                                localsIn,
                                resolveStringTableTarget,
                                stringTableCount,
                                {},
                                inferExprKind,
                                isEntryArgsName,
                                allocTempLocal,
                                emitExpr,
                                emitStringIndexOutOfBounds,
                                emitArrayIndexOutOfBounds,
                                instructionCount,
                                emitInstruction,
                                patchInstructionImm,
                                error);
}

bool emitBuiltinArrayAccess(
    const std::string &accessName,
    const HirExprView &targetExpr,
    const HirExprView &indexExpr,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isEntryArgsName,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<void()> &emitStringIndexOutOfBounds,
    const std::function<void()> &emitArrayIndexOutOfBounds,
    const std::function<size_t()> &instructionCount,
    const std::function<void(IrOpcode, uint64_t)> &emitInstruction,
    const std::function<void(size_t, uint64_t)> &patchInstructionImm,
    std::string &error) {
  return emitBuiltinArrayAccess(accessName,
                                targetExpr,
                                indexExpr,
                                localsIn,
                                resolveStringTableTarget,
                                0,
                                {},
                                inferExprKind,
                                isEntryArgsName,
                                allocTempLocal,
                                emitExpr,
                                emitStringIndexOutOfBounds,
                                emitArrayIndexOutOfBounds,
                                instructionCount,
                                emitInstruction,
                                patchInstructionImm,
                                error);
}

} // namespace primec::ir_lowerer
