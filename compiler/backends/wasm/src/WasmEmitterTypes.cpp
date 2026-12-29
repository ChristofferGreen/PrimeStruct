#include "WasmEmitterInternal.h"
#include "primec/ir/IrSimd.h"

#include <string>
#include <vector>

namespace primec {

namespace {

bool isInteger(uint8_t type) {
  return type == WasmTypeI32 || type == WasmTypeI64;
}

// The operand and result types of an instruction with a fixed signature; operands run from the bottom of the stack to
// the top. False for an instruction the emitter handles itself or does not know.
struct OpSignature {
  std::vector<uint8_t> operands;
  uint8_t result = WasmTypeUnknown;
};

bool opSignature(IrOpcode op, OpSignature &sig) {
  constexpr uint8_t I32 = WasmTypeI32;
  constexpr uint8_t I64 = WasmTypeI64;
  constexpr uint8_t F32 = WasmTypeF32;
  constexpr uint8_t F64 = WasmTypeF64;
  switch (op) {
  case IrOpcode::PushI32:
    sig = {{}, I32};
    return true;
  case IrOpcode::PushI64:
    sig = {{}, I64};
    return true;
  case IrOpcode::PushF32:
    sig = {{}, F32};
    return true;
  case IrOpcode::PushF64:
    sig = {{}, F64};
    return true;
  case IrOpcode::AddI32:
  case IrOpcode::SubI32:
  case IrOpcode::MulI32:
  case IrOpcode::DivI32:
  case IrOpcode::AndI32:
  case IrOpcode::OrI32:
  case IrOpcode::XorI32:
  case IrOpcode::ShlI32:
  case IrOpcode::ShrI32:
    sig = {{I32, I32}, I32};
    return true;
  case IrOpcode::NegI32:
  case IrOpcode::SextI32:
    sig = {{I32}, I32};
    return true;
  case IrOpcode::AddI64:
  case IrOpcode::SubI64:
  case IrOpcode::MulI64:
  case IrOpcode::DivI64:
  case IrOpcode::DivU64:
  case IrOpcode::AndI64:
  case IrOpcode::OrI64:
  case IrOpcode::XorI64:
  case IrOpcode::ShlI64:
  case IrOpcode::ShrI64:
  case IrOpcode::ShrU64:
    sig = {{I64, I64}, I64};
    return true;
  case IrOpcode::NegI64:
  case IrOpcode::ZextU8:
    sig = {{I64}, I64};
    return true;
  case IrOpcode::CmpEqI32:
  case IrOpcode::CmpNeI32:
  case IrOpcode::CmpLtI32:
  case IrOpcode::CmpLeI32:
  case IrOpcode::CmpGtI32:
  case IrOpcode::CmpGeI32:
    sig = {{I32, I32}, I32};
    return true;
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
    sig = {{I64, I64}, I32};
    return true;
  case IrOpcode::AddF32:
  case IrOpcode::SubF32:
  case IrOpcode::MulF32:
  case IrOpcode::DivF32:
    sig = {{F32, F32}, F32};
    return true;
  case IrOpcode::NegF32:
    sig = {{F32}, F32};
    return true;
  case IrOpcode::AddF64:
  case IrOpcode::SubF64:
  case IrOpcode::MulF64:
  case IrOpcode::DivF64:
    sig = {{F64, F64}, F64};
    return true;
  case IrOpcode::NegF64:
    sig = {{F64}, F64};
    return true;
  case IrOpcode::FmaF32:
    sig = {{F32, F32, F32}, F32};
    return true;
  case IrOpcode::FmaF64:
    sig = {{F64, F64, F64}, F64};
    return true;
  case IrOpcode::CmpEqF32:
  case IrOpcode::CmpNeF32:
  case IrOpcode::CmpLtF32:
  case IrOpcode::CmpLeF32:
  case IrOpcode::CmpGtF32:
  case IrOpcode::CmpGeF32:
    sig = {{F32, F32}, I32};
    return true;
  case IrOpcode::CmpEqF64:
  case IrOpcode::CmpNeF64:
  case IrOpcode::CmpLtF64:
  case IrOpcode::CmpLeF64:
  case IrOpcode::CmpGtF64:
  case IrOpcode::CmpGeF64:
    sig = {{F64, F64}, I32};
    return true;
  case IrOpcode::ConvertI32ToF32:
    sig = {{I32}, F32};
    return true;
  case IrOpcode::ConvertI32ToF64:
    sig = {{I32}, F64};
    return true;
  case IrOpcode::ConvertI64ToF32:
  case IrOpcode::ConvertU64ToF32:
    sig = {{I64}, F32};
    return true;
  case IrOpcode::ConvertI64ToF64:
  case IrOpcode::ConvertU64ToF64:
    sig = {{I64}, F64};
    return true;
  case IrOpcode::ConvertF32ToI32:
    sig = {{F32}, I32};
    return true;
  case IrOpcode::ConvertF64ToI32:
    sig = {{F64}, I32};
    return true;
  case IrOpcode::ConvertF32ToI64:
  case IrOpcode::ConvertF32ToU64:
    sig = {{F32}, I64};
    return true;
  case IrOpcode::ConvertF64ToI64:
  case IrOpcode::ConvertF64ToU64:
    sig = {{F64}, I64};
    return true;
  case IrOpcode::ConvertF32ToF64:
    sig = {{F32}, F64};
    return true;
  case IrOpcode::ConvertF64ToF32:
    sig = {{F64}, F32};
    return true;
  case IrOpcode::PushArgc:
    sig = {{}, I32};
    return true;
  case IrOpcode::PrintI32:
    sig = {{I32}, WasmTypeUnknown};
    return true;
  case IrOpcode::PrintI64:
  case IrOpcode::PrintU64:
  case IrOpcode::PrintStringDynamic:
    sig = {{I64}, WasmTypeUnknown};
    return true;
  case IrOpcode::PrintString:
    sig = {{}, WasmTypeUnknown};
    return true;
  case IrOpcode::PrintArgv:
  case IrOpcode::PrintArgvUnsafe:
    sig = {{I32}, WasmTypeUnknown};
    return true;
  // A file handle is the VM's i64: the descriptor, or `errno << 32` for a failed open.
  case IrOpcode::FileOpenRead:
  case IrOpcode::FileOpenWrite:
  case IrOpcode::FileOpenAppend:
    sig = {{}, I64};
    return true;
  case IrOpcode::FileOpenReadDynamic:
  case IrOpcode::FileOpenWriteDynamic:
  case IrOpcode::FileOpenAppendDynamic:
    sig = {{I64}, I64};
    return true;
  case IrOpcode::FileClose:
  case IrOpcode::FileReadByte:
  case IrOpcode::FileFlush:
  case IrOpcode::FileWriteString:
  case IrOpcode::FileWriteNewline:
    sig = {{I64}, I32};
    return true;
  case IrOpcode::FileWriteStringDynamic:
  case IrOpcode::FileWriteI64:
  case IrOpcode::FileWriteU64:
    sig = {{I64, I64}, I32};
    return true;
  case IrOpcode::FileWriteByte:
  case IrOpcode::FileWriteI32:
    sig = {{I64, I32}, I32};
    return true;
  case IrOpcode::ReturnI32:
    sig = {{I32}, WasmTypeUnknown};
    return true;
  case IrOpcode::ReturnI64:
    sig = {{I64}, WasmTypeUnknown};
    return true;
  case IrOpcode::ReturnF32:
    sig = {{F32}, WasmTypeUnknown};
    return true;
  case IrOpcode::ReturnF64:
    sig = {{F64}, WasmTypeUnknown};
    return true;
  case IrOpcode::ReturnVoid:
  case IrOpcode::Trap:
    sig = {{}, WasmTypeUnknown};
    return true;
  default:
    return false;
  }
}

} // namespace

// Records that a value of `type` is stored into local `index` (inference): the local becomes the wider type.
bool observeWasmLocalStore(WasmLocalLayout &layout,
                           uint64_t index,
                           uint8_t type,
                           std::string &error,
                           const std::string &fn) {
  if (type == WasmTypeUnknown || index >= layout.localTypes.size()) {
    return true;
  }
  uint8_t merged = WasmTypeUnknown;
  if (!mergeWasmTypes(layout.localTypes[static_cast<size_t>(index)], type, merged)) {
    error = "wasm emitter local holds values of different kinds in function: " + fn;
    return false;
  }
  if (merged != layout.localTypes[static_cast<size_t>(index)]) {
    layout.localTypes[static_cast<size_t>(index)] = merged;
    layout.typeState.changed = true;
  }
  return true;
}

bool wasmOpSignature(IrOpcode op, std::vector<uint8_t> &operands, uint8_t &result) {
  OpSignature sig;
  const bool known = opSignature(op, sig);
  operands = sig.operands;
  result = sig.result;
  return known;
}

bool isWasmSupportedOpcode(IrOpcode op) {
  switch (op) {
  case IrOpcode::LoadLocal:
  case IrOpcode::StoreLocal:
  case IrOpcode::Call:
  case IrOpcode::CallVoid:
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid:
  case IrOpcode::CallHost:
  case IrOpcode::LoadStringByte:
  case IrOpcode::LoadStringLength:
  case IrOpcode::FunctionAddress:
  case IrOpcode::HeapAlloc:
  case IrOpcode::HeapRealloc:
  case IrOpcode::HeapFree:
  case IrOpcode::HeapAllocBytes:
  case IrOpcode::LoadU8:
  case IrOpcode::StoreU8:
  case IrOpcode::LoadIndirect:
  case IrOpcode::StoreIndirect:
  case IrOpcode::AtomicLoad:
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
  case IrOpcode::AtomicCompareExchange:
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
  case IrOpcode::ConditionWait:
  case IrOpcode::ConditionNotify:
  case IrOpcode::AddressOfLocal:
    return true;
  default: {
    if (isSimdOpcode(op)) {
      return true;
    }
    OpSignature sig;
    return opSignature(op, sig);
  }
  }
}

bool mergeWasmTypes(uint8_t current, uint8_t incoming, uint8_t &merged) {
  if (current == WasmTypeUnknown || current == incoming) {
    merged = incoming;
    return true;
  }
  if (incoming == WasmTypeUnknown) {
    merged = current;
    return true;
  }
  if (current == WasmTypeV128 || incoming == WasmTypeV128) {
    return false;
  }
  if (current == WasmTypeSlot || incoming == WasmTypeSlot) {
    // A raw slot takes any value (an integer is widened, a float is its bits).
    merged = WasmTypeSlot;
    return true;
  }
  if (isInteger(current) && isInteger(incoming)) {
    merged = WasmTypeI64;
    return true;
  }
  return false;
}

} // namespace primec
