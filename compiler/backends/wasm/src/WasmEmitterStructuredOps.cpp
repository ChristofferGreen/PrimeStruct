#include "WasmEmitterStructuredOps.h"

#include "WasmEmitterAsm.h"
#include "WasmEmitterByteHeap.h"
#include "WasmEmitterHeap.h"
#include "WasmEmitterSsaTypes.h"
#include "WasmEmitterStructuredSimd.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec {

namespace {

constexpr uint8_t WasmOpCall = 0x10;
constexpr uint8_t WasmOpCallIndirect = 0x11;
constexpr uint8_t WasmOpDrop = 0x1a;
constexpr uint8_t WasmOpLocalGet = 0x20;
constexpr uint8_t WasmOpLocalSet = 0x21;
constexpr uint8_t WasmOpI64Const = 0x42;
constexpr uint8_t WasmOpI64And = 0x83;
constexpr uint8_t WasmOpI64Sub = 0x7d;
constexpr uint8_t WasmOpI32WrapI64 = 0xa7;

bool emitIndirectCallOp(const SsaInstruction &inst,
                        const WasmLocalLayout &layout,
                        const std::vector<WasmFunctionType> &functionTypes,
                        const WasmRuntimeContext &runtime,
                        const std::string &functionName,
                        const std::function<uint32_t(uint8_t)> &acquireScratch,
                        const std::function<void()> &resetPeephole,
                        std::vector<uint8_t> &out,
                        std::string &error) {
  const size_t count = static_cast<size_t>(inst.imm);
  const bool returnsValue = inst.op == IrOpcode::CallIndirect;
  if (count >= runtime.indirectTypeIndex.size() || runtime.indirectTypeIndex[count] == UINT32_MAX) {
    error = "wasm emitter indirect call without a table in function: " + functionName;
    return false;
  }
  uint8_t resultType = WasmTypeI64;
  bool resultSeen = false;
  if (returnsValue) {
    for (size_t f = 0; f < functionTypes.size() && f < runtime.addressTaken.size(); ++f) {
      if (!runtime.addressTaken[f] || functionTypes[f].params.size() != count ||
          functionTypes[f].results.empty()) {
        continue;
      }
      uint8_t merged = WasmTypeUnknown;
      if (!mergeWasmTypes(
              resultSeen ? resultType : WasmTypeUnknown, functionTypes[f].results[0], merged)) {
        error = "wasm emitter indirect call reaches functions that return different kinds in "
                "function: " +
                functionName;
        return false;
      }
      resultType = merged;
      resultSeen = true;
    }
  }
  resetPeephole();
  std::vector<uint32_t> parked(count);
  for (size_t k = count; k-- > 0;) {
    parked[k] = acquireScratch(WasmTypeSlot);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(parked[k], out);
  }
  out.push_back(WasmOpI64Const);
  appendS64Leb(1, out);
  out.push_back(WasmOpI64Sub);
  out.push_back(WasmOpI32WrapI64);
  if (count > 0) {
    const uint32_t index = acquireScratch(WasmTypeI32);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(index, out);
    for (const uint32_t local : parked) {
      out.push_back(WasmOpLocalGet);
      appendU32Leb(local, out);
    }
    out.push_back(WasmOpLocalGet);
    appendU32Leb(index, out);
  }
  out.push_back(WasmOpCallIndirect);
  appendU32Leb(runtime.indirectTypeIndex[count], out);
  out.push_back(0x00);
  if (returnsValue) {
    emitWasmSlotConversion(WasmTypeSlot, resultType, out);
  } else {
    out.push_back(WasmOpDrop);
  }
  if (layout.addressed && runtime.hasHeap) {
    emitWasmFramePointerReload(layout, runtime, out);
  }
  return true;
}

bool emitCallHostOp(const SsaInstruction &inst,
                    const WasmRuntimeContext &runtime,
                    const std::string &functionName,
                    const std::function<uint32_t(uint8_t)> &acquireScratch,
                    const std::function<void()> &resetPeephole,
                    std::vector<uint8_t> &out,
                    std::string &error) {
  resetPeephole();
  const FloatTextHost floatKind = inst.imm < runtime.floatHostKinds.size()
                                      ? runtime.floatHostKinds[static_cast<size_t>(inst.imm)]
                                      : FloatTextHost::None;
  if (floatKind != FloatTextHost::None) {
    const bool isFormat = floatKind == FloatTextHost::Format;
    const WasmFloatHelper helper =
        isFormat
            ? WasmFloatHelper::FormatF64
            : (floatKind == FloatTextHost::Ok ? WasmFloatHelper::F64Ok : WasmFloatHelper::ParseF64);
    out.push_back(WasmOpCall);
    appendU32Leb(runtime.floatFunction[static_cast<size_t>(helper)], out);
    const IrHostValueKind ret = inst.imm < runtime.textHostReturns.size()
                                    ? runtime.textHostReturns[static_cast<size_t>(inst.imm)]
                                    : IrHostValueKind::I64;
    if (floatKind != FloatTextHost::Parse &&
        (ret == IrHostValueKind::I32 || ret == IrHostValueKind::Bool)) {
      out.push_back(WasmOpI32WrapI64);
    }
    return true;
  }

  const NativeTextHost textKind = inst.imm < runtime.textHostKinds.size()
                                      ? runtime.textHostKinds[static_cast<size_t>(inst.imm)]
                                      : NativeTextHost::NotText;
  WasmTextHelper textHelper = WasmTextHelper::Alloc;
  bool isTextCall = true;
  switch (textKind) {
  case NativeTextHost::Alloc:
    textHelper = WasmTextHelper::Alloc;
    break;
  case NativeTextHost::TryAlloc:
    textHelper = WasmTextHelper::TryAlloc;
    break;
  case NativeTextHost::Free:
    textHelper = WasmTextHelper::Free;
    break;
  case NativeTextHost::Capacity:
    textHelper = WasmTextHelper::Capacity;
    break;
  case NativeTextHost::Length:
    textHelper = WasmTextHelper::Length;
    break;
  case NativeTextHost::Usable:
    textHelper = WasmTextHelper::Usable;
    break;
  case NativeTextHost::SetLimit:
    textHelper = WasmTextHelper::SetLimit;
    break;
  case NativeTextHost::ArenaBegin:
    textHelper = WasmTextHelper::ArenaBegin;
    break;
  case NativeTextHost::ArenaEnd:
    textHelper = WasmTextHelper::ArenaEnd;
    break;
  case NativeTextHost::Move:
    textHelper = WasmTextHelper::MoveBytes;
    break;
  case NativeTextHost::Fill:
    textHelper = WasmTextHelper::FillBytes;
    break;
  case NativeTextHost::Compare:
    textHelper = WasmTextHelper::CompareBytes;
    break;
  case NativeTextHost::Find:
    textHelper = WasmTextHelper::FindByte;
    break;
  case NativeTextHost::Literal:
    textHelper = WasmTextHelper::Literal;
    break;
  case NativeTextHost::Argument:
    textHelper = WasmTextHelper::Argument;
    break;
  default:
    isTextCall = false;
    break;
  }
  if (isTextCall && runtime.hasText) {
    if ((textHelper == WasmTextHelper::Literal || textHelper == WasmTextHelper::Argument) &&
        !runtime.enabled) {
      error =
          "wasm emitter string literals and entry arguments need the WASI profile in function: " +
          functionName;
      return false;
    }
    out.push_back(WasmOpCall);
    appendU32Leb(runtime.textFunction[static_cast<size_t>(textHelper)], out);
    const bool arenaCall =
        textHelper == WasmTextHelper::ArenaBegin || textHelper == WasmTextHelper::ArenaEnd;
    const IrHostValueKind ret = inst.imm < runtime.textHostReturns.size()
                                    ? runtime.textHostReturns[static_cast<size_t>(inst.imm)]
                                    : IrHostValueKind::I64;
    if (textHelper == WasmTextHelper::Free || textHelper == WasmTextHelper::SetLimit || arenaCall ||
        textHelper == WasmTextHelper::MoveBytes || textHelper == WasmTextHelper::FillBytes) {
      if (ret != IrHostValueKind::Void) {
        out.push_back(WasmOpI64Const);
        appendS64Leb(0, out);
      }
    } else if (ret == IrHostValueKind::I32 || ret == IrHostValueKind::Bool) {
      out.push_back(WasmOpI32WrapI64);
    }
    return true;
  }

  if (inst.imm >= runtime.statHostImports.size() ||
      !runtime.statHostImports[static_cast<size_t>(inst.imm)]) {
    error =
        "wasm emitter host call that is not a string heap statistic in function: " + functionName;
    return false;
  }
  emitWasmStringHeapStat(acquireScratch(WasmTypeI64), runtime, out);
  return true;
}

bool emitAtomicOp(const SsaInstruction &inst,
                  const WasmRuntimeContext &runtime,
                  const std::function<uint32_t(uint8_t)> &acquireScratch,
                  const std::function<void()> &resetPeephole,
                  std::vector<uint8_t> &out) {
  const size_t valueCount =
      inst.op == IrOpcode::AtomicLoad ? 0u : (inst.op == IrOpcode::AtomicCompareExchange ? 2u : 1u);
  const bool narrow = inst.imm == 32;
  resetPeephole();
  WasmAsm a(out);
  std::vector<uint32_t> values(valueCount);
  for (size_t k = 0; k < valueCount; ++k) {
    if (narrow) {
      a.i32WrapI64();
      a.i64ExtendI32S();
    }
    values[k] = acquireScratch(WasmTypeSlot);
    a.localSet(values[k]);
  }
  a.call(runtime.atomicCellFunction != 0 ? runtime.atomicCellFunction
                                         : runtime.slotAddressFunction);
  const uint32_t cell = acquireScratch(WasmTypeI32);
  a.localSet(cell);
  const uint32_t before = acquireScratch(WasmTypeSlot);
  const auto loadBefore = [&]() {
    a.localGet(cell);
    a.i64Load(0);
    if (narrow) {
      a.i32WrapI64();
      a.i64ExtendI32S();
    }
    a.localSet(before);
  };
  const auto store = [&](uint32_t value) {
    a.localGet(cell);
    a.localGet(value);
    a.i64Store(0);
  };
  switch (inst.op) {
  case IrOpcode::AtomicLoad:
    loadBefore();
    a.localGet(before);
    return true;
  case IrOpcode::AtomicStore:
    store(values[0]);
    return true;
  case IrOpcode::AtomicAdd:
    loadBefore();
    a.localGet(cell);
    a.localGet(before);
    a.localGet(values[0]);
    a.i64Add();
    if (narrow) {
      a.i32WrapI64();
      a.i64ExtendI32S();
    }
    a.i64Store(0);
    a.localGet(before);
    return true;
  case IrOpcode::AtomicExchange:
    loadBefore();
    store(values[0]);
    a.localGet(before);
    return true;
  default:
    break;
  }
  // AtomicCompareExchange: values[0] is desired, values[1] is expected.
  loadBefore();
  a.localGet(before);
  a.localGet(values[1]);
  a.i64Eq();
  a.ifThen();
  store(values[0]);
  a.end();
  a.localGet(before);
  a.localGet(values[1]);
  a.i64Eq();
  return true;
}

bool emitSyncOp(const SsaInstruction &inst,
                const WasmRuntimeContext &runtime,
                const std::function<uint32_t(uint8_t)> &acquireScratch,
                const std::function<void()> &resetPeephole,
                std::vector<uint8_t> &out) {
  const size_t operands = inst.op == IrOpcode::ConditionWait ? 2u : 1u;
  resetPeephole();
  WasmAsm a(out);
  const uint32_t first = acquireScratch(WasmTypeI32);
  a.call(runtime.slotAddressFunction);
  a.localSet(first);
  if (operands == 2u) {
    a.call(runtime.slotAddressFunction);
    a.drop();
  }
  emitWasmSyncOperation(inst.op, out, runtime, first);
  return true;
}

} // namespace

bool getStructuredOpWantedTypes(const SsaInstruction &inst,
                                const WasmLocalLayout &layout,
                                const std::vector<WasmFunctionType> &functionTypes,
                                const WasmRuntimeContext &runtime,
                                const std::string &functionName,
                                std::vector<uint8_t> &wanted,
                                uint8_t &result,
                                std::string &error) {
  wanted.clear();
  result = WasmTypeUnknown;
  if (inst.kind == SsaInstructionKind::Cast) {
    wanted = {WasmTypeUnknown};
    return true;
  }
  if (isWasmSimdOpcode(inst.op)) {
    return getStructuredSimdWantedTypes(inst, wanted, result, error);
  }
  switch (inst.op) {
  case IrOpcode::LoadLocal:
    if (inst.imm >= layout.localTypes.size()) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    result = layout.localTypes[static_cast<size_t>(inst.imm)];
    return true;
  case IrOpcode::StoreLocal:
    if (inst.imm >= layout.irLocalCount) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    wanted = {layout.localTypes[static_cast<size_t>(inst.imm)]};
    return true;
  case IrOpcode::Call:
  case IrOpcode::CallVoid: {
    if (inst.imm >= functionTypes.size()) {
      error = "wasm emitter invalid call target in function: " + functionName;
      return false;
    }
    const WasmFunctionType &callee = functionTypes[static_cast<size_t>(inst.imm)];
    wanted = callee.params;
    if (inst.op == IrOpcode::Call && !callee.results.empty()) {
      result = callee.results[0];
    }
    return true;
  }
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid: {
    const size_t count = static_cast<size_t>(inst.imm);
    wanted.assign(count + 1, WasmTypeSlot);
    wanted[0] = WasmTypeI64;
    return true;
  }
  case IrOpcode::CallHost: {
    bool hasResult = false;
    return wasmCallHostTypeInfo(inst, runtime, functionName, result, hasResult, &wanted, error);
  }
  case IrOpcode::LoadStringByte:
    wanted = {WasmTypeI64};
    result = WasmTypeI32;
    return true;
  case IrOpcode::LoadStringLength:
    wanted = {WasmTypeI64};
    result = WasmTypeI64;
    return true;
  case IrOpcode::FunctionAddress:
  case IrOpcode::AddressOfLocal:
    result = WasmTypeI64;
    return true;
  case IrOpcode::HeapAlloc:
  case IrOpcode::HeapAllocBytes:
  case IrOpcode::LoadU8:
    wanted = {WasmTypeI64};
    result = WasmTypeI64;
    return true;
  case IrOpcode::HeapFree:
    wanted = {WasmTypeI64};
    return true;
  case IrOpcode::HeapRealloc:
  case IrOpcode::StoreU8:
    wanted = {WasmTypeI64, WasmTypeI64};
    result = WasmTypeI64;
    return true;
  case IrOpcode::LoadIndirect:
    wanted = {WasmTypeI64};
    result = WasmTypeSlot;
    return true;
  case IrOpcode::StoreIndirect:
    wanted = {WasmTypeI64, WasmTypeSlot};
    result = WasmTypeSlot;
    return true;
  case IrOpcode::AtomicLoad:
    wanted = {WasmTypeI64};
    result = WasmTypeSlot;
    return true;
  case IrOpcode::AtomicStore:
    wanted = {WasmTypeI64, WasmTypeSlot};
    return true;
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
    wanted = {WasmTypeI64, WasmTypeSlot};
    result = WasmTypeSlot;
    return true;
  case IrOpcode::AtomicCompareExchange:
    wanted = {WasmTypeI64, WasmTypeSlot, WasmTypeSlot};
    result = WasmTypeI32;
    return true;
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
  case IrOpcode::ConditionNotify:
    wanted = {WasmTypeI64};
    return true;
  case IrOpcode::ConditionWait:
    wanted = {WasmTypeI64, WasmTypeI64};
    return true;
  default:
    if (!wasmOpSignature(inst.op, wanted, result)) {
      error = "wasm emitter unsupported opcode in function " + functionName + ": " +
              std::to_string(static_cast<uint32_t>(inst.op));
      return false;
    }
    return true;
  }
}

bool emitStructuredInstructionOp(const SsaInstruction &inst,
                                 const WasmLocalLayout &layout,
                                 const std::vector<WasmFunctionType> &functionTypes,
                                 const WasmRuntimeContext &runtime,
                                 const std::string &functionName,
                                 const std::function<uint32_t(uint8_t)> &acquireScratch,
                                 const std::function<void()> &releaseAllScratch,
                                 const std::function<void()> &resetPeephole,
                                 const std::function<void(uint32_t)> &emitLocalGet,
                                 const std::function<void(uint32_t)> &emitLocalSet,
                                 std::vector<uint8_t> &out,
                                 std::string &error) {
  releaseAllScratch();
  if (isWasmSimdOpcode(inst.op)) {
    return emitStructuredSimdOp(
        inst, runtime, functionName, acquireScratch, resetPeephole, out, error);
  }
  switch (inst.op) {
  case IrOpcode::LoadLocal:
    if (inst.imm >= layout.irLocalCount) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    if (layout.addressed) {
      resetPeephole();
      const uint8_t localType = layout.localTypes[static_cast<size_t>(inst.imm)];
      const uint8_t type = localType == WasmTypeUnknown ? WasmTypeSlot : localType;
      emitWasmFrameLoad(inst.imm, layout, out);
      emitWasmSlotConversion(WasmTypeSlot, type, out);
      return true;
    }
    emitLocalGet(static_cast<uint32_t>(inst.imm));
    return true;
  case IrOpcode::StoreLocal:
    if (inst.imm >= layout.irLocalCount) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    if (layout.addressed) {
      resetPeephole();
      const uint8_t localType = layout.localTypes[static_cast<size_t>(inst.imm)];
      emitWasmSlotConversion(
          localType == WasmTypeUnknown ? WasmTypeSlot : localType, WasmTypeSlot, out);
      const uint32_t raw = acquireScratch(WasmTypeSlot);
      out.push_back(WasmOpLocalSet);
      appendU32Leb(raw, out);
      emitWasmFrameStore(inst.imm, raw, layout, out);
      return true;
    }
    emitLocalSet(static_cast<uint32_t>(inst.imm));
    return true;
  case IrOpcode::AddressOfLocal:
    if (!layout.addressed || inst.imm >= layout.irLocalCount) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    resetPeephole();
    emitWasmAddressOfLocal(inst.imm, layout, out);
    return true;
  case IrOpcode::FunctionAddress:
    resetPeephole();
    out.push_back(WasmOpI64Const);
    appendS64Leb(static_cast<int64_t>(inst.imm) + 1, out);
    return true;
  case IrOpcode::LoadStringByte: {
    if (!runtime.hasStringByteFault || inst.imm >= runtime.stringPtrs.size()) {
      error = "wasm emitter invalid string index in function: " + functionName;
      return false;
    }
    resetPeephole();
    const size_t stringIndex = static_cast<size_t>(inst.imm);
    emitWasmStringByteLoad(acquireScratch(WasmTypeI64),
                           runtime.stringPtrs[stringIndex],
                           runtime.stringLens[stringIndex],
                           runtime,
                           out);
    return true;
  }
  case IrOpcode::LoadStringLength:
    if (!runtime.hasStringLength) {
      error = "wasm emitter missing string length runtime support in function: " + functionName;
      return false;
    }
    resetPeephole();
    emitWasmStringLengthLoad(acquireScratch(WasmTypeI64),
                             static_cast<uint32_t>(runtime.stringPtrs.size()),
                             runtime,
                             out);
    return true;
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid:
    return emitIndirectCallOp(inst,
                              layout,
                              functionTypes,
                              runtime,
                              functionName,
                              acquireScratch,
                              resetPeephole,
                              out,
                              error);
  case IrOpcode::CallHost:
    return emitCallHostOp(inst, runtime, functionName, acquireScratch, resetPeephole, out, error);
  case IrOpcode::HeapAlloc:
  case IrOpcode::HeapFree:
  case IrOpcode::HeapRealloc: {
    if (!runtime.hasHeap) {
      error = "wasm emitter heap opcode without a heap in function: " + functionName;
      return false;
    }
    const WasmHeapHelper helper =
        inst.op == IrOpcode::HeapAlloc
            ? WasmHeapHelper::Alloc
            : (inst.op == IrOpcode::HeapFree ? WasmHeapHelper::Free : WasmHeapHelper::Realloc);
    resetPeephole();
    out.push_back(WasmOpCall);
    appendU32Leb(runtime.heapFunction[static_cast<size_t>(helper)], out);
    return true;
  }
  case IrOpcode::HeapAllocBytes:
    if (!runtime.hasBytes) {
      error = "wasm emitter byte region opcode without byte regions in function: " + functionName;
      return false;
    }
    resetPeephole();
    out.push_back(WasmOpCall);
    appendU32Leb(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::Alloc)], out);
    return true;
  case IrOpcode::LoadIndirect:
    resetPeephole();
    emitWasmIndirectLoad(runtime, out);
    return true;
  case IrOpcode::StoreIndirect: {
    resetPeephole();
    const uint32_t raw = acquireScratch(WasmTypeSlot);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(raw, out);
    emitWasmIndirectStore(raw, runtime, out);
    return true;
  }
  case IrOpcode::LoadU8:
    resetPeephole();
    if (runtime.hasBytes) {
      out.push_back(WasmOpCall);
      appendU32Leb(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::LoadU8)], out);
      return true;
    }
    emitWasmIndirectLoad(runtime, out);
    out.push_back(WasmOpI64Const);
    appendS64Leb(0xff, out);
    out.push_back(WasmOpI64And);
    return true;
  case IrOpcode::StoreU8: {
    resetPeephole();
    if (runtime.hasBytes) {
      out.push_back(WasmOpCall);
      appendU32Leb(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::StoreU8)], out);
      return true;
    }
    out.push_back(WasmOpI64Const);
    appendS64Leb(0xff, out);
    out.push_back(WasmOpI64And);
    const uint32_t byteLocal = acquireScratch(WasmTypeI64);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(byteLocal, out);
    emitWasmIndirectStore(byteLocal, runtime, out);
    return true;
  }
  case IrOpcode::AtomicLoad:
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
  case IrOpcode::AtomicCompareExchange:
    return emitAtomicOp(inst, runtime, acquireScratch, resetPeephole, out);
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
  case IrOpcode::ConditionWait:
  case IrOpcode::ConditionNotify:
    return emitSyncOp(inst, runtime, acquireScratch, resetPeephole, out);
  default: {
    resetPeephole();
    IrInstruction ir;
    ir.op = inst.op;
    ir.imm = inst.imm;
    if (!emitSimpleInstruction(ir, layout, functionTypes, runtime, out, error, functionName)) {
      return false;
    }
    if (inst.op == IrOpcode::FileReadByte && layout.addressed && inst.imm < layout.irLocalCount) {
      const uint32_t raw = acquireScratch(WasmTypeSlot);
      out.push_back(WasmOpLocalGet);
      appendU32Leb(static_cast<uint32_t>(inst.imm), out);
      emitWasmSlotConversion(layout.localTypes[static_cast<size_t>(inst.imm)], WasmTypeSlot, out);
      out.push_back(WasmOpLocalSet);
      appendU32Leb(raw, out);
      emitWasmFrameStore(inst.imm, raw, layout, out);
    }
    return true;
  }
  }
}

bool isStructuredPureConstant(IrOpcode op) {
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
  case IrOpcode::FunctionAddress:
    return true;
  default:
    return false;
  }
}

bool isStructuredPureOp(IrOpcode op) {
  switch (op) {
  case IrOpcode::PushI32:
  case IrOpcode::PushI64:
  case IrOpcode::PushF32:
  case IrOpcode::PushF64:
  case IrOpcode::FunctionAddress:
  case IrOpcode::AddressOfLocal:
  case IrOpcode::LoadLocal:
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::NegI32:
  case IrOpcode::SextI32:
  case IrOpcode::AndI32:
  case IrOpcode::OrI32:
  case IrOpcode::XorI32:
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
  case IrOpcode::AddI64:
  case IrOpcode::SubI64:
  case IrOpcode::MulI64:
  case IrOpcode::NegI64:
  case IrOpcode::ZextU8:
  case IrOpcode::AndI64:
  case IrOpcode::OrI64:
  case IrOpcode::XorI64:
  case IrOpcode::ShlI64:
  case IrOpcode::ShrI64:
  case IrOpcode::ShrU64:
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGeI32:
  case IrOpcode::CmpEqI64:
  case IrOpcode::CmpNeI64:
  case IrOpcode::CmpLtI64:
  case IrOpcode::CmpLeI64:
  case IrOpcode::CmpGtI64:
  case IrOpcode::CmpGeI64:
  case IrOpcode::CmpLtU64:
  case IrOpcode::CmpLeU64:
  case IrOpcode::CmpGtU64:
  case IrOpcode::CmpGeU64:
  case IrOpcode::AddF32:
  case IrOpcode::SubF32:
  case IrOpcode::MulF32:
  case IrOpcode::DivF32:
  case IrOpcode::NegF32:
  case IrOpcode::AddF64:
  case IrOpcode::SubF64:
  case IrOpcode::MulF64:
  case IrOpcode::DivF64:
  case IrOpcode::NegF64:
  case IrOpcode::FmaF32:
  case IrOpcode::FmaF64:
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGeF32:
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF64:
  case IrOpcode::ConvertI32ToF32:
  case IrOpcode::ConvertI32ToF64:
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertI64ToF64:
  case IrOpcode::ConvertU64ToF32:
  case IrOpcode::ConvertU64ToF64:
  case IrOpcode::ConvertF32ToI32:
  case IrOpcode::ConvertF64ToI32:
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF32ToU64:
  case IrOpcode::ConvertF64ToI64:
  case IrOpcode::ConvertF64ToU64:
  case IrOpcode::ConvertF32ToF64:
  case IrOpcode::ConvertF64ToF32:
  case IrOpcode::SimdSplat:
  case IrOpcode::SimdExtractLane:
  case IrOpcode::SimdReplaceLane:
  case IrOpcode::SimdUnary:
  case IrOpcode::SimdBinary:
  case IrOpcode::SimdTernary:
  case IrOpcode::SimdCmp:
  case IrOpcode::SimdShuffle:
  case IrOpcode::SimdSelect:
    return true;
  default:
    return false;
  }
}

} // namespace primec
