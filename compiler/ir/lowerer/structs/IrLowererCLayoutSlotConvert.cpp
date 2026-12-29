#include "core/IrLowererFunctionEmitter.h"
#include "structs/IrLowererCLayoutSlotConvert.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"
#include "structs/IrLowererCLayoutStruct.h"

namespace primec::ir_lowerer {

namespace {

// The absolute slot offset of the field at the dotted `path` below `structPath`, and the struct path of a nested one.
bool slotOffsetOfPath(const CLayoutSlotLayout &slots,
                      const std::string &structPath,
                      const std::string &path,
                      int32_t &slotOffset,
                      std::string &error) {
  slotOffset = 0;
  std::string current = structPath;
  size_t start = 0;
  while (start <= path.size()) {
    const size_t dot = path.find('.', start);
    const std::string segment = path.substr(start, dot == std::string::npos ? dot : dot - start);
    int32_t offset = 0;
    int32_t count = 0;
    std::string next;
    if (!slots.fieldInfo(current, segment, offset, count, next)) {
      error = "a layout(c) struct in C layout has no slot form of the field " + segment;
      return false;
    }
    slotOffset += offset;
    current = next;
    if (dot == std::string::npos) {
      break;
    }
    start = dot + 1;
  }
  return true;
}

void emitSlotAddress(std::vector<IrInstruction> &instructions, int32_t addressLocal, int32_t slot) {
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(addressLocal));
  if (slot != 0) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI64, static_cast<uint64_t>(slot) * IrSlotBytes);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  }
}

} // namespace

CLayoutSlotLayout cLayoutSlotLayoutOf(
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolve) {
  CLayoutSlotLayout slots;
  slots.fieldInfo = [resolve](const std::string &structPath,
                              const std::string &field,
                              int32_t &slotOffset,
                              int32_t &slotCount,
                              std::string &fieldStructPath) {
    StructSlotLayoutInfo layout;
    if (!resolve(structPath, layout)) {
      return false;
    }
    for (const StructSlotFieldInfo &candidate : layout.fields) {
      if (candidate.name == field) {
        slotOffset = candidate.slotOffset;
        slotCount = candidate.slotCount;
        fieldStructPath = candidate.structPath;
        return true;
      }
    }
    return false;
  };
  return slots;
}

std::function<int32_t(const std::string &)> cLayoutSlotCountOf(
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolve) {
  return [resolve](const std::string &structPath) {
    StructSlotLayoutInfo layout;
    return resolve(structPath, layout) ? layout.totalSlots : 1;
  };
}

bool emitCLayoutFromSlots(std::vector<IrInstruction> &instructions,
                          const CLayoutSlotLayout &slots,
                          const std::string &structPath,
                          const CLayoutStructInfo &layout,
                          const LocalInfo &destination,
                          int32_t slotAddressLocal,
                          std::string &error) {
  for (const CLayoutField &field : layout.fields) {
    if (field.isStruct) {
      continue;
    }
    int32_t slot = 0;
    if (!slotOffsetOfPath(slots, structPath, field.name, slot, error)) {
      return false;
    }
    emitCLayoutFieldAddress(instructions, destination, field);
    emitSlotAddress(instructions, slotAddressLocal, slot);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreWidth, static_cast<uint64_t>(field.kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  }
  return true;
}

bool emitSlotsFromCLayout(std::vector<IrInstruction> &instructions,
                          const CLayoutSlotLayout &slots,
                          const std::string &structPath,
                          const CLayoutStructInfo &layout,
                          const LocalInfo &source,
                          int32_t slotAddressLocal,
                          const std::function<int32_t(const std::string &)> &slotCountOf,
                          std::string &error) {
  const auto setMarker = [&](int32_t slot, const std::string &path) {
    emitSlotAddress(instructions, slotAddressLocal, slot);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI64, static_cast<uint64_t>(slotCountOf(path) - 1));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  };
  setMarker(0, structPath);
  for (const CLayoutField &field : layout.fields) {
    int32_t slot = 0;
    if (!slotOffsetOfPath(slots, structPath, field.name, slot, error)) {
      return false;
    }
    if (field.isStruct) {
      setMarker(slot, field.structPath);
      continue;
    }
    emitSlotAddress(instructions, slotAddressLocal, slot);
    emitCLayoutFieldAddress(instructions, source, field);
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadWidth, static_cast<uint64_t>(field.kind));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  }
  return true;
}

std::optional<bool> tryEmitCLayoutValueIntoSlots(
    const CLayoutSlotLayout &slots,
    const std::function<int32_t(const std::string &)> &slotCountOf,
    const HirExprView &arg,
    const std::string &structPath,
    const LocalMap &locals,
    int32_t &nextLocal,
    int32_t destinationLocal,
    std::vector<IrInstruction> &instructions,
    const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr,
    const std::function<int32_t()> &allocTempLocal,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    std::string &error) {
  const std::shared_ptr<const CLayoutStructInfo> layout = cLayoutOfPath(structPath);
  if (layout == nullptr) {
    return std::nullopt;
  }
  CLayoutValue value;
  HirDefinitionPtr constructor =
      arg.kind() == HirExprKind::Call && arg.isBraceConstructor && !arg.isFieldAccess
          ? resolveDefinitionCall(arg)
          : nullptr;
  const bool isValue =
      resolveCLayoutStructValue(arg, locals, value) && value.sizeBytes == layout->sizeBytes;
  if (!isValue && !isCLayoutCallExpr(arg, structPath, locals, inferStructExprPath) &&
      (constructor == nullptr || constructor->fullPath != structPath)) {
    return std::nullopt;
  }
  const CLayoutBuildServices build{cLayoutStructNames(),
                                   resolveDefinitionCall,
                                   emitExpr,
                                   allocTempLocal,
                                   inferStructExprPath,
                                   instructions,
                                   error};
  if (!emitCLayoutValueAddress(build, arg, structPath, layout, locals, nextLocal)) {
    return false;
  }
  LocalInfo source;
  source.index = allocTempLocal();
  source.cLayout = layout;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(source.index));
  return emitSlotsFromCLayout(
      instructions, slots, structPath, *layout, source, destinationLocal, slotCountOf, error);
}

bool emitStructLiteralElement(const HirExprView &arg,
                              const std::string &structPath,
                              int32_t slotCount,
                              int32_t destPtrLocal,
                              ConversionsAndCallsOperatorContext &context) {
  std::vector<IrInstruction> &instructions = context.instructions;
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(destPtrLocal));
  const auto fieldInfo = [&](const std::string &path,
                             const std::string &field,
                             int32_t &slotOffset,
                             int32_t &count,
                             std::string &fieldStructPath) {
    return context.resolveStructFieldInfo(path, field, slotOffset, count, fieldStructPath);
  };
  const auto slotCountOf = [&](const std::string &path) {
    int32_t count = 1;
    context.resolveStructSlotCount(path, count);
    return count;
  };
  if (const auto converted = tryEmitCLayoutValueIntoSlots(CLayoutSlotLayout{fieldInfo},
                                                          slotCountOf,
                                                          arg,
                                                          structPath,
                                                          context.localsIn,
                                                          context.nextLocal,
                                                          destPtrLocal,
                                                          instructions,
                                                          context.emitExpr,
                                                          context.allocTempLocal,
                                                          context.inferStructExprPath,
                                                          context.resolveDefinitionCall,
                                                          context.error)) {
    return *converted;
  }
  if (!context.emitExpr(arg, context.localsIn)) {
    return false;
  }
  const int32_t srcPtrLocal = context.allocTempLocal();
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(srcPtrLocal));
  return context.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
}

} // namespace primec::ir_lowerer
