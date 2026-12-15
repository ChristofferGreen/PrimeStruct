#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace primec::semantics {

// The C-ABI layout of a struct on an LP64 target (arm64 and x86_64 on macOS and Linux agree): every scalar is aligned to
// its own size, a struct to its widest field, and the size is rounded up to the struct's alignment. This is the layout
// a C header declares, separate from the VM's 64-bit slot layout.

enum class CScalar { I8, U8, I16, U16, I32, U32, I64, U64, F32, F64, Bool, Pointer };

struct CLayoutField {
  std::string name = {};
  uint32_t sizeBytes = 0;
  uint32_t alignmentBytes = 1;
};

struct CStructLayoutOptions {
  // `packed`: no padding between fields and an alignment of 1 (as `__attribute__((packed))`).
  bool packed = false;
  // `align(n)`: raise the struct's alignment to `n` bytes; 0 means not given. `n` must be a power of two.
  uint32_t alignBytes = 0;
};

struct CStructLayout {
  uint32_t sizeBytes = 0;
  uint32_t alignmentBytes = 1;
  // One offset per field, in field order.
  std::vector<uint32_t> fieldOffsets = {};
};

// The size in bytes of a scalar on the target (its alignment is the same).
uint32_t cScalarSizeBytes(CScalar scalar);

// A field of a scalar or pointer type.
CLayoutField cScalarField(std::string name, CScalar scalar);

// A field holding another C struct by value.
CLayoutField cNestedField(std::string name, const CStructLayout &layout);

// Lays the fields out in source order. Returns false with a sentence in `error` for an `align(n)` that is not a power of
// two. An empty struct has size 0 and alignment 1 (the GNU C extension; ISO C has no empty structs).
bool computeCStructLayout(const std::vector<CLayoutField> &fields,
                          const CStructLayoutOptions &options,
                          CStructLayout &out,
                          std::string &error);

} // namespace primec::semantics
