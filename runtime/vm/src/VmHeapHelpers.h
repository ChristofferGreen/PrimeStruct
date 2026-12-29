#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/IrSimd.h"
#include "primec/runtime/VmExecutionKernel.h"
#include "primec/runtime/VmHeapCore.h"

namespace primec::vm_detail {

// The slot an indirect address names: a heap slot (tagged address, see VmHeapCore) or a local
// of the current frame (byte offset into `locals`), or the VM's fault message.
bool resolveIndirectAddress(uint64_t address,
                            uint64_t slotBytes,
                            std::vector<uint64_t> &locals,
                            VmHeapCore &heap,
                            uint64_t *&slotOut,
                            std::string &error);

// The cell of an atomic opcode: the slot resolveIndirectAddress names, or the 8 bytes at an 8-byte aligned address of
// a byte region, which must lie in one live region (the owner count in a SharedString's text block). An unaligned or
// stale byte address faults by name.
bool resolveAtomicAddress(uint64_t address,
                          uint64_t slotBytes,
                          std::vector<uint64_t> &locals,
                          VmHeapCore &heap,
                          uint64_t *&slotOut,
                          std::string &error);

// The byte a byte-region address names (HeapAllocBytes, LoadU8, StoreU8), or the VM's fault
// message: a slot address, a frame address and a stale or out-of-range byte address all fault.
// Byte access: a byte-region address reads or writes that byte; any other address must be an aligned
// slot (a local or heap slot holding a u8) and reads or writes the slot's low byte.
bool loadHeapByte(uint64_t address,
                  uint64_t slotBytes,
                  std::vector<uint64_t> &locals,
                  VmHeapCore &heap,
                  uint8_t &value,
                  std::string &error);
bool storeHeapByte(uint64_t address,
                   uint64_t slotBytes,
                   std::vector<uint64_t> &locals,
                   VmHeapCore &heap,
                   uint8_t value,
                   std::string &error);

// 128-bit SIMD byte-region load/store reusing checkSimdMemoryAccess for null, alignment, and
// bounds fault parity.
bool loadHeapSimd128(uint64_t address,
                     uint64_t slotBytes,
                     std::vector<uint64_t> &locals,
                     VmHeapCore &heap,
                     uint8_t alignExp,
                     Simd128 &value,
                     std::string &error);
bool storeHeapSimd128(uint64_t address,
                      uint64_t slotBytes,
                      std::vector<uint64_t> &locals,
                      VmHeapCore &heap,
                      uint8_t alignExp,
                      Simd128 value,
                      std::string &error);

// LoadWidth / StoreWidth supporting both VM tagged byte-region addresses (HeapAllocBytes) and
// raw machine addresses (AddressOfLocalBytes / foreign pointers).
bool loadWidthMemory(IrForeignValueKind kind,
                     uint64_t address,
                     VmHeapCore &heap,
                     uint64_t &value,
                     std::string &error);
bool storeWidthMemory(IrForeignValueKind kind,
                      uint64_t address,
                      VmHeapCore &heap,
                      uint64_t value,
                      std::string &error);

inline bool dispatchFastWidthOpcode(IrOpcode op,
                                    uint64_t imm,
                                    VmKernelHost &host,
                                    std::vector<uint64_t> &scratch,
                                    std::string &error) {
  const IrForeignValueKind kind = static_cast<IrForeignValueKind>(imm);
  if (op == IrOpcode::LoadWidth) {
    if (scratch.empty()) {
      error = "IR stack underflow on load width";
      return false;
    }
    uint64_t loaded = 0;
    if (!host.loadWidthMemory(kind, scratch.back(), loaded, error)) {
      return false;
    }
    scratch.back() = loaded;
    return true;
  }
  if (scratch.size() < 2) {
    error = "IR stack underflow on store width";
    return false;
  }
  const uint64_t value = scratch.back();
  scratch.pop_back();
  if (!host.storeWidthMemory(kind, scratch.back(), value, error)) {
    return false;
  }
  scratch.back() = value;
  return true;
}

inline bool dispatchFastHostOrWidthOpcode(IrOpcode op,
                                          const IrModule &module,
                                          const IrInstruction &source,
                                          VmKernelHost &host,
                                          std::vector<uint64_t> &scratch,
                                          std::string &error,
                                          uint64_t *locals = nullptr,
                                          size_t localCount = 0) {
  if (op == IrOpcode::CallHost) {
    return host.handleHostCall(module, source, scratch, error);
  }
  if (op == IrOpcode::AddressOfLocalBytes) {
    if (locals == nullptr || static_cast<size_t>(source.imm) >= localCount) {
      error = "invalid local index in IR";
      return false;
    }
    scratch.push_back(static_cast<uint64_t>(reinterpret_cast<uintptr_t>(&locals[source.imm])));
    return true;
  }
  return dispatchFastWidthOpcode(op, source.imm, host, scratch, error);
}

} // namespace primec::vm_detail
