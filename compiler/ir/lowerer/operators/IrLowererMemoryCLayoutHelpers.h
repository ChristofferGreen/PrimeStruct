#pragma once

#include <cstdint>
#include <memory>
#include <string>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"
#include "structs/IrLowererCLayoutStruct.h"

namespace primec::ir_lowerer {

inline int32_t resolveMemoryElementStrideBytes(const std::string &structTypeName,
                                               const std::function<bool(const std::string &, int32_t &)> &resolveStructSlotCount,
                                               bool &ok) {
  ok = true;
  if (structTypeName.empty()) {
    return IrSlotBytesI32;
  }
  if (const std::shared_ptr<const CLayoutStructInfo> cLayout = cLayoutOfPath(structTypeName)) {
    return static_cast<int32_t>(cLayout->sizeBytes);
  }
  int32_t slotCountMultiplier = 1;
  if (!resolveStructSlotCount(structTypeName, slotCountMultiplier)) {
    ok = false;
    return 0;
  }
  return slotCountMultiplier * IrSlotBytesI32;
}

inline bool tryEmitMemorySizeOfBuiltin(const HirExprView &expr,
                                       const std::string &builtin,
                                       const ResolveConversionsAndCallsStructTypeNameFn &resolveStructTypeName,
                                       std::vector<IrInstruction> &instructions,
                                       std::string &error,
                                       bool &handled) {
  if (builtin != "size_of") {
    handled = false;
    return true;
  }
  handled = true;
  if (expr.templateArgs().size() != 1) {
    error = "size_of requires exactly one template argument";
    return false;
  }
  if (!expr.args().empty()) {
    error = "size_of does not take value arguments";
    return false;
  }
  const std::string targetTypeName =
      unwrapTopLevelUninitializedTypeText(expr.templateArgs().front());
  const LocalInfo::ValueKind targetKind = valueKindFromTypeName(targetTypeName);
  if (targetKind == LocalInfo::ValueKind::UInt8) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 1u);
    return true;
  }
  if (targetKind == LocalInfo::ValueKind::Unknown) {
    std::string resolvedStructType;
    if (resolveStructTypeName(targetTypeName, expr.namespacePrefix(), resolvedStructType)) {
      if (const std::shared_ptr<const CLayoutStructInfo> info = cLayoutOfPath(resolvedStructType)) {
        IrLowererFunctionEmitter(instructions)
            .emit(IrOpcode::PushI32, static_cast<uint64_t>(info->sizeBytes));
        return true;
      }
    }
  }
  error = "size_of requires u8 or a flat layout(c) struct type: " + targetTypeName;
  return false;
}

inline bool tryEmitCLayoutHeapAlloc(const std::string &resolvedStructType,
                                    LocalInfo::ValueKind countKind,
                                    std::vector<IrInstruction> &instructions) {
  const std::shared_ptr<const CLayoutStructInfo> cLayout = cLayoutOfPath(resolvedStructType);
  if (cLayout == nullptr) {
    return false;
  }
  const uint32_t byteStride = cLayout->sizeBytes;
  if (byteStride != 1u) {
    const bool i32 = (countKind == LocalInfo::ValueKind::Int32);
    IrLowererFunctionEmitter(instructions)
        .emit(i32 ? IrOpcode::PushI32 : IrOpcode::PushI64, static_cast<uint64_t>(byteStride));
    IrLowererFunctionEmitter(instructions)
        .emit(i32 ? IrOpcode::MulI32 : IrOpcode::MulI64, 0);
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapAllocBytes, 0);
  return true;
}

inline bool tryEmitMemoryFreeOrReinterpret(const HirExprView &expr,
                                           const std::string &builtin,
                                           const LocalMap &localsIn,
                                           const ExprLocalsPredicateFn &emitExpr,
                                           std::vector<IrInstruction> &instructions,
                                           std::string &error,
                                           bool &handled) {
  if (builtin != "free" && builtin != "reinterpret") {
    handled = false;
    return true;
  }
  handled = true;
  if (builtin == "free") {
    if (!expr.templateArgs().empty()) {
      error = "free does not take template arguments";
      return false;
    }
    if (expr.args().size() != 1) {
      error = "free requires exactly one argument";
      return false;
    }
    if (!emitExpr(expr.args().front(), localsIn)) {
      return false;
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapFree, 0);
    return true;
  }
  if (expr.templateArgs().size() != 1) {
    error = "reinterpret requires exactly one template argument";
    return false;
  }
  if (expr.args().size() != 1) {
    error = "reinterpret requires exactly one argument";
    return false;
  }
  return emitExpr(expr.args().front(), localsIn);
}

} // namespace primec::ir_lowerer
