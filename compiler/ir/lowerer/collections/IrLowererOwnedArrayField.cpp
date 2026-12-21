#include "collections/IrLowererOwnedArrayField.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>

#include "core/IrLowererHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

bool elementNeedsLifecycleCodeAt(
    const std::string &structPath,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition,
    int depth) {
  if (depth > 16) {
    return true;
  }
  for (const char *helper : {"/Copy", "/Move", "/Destroy", "/DestroyStack"}) {
    if (hasDefinition(structPath + helper)) {
      return true;
    }
  }
  StructSlotLayoutInfo layout;
  if (!resolveLayout(structPath, layout)) {
    return true;
  }
  if (!layout.sumPayloads.empty()) {
    return true;
  }
  for (const StructSlotFieldInfo &field : layout.fields) {
    if (field.isOwnedArray || field.builtinVectorElementKnown || field.isUninitializedStorage) {
      return true;
    }
    if (!field.structPath.empty() &&
        elementNeedsLifecycleCodeAt(field.structPath, resolveLayout, hasDefinition, depth + 1)) {
      return true;
    }
  }
  return false;
}

} // namespace

bool arrayElementNeedsLifecycleCode(
    const std::string &structPath,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition) {
  return elementNeedsLifecycleCodeAt(structPath, resolveLayout, hasDefinition, 0);
}

int32_t arrayStructElementSlots(
    const std::string &elementTypeText,
    const std::string &namespacePrefix,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout) {
  std::string structPath;
  StructSlotLayoutInfo layout;
  if (!resolveStructTypeName(trimTemplateTypeText(elementTypeText), namespacePrefix, structPath) ||
      !resolveLayout(structPath, layout)) {
    return 0;
  }
  return std::max(layout.totalSlots, 0);
}

bool isArrayLiteralExpr(const HirExprView &expr) {
  std::string collection;
  return !expr.isBinding && !expr.isMethodCall && !expr.templateArgs().empty() &&
         getBuiltinCollectionName(expr, collection) && collection == "array";
}

bool isOwnedArrayField(const StructSlotFieldInfo &field) {
  return field.isOwnedArray && field.slotCount == 1;
}

bool splitArrayFieldElementType(const std::string &typeName,
                                const std::string &typeTemplateArg,
                                std::string &elementTypeOut) {
  if (typeName == "array" && !typeTemplateArg.empty()) {
    elementTypeOut = trimTemplateTypeText(typeTemplateArg);
    return true;
  }
  std::string base;
  std::string arg;
  if (typeTemplateArg.empty() && splitTemplateTypeName(typeName, base, arg) && base == "array") {
    elementTypeOut = trimTemplateTypeText(arg);
    return true;
  }
  return false;
}

bool resolveOwnedArrayFieldInfo(
    const std::string &fieldName,
    const std::string &structPath,
    const std::string &elementTypeText,
    const std::string &namespacePrefix,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    const std::function<bool(const std::string &, StructSlotFieldInfo &, std::string &)>
        &resolveElementStruct,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveElementLayout,
    const std::function<bool(const std::string &)> &hasDefinition,
    StructSlotFieldInfo &info,
    std::string &error) {
  (void)namespacePrefix;
  const std::string fieldTypeText = "array<" + elementTypeText + ">";
  const std::string unsupported = "does not support array field " + fieldName + " of type " +
                                  fieldTypeText + " on " + structPath + ": ";
  info.isOwnedArray = true;
  info.slotCount = 1;
  info.valueKind = LocalInfo::ValueKind::Int64;
  info.structPath.clear();
  info.arrayElementKind = valueKindFromTypeName(elementTypeText);
  if (info.arrayElementKind != LocalInfo::ValueKind::Unknown) {
    info.arrayElementSlotCount = 1;
    return true;
  }
  StructSlotFieldInfo element;
  std::string elementError;
  if (!resolveElementStruct(elementTypeText, element, elementError) || element.structPath.empty() ||
      element.slotCount <= 0) {
    error = unsupported + "the element type is not a scalar or a struct";
    return false;
  }
  info.arrayElementNeedsLifecycle =
      arrayElementNeedsLifecycleCode(element.structPath, resolveElementLayout, hasDefinition);
  info.arrayElementStructPath = element.structPath;
  info.arrayElementSlotCount = element.slotCount;
  return true;
}

void emitOwnedArrayClone(std::vector<IrInstruction> &instructions,
                         const Int32ProviderFn &allocTempLocal,
                         int32_t destFieldPtrLocal,
                         int32_t srcArrayPtrLocal,
                         int32_t elementSlots) {
  auto emit = [&](IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); };
  const int32_t totalLocal = allocTempLocal();
  const int32_t bufferLocal = allocTempLocal();
  const int32_t indexLocal = allocTempLocal();
  auto storeToDest = [&](bool zero) {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(destFieldPtrLocal));
    if (zero) {
      emit(IrOpcode::PushI64, 0);
    } else {
      emit(IrOpcode::LoadLocal, static_cast<uint64_t>(bufferLocal));
    }
    emit(IrOpcode::StoreIndirect, 0);
    emit(IrOpcode::Pop, 0);
  };
  // The address of slot `indexLocal` of the buffer `baseLocal` points to.
  auto pushSlotAddress = [&](int32_t baseLocal) {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(baseLocal));
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
    emit(IrOpcode::PushI32, static_cast<uint64_t>(IrSlotBytesI32));
    emit(IrOpcode::MulI64, 0);
    emit(IrOpcode::AddI64, 0);
  };
  // if (src != null) { clone } else { dest = null }
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcArrayPtrLocal));
  emit(IrOpcode::PushI64, 0);
  emit(IrOpcode::CmpNeI64, 0);
  const size_t jumpToNull = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  // total = 1 + count * elementSlots slots
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcArrayPtrLocal));
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::PushI32, static_cast<uint64_t>(elementSlots));
  emit(IrOpcode::MulI64, 0);
  emit(IrOpcode::PushI32, 1);
  emit(IrOpcode::AddI64, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(totalLocal));
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(totalLocal));
  emit(IrOpcode::HeapAlloc, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(bufferLocal));
  emit(IrOpcode::PushI32, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  const size_t loopStart = instructions.size();
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(totalLocal));
  emit(IrOpcode::CmpLtI32, 0);
  const size_t loopExit = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  pushSlotAddress(bufferLocal);
  pushSlotAddress(srcArrayPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreIndirect, 0);
  emit(IrOpcode::Pop, 0);
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(indexLocal));
  emit(IrOpcode::PushI32, 1);
  emit(IrOpcode::AddI64, 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(indexLocal));
  emit(IrOpcode::Jump, static_cast<uint64_t>(loopStart));
  instructions[loopExit].imm = static_cast<uint64_t>(instructions.size());
  storeToDest(false);
  const size_t jumpToEnd = instructions.size();
  emit(IrOpcode::Jump, 0);
  instructions[jumpToNull].imm = static_cast<uint64_t>(instructions.size());
  storeToDest(true);
  instructions[jumpToEnd].imm = static_cast<uint64_t>(instructions.size());
}

void emitOwnedArrayFieldCopy(std::vector<IrInstruction> &instructions,
                             const Int32ProviderFn &allocTempLocal,
                             int32_t destFieldPtrLocal,
                             int32_t srcFieldPtrLocal,
                             int32_t elementSlots) {
  const int32_t srcArrayLocal = allocTempLocal();
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(srcFieldPtrLocal)});
  instructions.push_back({IrOpcode::LoadIndirect, 0});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcArrayLocal)});
  emitOwnedArrayClone(instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
}

int32_t emitOwnedArrayLocalInit(std::vector<IrInstruction> &instructions,
                                const Int32ProviderFn &allocTempLocal,
                                int32_t localIndex,
                                bool copySource,
                                int32_t elementSlots) {
  if (copySource) {
    const int32_t srcPtrLocal = allocTempLocal();
    instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(localIndex)});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal)});
    const int32_t destAddressLocal = allocTempLocal();
    instructions.push_back({IrOpcode::AddressOfLocal, static_cast<uint64_t>(localIndex)});
    instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(destAddressLocal)});
    emitOwnedArrayClone(instructions, allocTempLocal, destAddressLocal, srcPtrLocal, elementSlots);
  }
  const int32_t dropFlagLocal = allocTempLocal();
  instructions.push_back({IrOpcode::PushI32, copySource ? 1u : 0u});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(dropFlagLocal)});
  return dropFlagLocal;
}

void emitOwnedArrayAssign(std::vector<IrInstruction> &instructions,
                          const Int32ProviderFn &allocTempLocal,
                          int32_t localIndex,
                          int32_t dropFlagLocal,
                          int32_t srcArrayPtrLocal,
                          bool copySource,
                          int32_t elementSlots) {
  auto emit = [&](IrOpcode op, uint64_t imm) { instructions.push_back({op, imm}); };
  // The source is read before the old buffer goes: `a = a` copies, then frees the old buffer.
  const int32_t oldBufferLocal = allocTempLocal();
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(localIndex));
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(oldBufferLocal));
  if (copySource) {
    const int32_t destAddressLocal = allocTempLocal();
    emit(IrOpcode::AddressOfLocal, static_cast<uint64_t>(localIndex));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destAddressLocal));
    emitOwnedArrayClone(
        instructions, allocTempLocal, destAddressLocal, srcArrayPtrLocal, elementSlots);
  } else {
    emit(IrOpcode::LoadLocal, static_cast<uint64_t>(srcArrayPtrLocal));
    emit(IrOpcode::StoreLocal, static_cast<uint64_t>(localIndex));
  }
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(dropFlagLocal));
  const size_t skipFree = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  emit(IrOpcode::LoadLocal, static_cast<uint64_t>(oldBufferLocal));
  emit(IrOpcode::HeapFree, 0);
  instructions[skipFree].imm = static_cast<uint64_t>(instructions.size());
  emit(IrOpcode::PushI32, copySource ? 1 : 0);
  emit(IrOpcode::StoreLocal, static_cast<uint64_t>(dropFlagLocal));
}

bool emitOwnedArrayElementLoop(std::vector<IrInstruction> &instructions,
                               const Int32ProviderFn &allocTempLocal,
                               int32_t fieldPtrLocal,
                               int32_t otherFieldPtrLocal,
                               int32_t elementSlots,
                               const std::function<bool(int32_t, int32_t)> &visitElement) {
  auto emit = [&](IrOpcode op, int64_t imm) {
    instructions.push_back({op, static_cast<uint64_t>(imm)});
  };
  const int32_t bufferLocal = allocTempLocal();
  const int32_t otherBufferLocal = otherFieldPtrLocal >= 0 ? allocTempLocal() : -1;
  const int32_t countLocal = allocTempLocal();
  const int32_t indexLocal = allocTempLocal();
  const int32_t elementPtrLocal = allocTempLocal();
  const int32_t otherElementPtrLocal = otherFieldPtrLocal >= 0 ? allocTempLocal() : -1;
  emit(IrOpcode::LoadLocal, fieldPtrLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreLocal, bufferLocal);
  if (otherFieldPtrLocal >= 0) {
    emit(IrOpcode::LoadLocal, otherFieldPtrLocal);
    emit(IrOpcode::LoadIndirect, 0);
    emit(IrOpcode::StoreLocal, otherBufferLocal);
  }
  // A null buffer is an empty, disowned field: no elements.
  emit(IrOpcode::LoadLocal, bufferLocal);
  emit(IrOpcode::PushI64, 0);
  emit(IrOpcode::CmpNeI64, 0);
  const size_t skipNull = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  emit(IrOpcode::LoadLocal, bufferLocal);
  emit(IrOpcode::LoadIndirect, 0);
  emit(IrOpcode::StoreLocal, countLocal);
  emit(IrOpcode::PushI32, 0);
  emit(IrOpcode::StoreLocal, indexLocal);
  // The address of element `indexLocal` of the buffer in `baseLocal`: past the count slot, `elementSlots` apart.
  auto storeElementAddress = [&](int32_t baseLocal, int32_t destLocal) {
    emit(IrOpcode::LoadLocal, baseLocal);
    emit(IrOpcode::LoadLocal, indexLocal);
    emit(IrOpcode::PushI32, elementSlots);
    emit(IrOpcode::MulI64, 0);
    emit(IrOpcode::PushI32, 1);
    emit(IrOpcode::AddI64, 0);
    emit(IrOpcode::PushI32, IrSlotBytesI32);
    emit(IrOpcode::MulI64, 0);
    emit(IrOpcode::AddI64, 0);
    emit(IrOpcode::StoreLocal, destLocal);
  };
  const size_t loopStart = instructions.size();
  emit(IrOpcode::LoadLocal, indexLocal);
  emit(IrOpcode::LoadLocal, countLocal);
  emit(IrOpcode::CmpLtI32, 0);
  const size_t loopExit = instructions.size();
  emit(IrOpcode::JumpIfZero, 0);
  storeElementAddress(bufferLocal, elementPtrLocal);
  if (otherFieldPtrLocal >= 0) {
    storeElementAddress(otherBufferLocal, otherElementPtrLocal);
  }
  if (!visitElement(elementPtrLocal, otherElementPtrLocal)) {
    return false;
  }
  emit(IrOpcode::LoadLocal, indexLocal);
  emit(IrOpcode::PushI32, 1);
  emit(IrOpcode::AddI64, 0);
  emit(IrOpcode::StoreLocal, indexLocal);
  emit(IrOpcode::Jump, static_cast<int64_t>(loopStart));
  instructions[loopExit].imm = static_cast<uint64_t>(instructions.size());
  instructions[skipNull].imm = static_cast<uint64_t>(instructions.size());
  return true;
}

void emitOwnedArrayFieldDestroy(std::vector<IrInstruction> &instructions,
                                const Int32ProviderFn &allocTempLocal,
                                int32_t fieldPtrLocal) {
  const int32_t bufferLocal = allocTempLocal();
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(fieldPtrLocal)});
  instructions.push_back({IrOpcode::LoadIndirect, 0});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(bufferLocal)});
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(bufferLocal)});
  instructions.push_back({IrOpcode::PushI64, 0});
  instructions.push_back({IrOpcode::CmpNeI64, 0});
  const size_t skip = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(bufferLocal)});
  instructions.push_back({IrOpcode::HeapFree, 0});
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(fieldPtrLocal)});
  instructions.push_back({IrOpcode::PushI64, 0});
  instructions.push_back({IrOpcode::StoreIndirect, 0});
  instructions.push_back({IrOpcode::Pop, 0});
  instructions[skip].imm = static_cast<uint64_t>(instructions.size());
}

} // namespace primec::ir_lowerer
