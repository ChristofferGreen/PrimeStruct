#pragma once

#include "primec/ir/Ir.h"

#include <cstdint>
#include <cstring>

namespace primec::vm_detail {

// The width in bytes of a memory kind, or 0 for void.
inline size_t foreignMemoryBytes(IrForeignValueKind kind) {
  switch (kind) {
  case IrForeignValueKind::I8:
  case IrForeignValueKind::U8:
  case IrForeignValueKind::Bool:
    return 1;
  case IrForeignValueKind::I16:
  case IrForeignValueKind::U16:
    return 2;
  case IrForeignValueKind::I32:
  case IrForeignValueKind::U32:
  case IrForeignValueKind::F32:
    return 4;
  case IrForeignValueKind::I64:
  case IrForeignValueKind::U64:
  case IrForeignValueKind::F64:
  case IrForeignValueKind::Pointer:
    return 8;
  case IrForeignValueKind::Void:
    break;
  }
  return 0;
}

// LoadWidth: the value of kind `kind` at the machine address, widened into a slot (a signed integer by its sign, an
// unsigned one by zeros, a float as its bits, a bool as 0 or 1).
inline uint64_t loadForeignMemory(IrForeignValueKind kind, uint64_t address) {
  const void *source = reinterpret_cast<const void *>(static_cast<uintptr_t>(address));
  const auto read = [&](auto &value) { std::memcpy(&value, source, sizeof value); };
  switch (kind) {
  case IrForeignValueKind::I8: {
    int8_t v;
    read(v);
    return static_cast<uint64_t>(static_cast<int64_t>(v));
  }
  case IrForeignValueKind::I16: {
    int16_t v;
    read(v);
    return static_cast<uint64_t>(static_cast<int64_t>(v));
  }
  case IrForeignValueKind::I32: {
    int32_t v;
    read(v);
    return static_cast<uint64_t>(static_cast<int64_t>(v));
  }
  case IrForeignValueKind::U8: {
    uint8_t v;
    read(v);
    return v;
  }
  case IrForeignValueKind::U16: {
    uint16_t v;
    read(v);
    return v;
  }
  case IrForeignValueKind::U32:
  case IrForeignValueKind::F32: {
    uint32_t v;
    read(v);
    return v;
  }
  case IrForeignValueKind::Bool: {
    uint8_t v;
    read(v);
    return v != 0 ? 1u : 0u;
  }
  case IrForeignValueKind::I64:
  case IrForeignValueKind::U64:
  case IrForeignValueKind::F64:
  case IrForeignValueKind::Pointer: {
    uint64_t v;
    read(v);
    return v;
  }
  case IrForeignValueKind::Void:
    break;
  }
  return 0;
}

// StoreWidth: the slot `value` cut to the width of `kind`, written at the machine address.
inline void storeForeignMemory(IrForeignValueKind kind, uint64_t address, uint64_t value) {
  void *target = reinterpret_cast<void *>(static_cast<uintptr_t>(address));
  const size_t bytes = foreignMemoryBytes(kind);
  if (kind == IrForeignValueKind::Bool) {
    const uint8_t v = value != 0 ? 1u : 0u;
    std::memcpy(target, &v, 1);
    return;
  }
  // The memory kinds are little-endian on every host the VM runs on, so the low bytes of the slot are the value.
  std::memcpy(target, &value, bytes);
}

} // namespace primec::vm_detail
