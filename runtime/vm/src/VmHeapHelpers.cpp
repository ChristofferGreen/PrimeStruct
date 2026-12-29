#include "VmHeapHelpers.h"
#include "VmForeignMemory.h"

namespace primec::vm_detail {

bool resolveIndirectAddress(uint64_t address,
                            uint64_t slotBytes,
                            std::vector<uint64_t> &locals,
                            VmHeapCore &heap,
                            uint64_t *&slotOut,
                            std::string &error) {
  if (VmHeapCore::isByteAddress(address)) {
    error = "slot access to a byte region in IR: " + std::to_string(address);
    return false;
  }
  if (address % slotBytes != 0) {
    error = "unaligned indirect address in IR: " + std::to_string(address);
    return false;
  }
  if ((address & VmHeapCore::Tag) != 0) {
    slotOut = heap.slotAt(address);
    if (slotOut == nullptr) {
      error = "invalid indirect address in IR: " + std::to_string(address);
      return false;
    }
    return true;
  }
  const uint64_t index = address / slotBytes;
  if (index >= locals.size()) {
    error = "invalid indirect address in IR: " + std::to_string(address);
    return false;
  }
  slotOut = &locals[static_cast<size_t>(index)];
  return true;
}

bool resolveAtomicAddress(uint64_t address,
                          uint64_t slotBytes,
                          std::vector<uint64_t> &locals,
                          VmHeapCore &heap,
                          uint64_t *&slotOut,
                          std::string &error) {
  if (!VmHeapCore::isByteAddress(address)) {
    return resolveIndirectAddress(address, slotBytes, locals, heap, slotOut, error);
  }
  if (address % sizeof(uint64_t) != 0) {
    error = "unaligned atomic address in IR: " + std::to_string(address);
    return false;
  }
  uint8_t *cell = heap.byteSpan(address, sizeof(uint64_t));
  if (cell == nullptr) {
    error = "invalid atomic address in IR: " + std::to_string(address);
    return false;
  }
  slotOut = reinterpret_cast<uint64_t *>(cell);
  return true;
}

namespace {

bool byteAddressFault(const VmHeapCore &heap, uint64_t address, bool write, std::string &error) {
  if (VmHeapCore::isForeignAddress(address)) {
    error = heap.foreignFault(address, 1, write);
  } else if ((address & VmHeapCore::Tag) != 0 && !VmHeapCore::isByteAddress(address)) {
    error = "byte access to a slot region in IR: " + std::to_string(address);
  } else {
    error = "invalid byte address in IR: " + std::to_string(address);
  }
  return false;
}

} // namespace

bool loadHeapByte(uint64_t address,
                  uint64_t slotBytes,
                  std::vector<uint64_t> &locals,
                  VmHeapCore &heap,
                  uint8_t &value,
                  std::string &error) {
  if (!VmHeapCore::isByteAddress(address)) {
    // A pointer to a u8 local or a u8 slot field: the byte is the slot's low byte.
    uint64_t *slot = nullptr;
    if (!resolveIndirectAddress(address, slotBytes, locals, heap, slot, error)) {
      return false;
    }
    value = static_cast<uint8_t>(*slot & 0xFFull);
    return true;
  }
  const uint8_t *byte = heap.byteAt(address);
  if (byte == nullptr) {
    return byteAddressFault(heap, address, false, error);
  }
  value = *byte;
  return true;
}

bool storeHeapByte(uint64_t address,
                   uint64_t slotBytes,
                   std::vector<uint64_t> &locals,
                   VmHeapCore &heap,
                   uint8_t value,
                   std::string &error) {
  if (!VmHeapCore::isByteAddress(address)) {
    uint64_t *slot = nullptr;
    if (!resolveIndirectAddress(address, slotBytes, locals, heap, slot, error)) {
      return false;
    }
    *slot = value;
    return true;
  }
  uint8_t *byte = heap.byteAtStoreHit(address);
  if (byte == nullptr) {
    return byteAddressFault(heap, address, true, error);
  }
  *byte = value;
  return true;
}

namespace {

bool resolveSimdSpan(
    uint64_t address, uint64_t alignExp, VmHeapCore &heap, uint8_t *&spanOut, std::string &error) {
  if (alignExp > SimdMaxAlignExp) {
    error = "invalid SIMD alignment exponent in IR";
    return false;
  }
  if (address == 0) {
    error = "null SIMD memory address in IR";
    return false;
  }
  const uint64_t align = simdAlignmentBytes(alignExp);
  if ((address & (align - 1)) != 0) {
    error = "misaligned SIMD memory address in IR: " + std::to_string(address);
    return false;
  }
  if (!VmHeapCore::isByteAddress(address)) {
    error = "invalid SIMD memory address in IR: " + std::to_string(address);
    return false;
  }
  uint8_t *span = heap.byteSpan(address, Simd128ByteSize);
  const SimdMemoryFault fault =
      checkSimdMemoryAccess(address, address, span != nullptr ? Simd128ByteSize : 0, alignExp);
  if (fault != SimdMemoryFault::None) {
    switch (fault) {
    case SimdMemoryFault::NullPointer:
      error = "null SIMD memory address in IR";
      break;
    case SimdMemoryFault::Misaligned:
      error = "misaligned SIMD memory address in IR: " + std::to_string(address);
      break;
    case SimdMemoryFault::OutOfBounds:
      error = "SIMD memory access out of bounds in IR: " + std::to_string(address);
      break;
    case SimdMemoryFault::None:
      break;
    }
    return false;
  }
  spanOut = span;
  return true;
}

} // namespace

bool loadHeapSimd128(uint64_t address,
                     uint64_t /*slotBytes*/,
                     std::vector<uint64_t> & /*locals*/,
                     VmHeapCore &heap,
                     uint8_t alignExp,
                     Simd128 &value,
                     std::string &error) {
  uint8_t *span = nullptr;
  if (!resolveSimdSpan(address, alignExp, heap, span, error)) {
    return false;
  }
  Simd128 out{};
  for (size_t i = 0; i < 8; ++i) {
    out.lo |= static_cast<uint64_t>(span[i]) << (i * 8);
    out.hi |= static_cast<uint64_t>(span[i + 8]) << (i * 8);
  }
  value = out;
  return true;
}

bool storeHeapSimd128(uint64_t address,
                      uint64_t /*slotBytes*/,
                      std::vector<uint64_t> & /*locals*/,
                      VmHeapCore &heap,
                      uint8_t alignExp,
                      Simd128 value,
                      std::string &error) {
  uint8_t *span = nullptr;
  if (!resolveSimdSpan(address, alignExp, heap, span, error)) {
    return false;
  }
  for (size_t i = 0; i < 8; ++i) {
    span[i] = static_cast<uint8_t>((value.lo >> (i * 8)) & 0xFFu);
    span[i + 8] = static_cast<uint8_t>((value.hi >> (i * 8)) & 0xFFu);
  }
  return true;
}

bool loadWidthMemory(IrForeignValueKind kind,
                     uint64_t address,
                     VmHeapCore &heap,
                     uint64_t &value,
                     std::string &error) {
  if (!VmHeapCore::isByteAddress(address)) {
    value = loadForeignMemory(kind, address);
    return true;
  }
  const size_t bytes = foreignMemoryBytes(kind);
  uint8_t *span = heap.byteSpan(address, bytes);
  if (span == nullptr) {
    if (VmHeapCore::isForeignAddress(address)) {
      error = heap.foreignFault(address, bytes, false);
    } else {
      error = "invalid byte address in IR: " + std::to_string(address);
    }
    return false;
  }
  value = loadForeignMemory(kind, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(span)));
  return true;
}

bool storeWidthMemory(IrForeignValueKind kind,
                      uint64_t address,
                      VmHeapCore &heap,
                      uint64_t value,
                      std::string &error) {
  if (!VmHeapCore::isByteAddress(address)) {
    storeForeignMemory(kind, address, value);
    return true;
  }
  const size_t bytes = foreignMemoryBytes(kind);
  uint8_t *span = heap.byteSpan(address, bytes);
  if (span == nullptr) {
    if (VmHeapCore::isForeignAddress(address)) {
      error = heap.foreignFault(address, bytes, true);
    } else {
      error = "invalid byte address in IR: " + std::to_string(address);
    }
    return false;
  }
  storeForeignMemory(kind, static_cast<uint64_t>(reinterpret_cast<uintptr_t>(span)), value);
  return true;
}

} // namespace primec::vm_detail
