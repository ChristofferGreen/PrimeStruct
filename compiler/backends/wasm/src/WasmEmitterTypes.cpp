#include "WasmEmitterAsm.h"
#include "WasmEmitterHeap.h"
#include "WasmEmitterInternal.h"

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace primec {

namespace {

constexpr uint8_t WasmOpLocalGet = 0x20;
constexpr uint8_t WasmOpLocalSet = 0x21;
constexpr uint8_t WasmOpLocalTee = 0x22;
constexpr uint8_t WasmOpI64Const = 0x42;
constexpr uint8_t WasmOpI64And = 0x83;
constexpr uint8_t WasmOpI64Ne = 0x52;
constexpr uint8_t WasmOpI32WrapI64 = 0xa7;
constexpr uint8_t WasmOpI64ExtendI32S = 0xac;
constexpr uint8_t WasmOpI64Sub = 0x7d;
constexpr uint8_t WasmOpCallIndirect = 0x11;
constexpr uint8_t WasmOpDropValue = 0x1a;

bool isInteger(uint8_t type) {
  return type == WasmTypeI32 || type == WasmTypeI64;
}

// Whether a value of type `from` converts to `to` at all: the two integer widths, and a raw slot to or from any type.
bool isConvertible(uint8_t from, uint8_t to) {
  return (isInteger(from) && isInteger(to)) || from == WasmTypeSlot || to == WasmTypeSlot;
}

// The operand and result types of an instruction with a fixed signature; operands run from the bottom of the stack to
// the top. False for an instruction the typed emitter handles itself or does not know.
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
  case IrOpcode::ConvertI64ToI32:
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
  case IrOpcode::ConvertI64ToU8:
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

// The type of the value `depth` places below the top of the tracked stack (0 is the top), unknown when the stack is
// shorter (a value the emitter cannot see, such as one pushed outside a structured block).
uint8_t stackType(const WasmLocalLayout &layout, size_t depth) {
  const std::vector<uint8_t> &stack = layout.typeState.stack;
  if (depth >= stack.size()) {
    return WasmTypeUnknown;
  }
  return stack[stack.size() - 1 - depth];
}

void popTypes(WasmLocalLayout &layout, size_t count) {
  std::vector<uint8_t> &stack = layout.typeState.stack;
  stack.resize(stack.size() > count ? stack.size() - count : 0);
}

void pushType(WasmLocalLayout &layout, uint8_t type) {
  layout.typeState.stack.push_back(type);
}

uint32_t acquireScratch(WasmLocalLayout &layout, uint8_t type) {
  type = wasmValueTypeByte(type);
  for (WasmScratchSlot &slot : layout.typeState.scratch) {
    if (!slot.inUse && slot.type == type) {
      slot.inUse = true;
      return slot.index;
    }
  }
  WasmScratchSlot slot;
  slot.type = type;
  slot.index = layout.totalLocals + static_cast<uint32_t>(layout.typeState.scratch.size());
  slot.inUse = true;
  layout.typeState.scratch.push_back(slot);
  return slot.index;
}

void releaseScratch(WasmLocalLayout &layout) {
  for (WasmScratchSlot &slot : layout.typeState.scratch) {
    slot.inUse = false;
  }
}

// Converts the value on top of the stack from one type to another: narrowing an i64 wraps modulo 2^32, widening an i32
// sign-extends (an i32 is a signed 32-bit value in a 64-bit IR slot).
bool emitConversion(uint8_t from,
                    uint8_t to,
                    std::vector<uint8_t> &out,
                    std::string &error,
                    const std::string &fn) {
  if (from == WasmTypeUnknown || to == WasmTypeUnknown || from == to) {
    return true;
  }
  if (from == WasmTypeSlot || to == WasmTypeSlot) {
    emitWasmSlotConversion(from, to, out);
    return true;
  }
  if (from == WasmTypeI64 && to == WasmTypeI32) {
    out.push_back(WasmOpI32WrapI64);
    return true;
  }
  if (from == WasmTypeI32 && to == WasmTypeI64) {
    out.push_back(WasmOpI64ExtendI32S);
    return true;
  }
  error = "wasm emitter value type mismatch in function: " + fn;
  return false;
}

bool needsConversion(uint8_t from, uint8_t to) {
  return from != WasmTypeUnknown && to != WasmTypeUnknown && from != to;
}

// Converts the top `wanted.size()` stack values (bottom to top) to the wanted types. A mismatch below the top parks the
// values above it in scratch locals while it is converted.
bool coerceOperands(WasmLocalLayout &layout,
                    const std::vector<uint8_t> &wanted,
                    std::vector<uint8_t> &out,
                    std::string &error,
                    const std::string &fn) {
  const size_t count = wanted.size();
  std::vector<uint8_t> actual(count);
  size_t firstMismatch = count;
  for (size_t k = 0; k < count; ++k) {
    actual[k] = stackType(layout, count - 1 - k);
    if (needsConversion(actual[k], wanted[k]) && firstMismatch == count) {
      firstMismatch = k;
    }
  }
  if (firstMismatch == count) {
    return true;
  }
  for (size_t k = firstMismatch; k < count; ++k) {
    if (needsConversion(actual[k], wanted[k]) && !isConvertible(actual[k], wanted[k])) {
      error = "wasm emitter value type mismatch in function: " + fn;
      return false;
    }
  }
  std::vector<uint32_t> parked;
  if (firstMismatch + 1 == count) {
    if (!emitConversion(actual[firstMismatch], wanted[firstMismatch], out, error, fn)) {
      return false;
    }
  } else {
    parked.assign(count, 0);
    for (size_t k = count; k-- > firstMismatch;) {
      parked[k] = acquireScratch(layout, actual[k]);
      out.push_back(WasmOpLocalSet);
      appendU32Leb(parked[k], out);
    }
    for (size_t k = firstMismatch; k < count; ++k) {
      out.push_back(WasmOpLocalGet);
      appendU32Leb(parked[k], out);
      if (!emitConversion(actual[k], wanted[k], out, error, fn)) {
        return false;
      }
    }
  }
  std::vector<uint8_t> &stack = layout.typeState.stack;
  for (size_t k = firstMismatch; k < count; ++k) {
    const size_t position = stack.size() - (count - k);
    if (position < stack.size() && wanted[k] != WasmTypeUnknown) {
      stack[position] = wanted[k];
    }
  }
  return true;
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

bool mergeWasmTypes(uint8_t current, uint8_t incoming, uint8_t &merged) {
  if (current == WasmTypeUnknown || current == incoming) {
    merged = incoming;
    return true;
  }
  if (incoming == WasmTypeUnknown) {
    merged = current;
    return true;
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

bool coerceWasmTopValue(WasmLocalLayout &localLayout,
                        uint8_t type,
                        std::vector<uint8_t> &out,
                        std::string &error,
                        const std::string &functionName) {
  return coerceOperands(localLayout, {type}, out, error, functionName);
}

std::vector<uint8_t> enterWasmBlock(WasmLocalLayout &localLayout) {
  std::vector<uint8_t> outer;
  outer.swap(localLayout.typeState.stack);
  return outer;
}

void leaveWasmBlock(WasmLocalLayout &localLayout, std::vector<uint8_t> &&outerStack) {
  localLayout.typeState.stack = std::move(outerStack);
}

bool consumeWasmCondition(WasmLocalLayout &localLayout,
                          std::vector<uint8_t> &out,
                          std::string &error,
                          const std::string &functionName) {
  const uint8_t type = stackType(localLayout, 0);
  if (type == WasmTypeI64 || type == WasmTypeSlot) {
    // A 64-bit condition is true when it is not zero.
    out.push_back(WasmOpI64Const);
    appendS64Leb(0, out);
    out.push_back(WasmOpI64Ne);
  } else if (type == WasmTypeF32 || type == WasmTypeF64) {
    error = "wasm emitter value type mismatch in function: " + functionName;
    return false;
  }
  popTypes(localLayout, 1);
  return true;
}

// `LoadLocal` of a function with a frame: the slot is read as its raw bits and becomes the type of the local.
static bool emitFrameLoadLocal(const IrInstruction &inst,
                               WasmLocalLayout &layout,
                               std::vector<uint8_t> &out,
                               std::string &error,
                               const std::string &fn) {
  if (inst.imm >= layout.irLocalCount) {
    error = "wasm emitter local index out of range in function: " + fn;
    return false;
  }
  const uint8_t localType = layout.localTypes[static_cast<size_t>(inst.imm)];
  const uint8_t type = localType == WasmTypeUnknown ? WasmTypeSlot : localType;
  emitWasmFrameLoad(inst.imm, layout, out);
  emitWasmSlotConversion(WasmTypeSlot, type, out);
  pushType(layout, type);
  return true;
}

// The lock and condition opcodes on one thread (docs/spec/vm-design.md, Mutexes and Conditions): the operands are slot
// addresses (a wait pops the lock, then the condition), each checked by `slotAddress`; WasmEmitterSync.cpp has what the
// opcode does with them.
static bool emitSyncOperation(const IrInstruction &inst,
                              WasmLocalLayout &layout,
                              const WasmRuntimeContext &runtime,
                              std::vector<uint8_t> &out,
                              std::string &error,
                              const std::string &fn) {
  const size_t operands = inst.op == IrOpcode::ConditionWait ? 2 : 1;
  if (!coerceOperands(layout, std::vector<uint8_t>(operands, WasmTypeI64), out, error, fn)) {
    return false;
  }
  WasmAsm a(out);
  const uint32_t first = acquireScratch(layout, WasmTypeI32);
  a.call(runtime.slotAddressFunction);
  a.localSet(first);
  if (operands == 2) {
    a.call(runtime.slotAddressFunction);
    a.drop();
  }
  popTypes(layout, operands);
  emitWasmSyncOperation(inst.op, out, runtime, first);
  return true;
}

// The five atomic opcodes (docs/spec/vm-design.md, Atomics) as plain memory operations: a module has one thread, so
// each is its load and store on the 8 byte cell, the address checked by `atomicCell` (or `slotAddress` without byte
// regions). The operands are the address and then `valueCount` values (the stack holds them bottom to top); a 32-bit
// width keeps the cell sign-extended like every `i32`. The result of a load, add and exchange is a slot, that of a
// compare-exchange an `i32` 1 or 0.
static bool emitAtomicOperation(const IrInstruction &inst,
                                WasmLocalLayout &layout,
                                const WasmRuntimeContext &runtime,
                                std::vector<uint8_t> &out,
                                std::string &error,
                                const std::string &fn) {
  size_t valueCount = 0;
  switch (inst.op) {
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
    valueCount = 1;
    break;
  case IrOpcode::AtomicCompareExchange:
    valueCount = 2;
    break;
  default:
    break;
  }
  std::vector<uint8_t> wanted(valueCount + 1, WasmTypeUnknown);
  wanted[0] = WasmTypeI64;
  if (!coerceOperands(layout, wanted, out, error, fn)) {
    return false;
  }
  const bool narrow = inst.imm == 32;
  // Values from the top (the last operand) down: each becomes a raw slot in a local of its own.
  std::vector<uint8_t> valueTypes(valueCount);
  for (size_t k = 0; k < valueCount; ++k) {
    valueTypes[k] = stackType(layout, k);
  }
  WasmAsm a(out);
  std::vector<uint32_t> values(valueCount);
  for (size_t k = 0; k < valueCount; ++k) {
    emitWasmSlotConversion(valueTypes[k], WasmTypeSlot, out);
    if (narrow) {
      a.i32WrapI64();
      a.i64ExtendI32S();
    }
    values[k] = acquireScratch(layout, WasmTypeSlot);
    a.localSet(values[k]);
  }
  a.call(runtime.atomicCellFunction != 0 ? runtime.atomicCellFunction
                                         : runtime.slotAddressFunction);
  const uint32_t cell = acquireScratch(layout, WasmTypeI32);
  a.localSet(cell);
  const uint32_t before = acquireScratch(layout, WasmTypeSlot);
  popTypes(layout, valueCount + 1);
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
    pushType(layout, WasmTypeSlot);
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
    pushType(layout, WasmTypeSlot);
    return true;
  case IrOpcode::AtomicExchange:
    loadBefore();
    store(values[0]);
    a.localGet(before);
    pushType(layout, WasmTypeSlot);
    return true;
  default:
    break;
  }
  // AtomicCompareExchange: values[0] is the desired value, values[1] the expected one.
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
  pushType(layout, WasmTypeI32);
  return true;
}

// `CallIndirect` and `CallIndirectVoid`: the stack holds the address below `imm` arguments. The arguments become raw
// slots, the address minus one becomes the `i32` table index on top, and `call_indirect` calls the thunk that the table
// holds there. The result is a slot that converts to the type the candidate functions return.
static bool emitIndirectCall(const IrInstruction &inst,
                      WasmLocalLayout &layout,
                      const std::vector<WasmFunctionType> &functionTypes,
                      const WasmRuntimeContext &runtime,
                      std::vector<uint8_t> &out,
                      std::string &error,
                      const std::string &fn) {
  WasmTypeState &state = layout.typeState;
  const size_t count = static_cast<size_t>(inst.imm);
  const bool returnsValue = inst.op == IrOpcode::CallIndirect;
  uint8_t resultType = WasmTypeI64;
  bool resultSeen = false;
  for (size_t f = 0; f < functionTypes.size() && f < runtime.addressTaken.size(); ++f) {
    if (!runtime.addressTaken[f] || functionTypes[f].params.size() != count) {
      continue;
    }
    // The parameters of a function reached through an address have the types the calls pass.
    if (state.inferring && state.observedParams != nullptr) {
      std::vector<uint8_t> &observed = (*state.observedParams)[f];
      for (size_t k = 0; k < count && k < observed.size(); ++k) {
        uint8_t merged = WasmTypeUnknown;
        if (!mergeWasmTypes(observed[k], stackType(layout, count - 1 - k), merged)) {
          error = "wasm emitter call passes values of different kinds in function: " + fn;
          return false;
        }
        if (merged != observed[k]) {
          observed[k] = merged;
          state.changed = true;
        }
      }
    }
    if (returnsValue && !functionTypes[f].results.empty()) {
      // The functions an address may name return the widest of their types, as the branches of a join do.
      uint8_t merged = WasmTypeUnknown;
      if (!mergeWasmTypes(resultSeen ? resultType : WasmTypeUnknown, functionTypes[f].results[0], merged)) {
        error = "wasm emitter indirect call reaches functions that return different kinds in function: " + fn;
        return false;
      }
      resultType = merged;
      resultSeen = true;
    }
  }
  if (!state.inferring) {
    if (count >= runtime.indirectTypeIndex.size() || runtime.indirectTypeIndex[count] == UINT32_MAX) {
      error = "wasm emitter indirect call without a table in function: " + fn;
      return false;
    }
    std::vector<uint8_t> wanted(count + 1, WasmTypeSlot);
    wanted[0] = WasmTypeI64;
    if (!coerceOperands(layout, wanted, out, error, fn)) {
      return false;
    }
    std::vector<uint32_t> parked(count);
    for (size_t k = count; k-- > 0;) {
      parked[k] = acquireScratch(layout, WasmTypeSlot);
      out.push_back(WasmOpLocalSet);
      appendU32Leb(parked[k], out);
    }
    out.push_back(WasmOpI64Const);
    appendS64Leb(1, out);
    out.push_back(WasmOpI64Sub);
    out.push_back(WasmOpI32WrapI64);
    if (count > 0) {
      const uint32_t index = acquireScratch(layout, WasmTypeI32);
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
      out.push_back(WasmOpDropValue);
    }
    if (layout.addressed && runtime.hasHeap) {
      emitWasmFramePointerReload(layout, runtime, out);
    }
  }
  popTypes(layout, count + 1);
  if (returnsValue) {
    pushType(layout, resultType);
  }
  return true;
}

bool emitTypedInstruction(const IrInstruction &inst,
                          WasmLocalLayout &localLayout,
                          const std::vector<WasmFunctionType> &functionTypes,
                          const WasmRuntimeContext &runtime,
                          std::vector<uint8_t> &out,
                          std::string &error,
                          const std::string &functionName) {
  WasmTypeState &state = localLayout.typeState;
  releaseScratch(localLayout);
  switch (inst.op) {
  case IrOpcode::LoadLocal: {
    if (localLayout.addressed) {
      return emitFrameLoadLocal(inst, localLayout, out, error, functionName);
    }
    if (!emitSimpleInstruction(
            inst, localLayout, functionTypes, runtime, out, error, functionName)) {
      return false;
    }
    pushType(localLayout, localLayout.localTypes[static_cast<size_t>(inst.imm)]);
    return true;
  }
  case IrOpcode::StoreLocal: {
    if (inst.imm >= localLayout.irLocalCount) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    const uint8_t valueType = stackType(localLayout, 0);
    if (state.inferring) {
      if (!observeWasmLocalStore(localLayout, inst.imm, valueType, error, functionName)) {
        return false;
      }
    } else if (!coerceOperands(localLayout,
                               {localLayout.localTypes[static_cast<size_t>(inst.imm)]},
                               out,
                               error,
                               functionName)) {
      return false;
    }
    if (localLayout.addressed) {
      const uint8_t localType = localLayout.localTypes[static_cast<size_t>(inst.imm)];
      emitWasmSlotConversion(
          localType == WasmTypeUnknown ? valueType : localType, WasmTypeSlot, out);
      const uint32_t raw = acquireScratch(localLayout, WasmTypeSlot);
      out.push_back(WasmOpLocalSet);
      appendU32Leb(raw, out);
      emitWasmFrameStore(inst.imm, raw, localLayout, out);
      popTypes(localLayout, 1);
      return true;
    }
    if (!emitSimpleInstruction(
            inst, localLayout, functionTypes, runtime, out, error, functionName)) {
      return false;
    }
    popTypes(localLayout, 1);
    return true;
  }
  case IrOpcode::Pop:
    if (localLayout.typeState.stack.empty() && localLayout.controlDepth > 0) {
      ++localLayout.outerPops;
      return true;
    }
    out.push_back(0x1a);
    popTypes(localLayout, 1);
    return true;
  case IrOpcode::Dup: {
    const uint8_t type = stackType(localLayout, 0);
    const uint32_t scratch = acquireScratch(localLayout, type);
    out.push_back(WasmOpLocalTee);
    appendU32Leb(scratch, out);
    out.push_back(WasmOpLocalGet);
    appendU32Leb(scratch, out);
    pushType(localLayout, type);
    return true;
  }
  case IrOpcode::Call:
  case IrOpcode::CallVoid: {
    if (inst.imm >= functionTypes.size()) {
      error = "wasm emitter invalid call target in function: " + functionName;
      return false;
    }
    const WasmFunctionType &callee = functionTypes[static_cast<size_t>(inst.imm)];
    const size_t argumentCount = callee.params.size();
    if (state.inferring) {
      if (state.observedParams != nullptr) {
        std::vector<uint8_t> &observed = (*state.observedParams)[static_cast<size_t>(inst.imm)];
        for (size_t k = 0; k < argumentCount && k < observed.size(); ++k) {
          const uint8_t argument = stackType(localLayout, argumentCount - 1 - k);
          uint8_t merged = WasmTypeUnknown;
          if (!mergeWasmTypes(observed[k], argument, merged)) {
            error =
                "wasm emitter call passes values of different kinds in function: " + functionName;
            return false;
          }
          if (merged != observed[k]) {
            observed[k] = merged;
            state.changed = true;
          }
        }
      }
    } else if (!coerceOperands(localLayout, callee.params, out, error, functionName)) {
      return false;
    }
    if (!emitSimpleInstruction(
            inst, localLayout, functionTypes, runtime, out, error, functionName)) {
      return false;
    }
    popTypes(localLayout, argumentCount);
    if (inst.op == IrOpcode::Call && !callee.results.empty()) {
      pushType(localLayout, callee.results[0]);
    }
    return true;
  }
  case IrOpcode::AddressOfLocal:
    if (!localLayout.addressed || inst.imm >= localLayout.irLocalCount) {
      error = "wasm emitter local index out of range in function: " + functionName;
      return false;
    }
    emitWasmAddressOfLocal(inst.imm, localLayout, out);
    pushType(localLayout, WasmTypeI64);
    return true;
  case IrOpcode::LoadStringByte: {
    if (!runtime.hasStringByteFault || inst.imm >= runtime.stringPtrs.size()) {
      error = "wasm emitter invalid string index in function: " + functionName;
      return false;
    }
    if (!coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
      return false;
    }
    const size_t stringIndex = static_cast<size_t>(inst.imm);
    emitWasmStringByteLoad(acquireScratch(localLayout, WasmTypeI64),
                           runtime.stringPtrs[stringIndex],
                           runtime.stringLens[stringIndex],
                           runtime,
                           out);
    popTypes(localLayout, 1);
    pushType(localLayout, WasmTypeI32);
    return true;
  }
  case IrOpcode::LoadStringLength: {
    if (!runtime.hasStringLength) {
      error = "wasm emitter missing string length runtime support in function: " + functionName;
      return false;
    }
    if (!coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
      return false;
    }
    emitWasmStringLengthLoad(acquireScratch(localLayout, WasmTypeI64),
                             static_cast<uint32_t>(runtime.stringPtrs.size()),
                             runtime,
                             out);
    popTypes(localLayout, 1);
    pushType(localLayout, WasmTypeI64);
    return true;
  }
  case IrOpcode::CallHost: {
    // `__pstext_stat(which) -> u64`: statistic 8 is the number of live slot allocations of the heap; 0 to 7 count the
    // blocks and arenas of the string heap (0 for a module that never calls it); any other number is the VM's
    // unknown-statistic fault (a trap here).
    // The float text functions are helper functions of the module over the text heap's byte regions.
    const FloatTextHost floatKind = inst.imm < runtime.floatHostKinds.size()
                                        ? runtime.floatHostKinds[static_cast<size_t>(inst.imm)]
                                        : FloatTextHost::None;
    if (floatKind != FloatTextHost::None) {
      const bool isFormat = floatKind == FloatTextHost::Format;
      const size_t floatOperands = isFormat ? 5u : 2u;
      const std::vector<uint8_t> wanted = isFormat ? std::vector<uint8_t>{WasmTypeF64,
                                                                          WasmTypeI64,
                                                                          WasmTypeI64,
                                                                          WasmTypeI64,
                                                                          WasmTypeI64}
                                                   : std::vector<uint8_t>{WasmTypeI64, WasmTypeI64};
      if (!coerceOperands(localLayout, wanted, out, error, functionName)) {
        return false;
      }
      const WasmFloatHelper floatHelper =
          isFormat ? WasmFloatHelper::FormatF64
                   : (floatKind == FloatTextHost::Ok ? WasmFloatHelper::F64Ok
                                                     : WasmFloatHelper::ParseF64);
      out.push_back(0x10); // call
      appendU32Leb(runtime.floatFunction[static_cast<size_t>(floatHelper)], out);
      popTypes(localLayout, floatOperands);
      const IrHostValueKind floatReturn = runtime.textHostReturns[static_cast<size_t>(inst.imm)];
      if (floatKind == FloatTextHost::Parse) {
        pushType(localLayout, WasmTypeF64);
      } else if (floatReturn == IrHostValueKind::I32 || floatReturn == IrHostValueKind::Bool) {
        out.push_back(WasmOpI32WrapI64);
        pushType(localLayout, WasmTypeI32);
      } else {
        pushType(localLayout, WasmTypeI64);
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
      // The string heap functions (WasmEmitterTextHeap.cpp): one address or size operand (none for an arena), a result of
      // the import's kind (the helper answers an i64; a 32-bit kind wraps it).
      const bool arenaCall =
          textHelper == WasmTextHelper::ArenaBegin || textHelper == WasmTextHelper::ArenaEnd;
      const bool threeOperands =
          textHelper == WasmTextHelper::MoveBytes || textHelper == WasmTextHelper::FillBytes ||
          textHelper == WasmTextHelper::CompareBytes || textHelper == WasmTextHelper::FindByte;
      const size_t operandCount = arenaCall ? 0u : (threeOperands ? 3u : 1u);
      if ((textHelper == WasmTextHelper::Literal || textHelper == WasmTextHelper::Argument) &&
          !runtime.enabled) {
        error =
            "wasm emitter string literals and entry arguments need the WASI profile in function: " +
            functionName;
        return false;
      }
      if (operandCount != 0 && !coerceOperands(localLayout,
                                               std::vector<uint8_t>(operandCount, WasmTypeI64),
                                               out,
                                               error,
                                               functionName)) {
        return false;
      }
      out.push_back(0x10); // call
      appendU32Leb(runtime.textFunction[static_cast<size_t>(textHelper)], out);
      popTypes(localLayout, operandCount);
      const IrHostValueKind returnKind = runtime.textHostReturns[static_cast<size_t>(inst.imm)];
      if (textHelper == WasmTextHelper::Free || textHelper == WasmTextHelper::SetLimit ||
          arenaCall || textHelper == WasmTextHelper::MoveBytes ||
          textHelper == WasmTextHelper::FillBytes) {
        if (returnKind != IrHostValueKind::Void) {
          out.push_back(WasmOpI64Const);
          appendS64Leb(0, out);
          pushType(localLayout, WasmTypeI64);
        }
      } else if (returnKind == IrHostValueKind::I32 || returnKind == IrHostValueKind::Bool) {
        out.push_back(WasmOpI32WrapI64);
        pushType(localLayout, WasmTypeI32);
      } else {
        pushType(localLayout, WasmTypeI64);
      }
      return true;
    }
    if (inst.imm >= runtime.statHostImports.size() ||
        !runtime.statHostImports[static_cast<size_t>(inst.imm)]) {
      error =
          "wasm emitter host call that is not a string heap statistic in function: " + functionName;
      return false;
    }
    if (!coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
      return false;
    }
    emitWasmStringHeapStat(acquireScratch(localLayout, WasmTypeI64), runtime, out);
    popTypes(localLayout, 1);
    pushType(localLayout, WasmTypeI64);
    return true;
  }
  case IrOpcode::HeapAlloc:
  case IrOpcode::HeapFree:
  case IrOpcode::HeapRealloc: {
    if (!runtime.hasHeap) {
      error = "wasm emitter heap opcode without a heap in function: " + functionName;
      return false;
    }
    const bool isAlloc = inst.op == IrOpcode::HeapAlloc;
    const bool isFree = inst.op == IrOpcode::HeapFree;
    const size_t operandCount = isAlloc || isFree ? 1u : 2u;
    if (!coerceOperands(localLayout,
                        isAlloc || isFree ? std::vector<uint8_t>{WasmTypeI64}
                                          : std::vector<uint8_t>{WasmTypeI64, WasmTypeI64},
                        out,
                        error,
                        functionName)) {
      return false;
    }
    const WasmHeapHelper helper =
        isAlloc ? WasmHeapHelper::Alloc : (isFree ? WasmHeapHelper::Free : WasmHeapHelper::Realloc);
    out.push_back(0x10); // call
    appendU32Leb(runtime.heapFunction[static_cast<size_t>(helper)], out);
    popTypes(localLayout, operandCount);
    if (!isFree) {
      pushType(localLayout, WasmTypeI64);
    }
    return true;
  }
  case IrOpcode::FunctionAddress:
    // The address of function imm is imm + 1, so that 0 names no function.
    out.push_back(WasmOpI64Const);
    appendS64Leb(static_cast<int64_t>(inst.imm) + 1, out);
    pushType(localLayout, WasmTypeI64);
    return true;
  case IrOpcode::AtomicLoad:
  case IrOpcode::AtomicStore:
  case IrOpcode::AtomicAdd:
  case IrOpcode::AtomicExchange:
  case IrOpcode::AtomicCompareExchange:
    return emitAtomicOperation(inst, localLayout, runtime, out, error, functionName);
  case IrOpcode::MutexLock:
  case IrOpcode::MutexUnlock:
  case IrOpcode::ConditionWait:
  case IrOpcode::ConditionNotify:
    return emitSyncOperation(inst, localLayout, runtime, out, error, functionName);
  case IrOpcode::CallIndirect:
  case IrOpcode::CallIndirectVoid:
    return emitIndirectCall(inst, localLayout, functionTypes, runtime, out, error, functionName);
  case IrOpcode::LoadIndirect:
    if (!coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
      return false;
    }
    emitWasmIndirectLoad(runtime, out);
    popTypes(localLayout, 1);
    pushType(localLayout, WasmTypeSlot);
    return true;
  case IrOpcode::HeapAllocBytes:
    // `HeapAllocBytes` takes the count and makes the byte-region address (WasmEmitterByteHeap.cpp).
    if (!runtime.hasBytes ||
        !coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
      if (error.empty()) {
        error = "wasm emitter byte region opcode without byte regions in function: " + functionName;
      }
      return false;
    }
    out.push_back(0x10); // call
    appendU32Leb(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::Alloc)], out);
    popTypes(localLayout, 1);
    pushType(localLayout, WasmTypeI64);
    return true;
  case IrOpcode::LoadU8:
    if (runtime.hasBytes) {
      // A byte-region address names a byte; any other address goes to the slot access.
      if (!coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
        return false;
      }
      out.push_back(0x10); // call
      appendU32Leb(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::LoadU8)], out);
      popTypes(localLayout, 1);
      pushType(localLayout, WasmTypeI64);
      return true;
    }
    // The byte of a slot (a pointer to a `u8` local or slot field): the slot's low byte.
    if (!coerceOperands(localLayout, {WasmTypeI64}, out, error, functionName)) {
      return false;
    }
    emitWasmIndirectLoad(runtime, out);
    out.push_back(WasmOpI64Const);
    appendS64Leb(0xff, out);
    out.push_back(WasmOpI64And);
    popTypes(localLayout, 1);
    pushType(localLayout, WasmTypeI64);
    return true;
  case IrOpcode::StoreU8: {
    if (runtime.hasBytes) {
      if (!coerceOperands(localLayout, {WasmTypeI64, WasmTypeI64}, out, error, functionName)) {
        return false;
      }
      out.push_back(0x10); // call
      appendU32Leb(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::StoreU8)], out);
      popTypes(localLayout, 2);
      pushType(localLayout, WasmTypeI64);
      return true;
    }
    // The byte goes to the slot as the whole slot, and stays on the stack.
    if (!coerceOperands(localLayout, {WasmTypeI64, WasmTypeI64}, out, error, functionName)) {
      return false;
    }
    out.push_back(WasmOpI64Const);
    appendS64Leb(0xff, out);
    out.push_back(WasmOpI64And);
    const uint32_t byteLocal = acquireScratch(localLayout, WasmTypeI64);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(byteLocal, out);
    emitWasmIndirectStore(byteLocal, runtime, out);
    popTypes(localLayout, 2);
    pushType(localLayout, WasmTypeI64);
    return true;
  }
  case IrOpcode::StoreIndirect: {
    // The value goes to the slot as its raw bits and stays on the stack (as a slot, which converts back to its type).
    if (!coerceOperands(localLayout, {WasmTypeI64, WasmTypeUnknown}, out, error, functionName)) {
      return false;
    }
    emitWasmSlotConversion(stackType(localLayout, 0), WasmTypeSlot, out);
    const uint32_t raw = acquireScratch(localLayout, WasmTypeSlot);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(raw, out);
    emitWasmIndirectStore(raw, runtime, out);
    popTypes(localLayout, 2);
    pushType(localLayout, WasmTypeSlot);
    return true;
  }
  default:
    break;
  }

  OpSignature sig;
  if (!opSignature(inst.op, sig)) {
    return emitSimpleInstruction(
        inst, localLayout, functionTypes, runtime, out, error, functionName);
  }
  if (inst.op == IrOpcode::FileReadByte && inst.imm < localLayout.irLocalCount && state.inferring) {
    if (!observeWasmLocalStore(localLayout, inst.imm, WasmTypeI32, error, functionName)) {
      return false;
    }
  }
  if (!coerceOperands(localLayout, sig.operands, out, error, functionName)) {
    return false;
  }
  if (!emitSimpleInstruction(inst, localLayout, functionTypes, runtime, out, error, functionName)) {
    return false;
  }
  if (inst.op == IrOpcode::FileReadByte && localLayout.addressed &&
      inst.imm < localLayout.irLocalCount) {
    // The instruction sets the wasm local; the slot of the frame follows it.
    const uint32_t raw = acquireScratch(localLayout, WasmTypeSlot);
    out.push_back(WasmOpLocalGet);
    appendU32Leb(static_cast<uint32_t>(inst.imm), out);
    emitWasmSlotConversion(
        localLayout.localTypes[static_cast<size_t>(inst.imm)], WasmTypeSlot, out);
    out.push_back(WasmOpLocalSet);
    appendU32Leb(raw, out);
    emitWasmFrameStore(inst.imm, raw, localLayout, out);
  }
  popTypes(localLayout, sig.operands.size());
  if (sig.result != WasmTypeUnknown) {
    pushType(localLayout, sig.result);
  }
  const bool isReturn = inst.op == IrOpcode::ReturnI32 || inst.op == IrOpcode::ReturnI64 ||
                        inst.op == IrOpcode::ReturnF32 || inst.op == IrOpcode::ReturnF64 ||
                        inst.op == IrOpcode::ReturnVoid || inst.op == IrOpcode::Trap;
  if (isReturn) {
    state.stack.clear();
  }
  return true;
}

} // namespace primec
