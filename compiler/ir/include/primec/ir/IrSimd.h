#pragma once

#include "primec/ir/Ir.h"

#include <array>
#include <cstddef>
#include <cstdint>

namespace primec {

// Fixed-width 128-bit portable SIMD value carrier.
// Stored as two little-endian 64-bit halves: lane 0 begins at byte 0 of `lo`.
struct alignas(16) Simd128 {
  uint64_t lo = 0;
  uint64_t hi = 0;

  constexpr bool operator==(const Simd128 &) const = default;
  constexpr bool operator!=(const Simd128 &) const = default;
};

static_assert(sizeof(Simd128) == 16, "Simd128 must be exactly 16 bytes");
static_assert(alignof(Simd128) == 16, "Simd128 must be 16-byte aligned");

constexpr uint64_t Simd128ByteSize = 16;
constexpr uint8_t SimdMaxAlignExp = 4; // 1u << 4 == 16 bytes

enum class SimdLaneType : uint8_t {
  F32x4 = 0,
  I32x4 = 1,
  I16x8 = 2,
  U8x16 = 3,
};

constexpr uint8_t SimdLaneTypeMax = static_cast<uint8_t>(SimdLaneType::U8x16);

constexpr bool isValidSimdLaneType(uint64_t raw) {
  return raw <= SimdLaneTypeMax;
}

constexpr uint32_t simdLaneCount(SimdLaneType laneType) {
  switch (laneType) {
  case SimdLaneType::F32x4:
  case SimdLaneType::I32x4:
    return 4;
  case SimdLaneType::I16x8:
    return 8;
  case SimdLaneType::U8x16:
    return 16;
  }
  return 0;
}

constexpr uint32_t simdLaneBitWidth(SimdLaneType laneType) {
  switch (laneType) {
  case SimdLaneType::F32x4:
  case SimdLaneType::I32x4:
    return 32;
  case SimdLaneType::I16x8:
    return 16;
  case SimdLaneType::U8x16:
    return 8;
  }
  return 0;
}

constexpr uint32_t simdLaneByteWidth(SimdLaneType laneType) {
  return simdLaneBitWidth(laneType) / 8;
}

constexpr bool simdLaneIsFloat(SimdLaneType laneType) {
  return laneType == SimdLaneType::F32x4;
}

constexpr bool simdLaneIsSignedInt(SimdLaneType laneType) {
  return laneType == SimdLaneType::I32x4 || laneType == SimdLaneType::I16x8;
}

constexpr bool simdLaneIsInt(SimdLaneType laneType) {
  return laneType != SimdLaneType::F32x4;
}

constexpr const char *simdLaneTypeName(SimdLaneType laneType) {
  switch (laneType) {
  case SimdLaneType::F32x4:
    return "f32x4";
  case SimdLaneType::I32x4:
    return "i32x4";
  case SimdLaneType::I16x8:
    return "i16x8";
  case SimdLaneType::U8x16:
    return "u8x16";
  }
  return "?";
}

constexpr IrValueType simdLaneVectorValueType(SimdLaneType laneType) {
  switch (laneType) {
  case SimdLaneType::F32x4:
    return IrValueType::F32x4;
  case SimdLaneType::I32x4:
    return IrValueType::I32x4;
  case SimdLaneType::I16x8:
    return IrValueType::I16x8;
  case SimdLaneType::U8x16:
    return IrValueType::U8x16;
  }
  return IrValueType::Void;
}

constexpr IrValueType simdLaneScalarValueType(SimdLaneType laneType) {
  switch (laneType) {
  case SimdLaneType::F32x4:
    return IrValueType::F32;
  case SimdLaneType::I32x4:
  case SimdLaneType::I16x8:
    return IrValueType::I32;
  case SimdLaneType::U8x16:
    return IrValueType::U8;
  }
  return IrValueType::Void;
}

// Sub-opcodes for SimdUnary.
enum class SimdUnaryOp : uint8_t {
  Neg = 0,     // float negate or wrapping integer negate
  Abs = 1,     // float abs (clear sign bit) or wrapping integer abs (identity for u8)
  Sqrt = 2,    // float only
  Floor = 3,   // float only
  Ceil = 4,    // float only
  Trunc = 5,   // float only
  Nearest = 6, // float only (round to nearest, ties to even)
  Not = 7,     // bitwise NOT (all lane types)
  SatNeg = 8,  // signed int only (INT_MIN -> INT_MAX)
  SatAbs = 9,  // signed int only (INT_MIN -> INT_MAX)
};

constexpr uint8_t SimdUnaryOpMax = static_cast<uint8_t>(SimdUnaryOp::SatAbs);

constexpr const char *simdUnaryOpName(SimdUnaryOp op) {
  switch (op) {
  case SimdUnaryOp::Neg:
    return "neg";
  case SimdUnaryOp::Abs:
    return "abs";
  case SimdUnaryOp::Sqrt:
    return "sqrt";
  case SimdUnaryOp::Floor:
    return "floor";
  case SimdUnaryOp::Ceil:
    return "ceil";
  case SimdUnaryOp::Trunc:
    return "trunc";
  case SimdUnaryOp::Nearest:
    return "nearest";
  case SimdUnaryOp::Not:
    return "not";
  case SimdUnaryOp::SatNeg:
    return "sat_neg";
  case SimdUnaryOp::SatAbs:
    return "sat_abs";
  }
  return "?";
}

constexpr bool isValidSimdUnaryOp(SimdLaneType laneType, SimdUnaryOp op) {
  switch (op) {
  case SimdUnaryOp::Neg:
  case SimdUnaryOp::Abs:
  case SimdUnaryOp::Not:
    return true;
  case SimdUnaryOp::Sqrt:
  case SimdUnaryOp::Floor:
  case SimdUnaryOp::Ceil:
  case SimdUnaryOp::Trunc:
  case SimdUnaryOp::Nearest:
    return simdLaneIsFloat(laneType);
  case SimdUnaryOp::SatNeg:
  case SimdUnaryOp::SatAbs:
    return simdLaneIsSignedInt(laneType);
  }
  return false;
}

// Sub-opcodes for SimdBinary.
enum class SimdBinaryOp : uint8_t {
  Add = 0,     // float add or wrapping integer add
  Sub = 1,     // float sub or wrapping integer sub
  Mul = 2,     // float mul or wrapping integer mul
  Div = 3,     // float only
  Min = 4,     // float min (canonical NaN) or int min
  Max = 5,     // float max (canonical NaN) or int max
  SatAdd = 6,  // int only (signed for i32/i16, unsigned for u8)
  SatSub = 7,  // int only (signed for i32/i16, unsigned for u8)
  And = 8,     // bitwise AND (all lane types)
  Or = 9,      // bitwise OR (all lane types)
  Xor = 10,    // bitwise XOR (all lane types)
  AndNot = 11, // bitwise a & ~b (all lane types)
  Shl = 12,    // int only; per-lane shift count masked to laneBitWidth - 1
  ShrS = 13,   // signed int only; arithmetic shift right
  ShrU = 14,   // int only; logical shift right
};

constexpr uint8_t SimdBinaryOpMax = static_cast<uint8_t>(SimdBinaryOp::ShrU);

constexpr const char *simdBinaryOpName(SimdBinaryOp op) {
  switch (op) {
  case SimdBinaryOp::Add:
    return "add";
  case SimdBinaryOp::Sub:
    return "sub";
  case SimdBinaryOp::Mul:
    return "mul";
  case SimdBinaryOp::Div:
    return "div";
  case SimdBinaryOp::Min:
    return "min";
  case SimdBinaryOp::Max:
    return "max";
  case SimdBinaryOp::SatAdd:
    return "sat_add";
  case SimdBinaryOp::SatSub:
    return "sat_sub";
  case SimdBinaryOp::And:
    return "and";
  case SimdBinaryOp::Or:
    return "or";
  case SimdBinaryOp::Xor:
    return "xor";
  case SimdBinaryOp::AndNot:
    return "andnot";
  case SimdBinaryOp::Shl:
    return "shl";
  case SimdBinaryOp::ShrS:
    return "shr_s";
  case SimdBinaryOp::ShrU:
    return "shr_u";
  }
  return "?";
}

constexpr bool isValidSimdBinaryOp(SimdLaneType laneType, SimdBinaryOp op) {
  switch (op) {
  case SimdBinaryOp::Add:
  case SimdBinaryOp::Sub:
  case SimdBinaryOp::Mul:
  case SimdBinaryOp::Min:
  case SimdBinaryOp::Max:
  case SimdBinaryOp::And:
  case SimdBinaryOp::Or:
  case SimdBinaryOp::Xor:
  case SimdBinaryOp::AndNot:
    return true;
  case SimdBinaryOp::Div:
    return simdLaneIsFloat(laneType);
  case SimdBinaryOp::SatAdd:
  case SimdBinaryOp::SatSub:
  case SimdBinaryOp::Shl:
  case SimdBinaryOp::ShrU:
    return simdLaneIsInt(laneType);
  case SimdBinaryOp::ShrS:
    return simdLaneIsSignedInt(laneType);
  }
  return false;
}

// Sub-opcodes for SimdTernary.
enum class SimdTernaryOp : uint8_t {
  Fma = 0,  // float only: +(a * b) + c rounded once
  Fnma = 1, // float only: -(a * b) + c rounded once
};

constexpr uint8_t SimdTernaryOpMax = static_cast<uint8_t>(SimdTernaryOp::Fnma);

constexpr const char *simdTernaryOpName(SimdTernaryOp op) {
  switch (op) {
  case SimdTernaryOp::Fma:
    return "fma";
  case SimdTernaryOp::Fnma:
    return "fnma";
  }
  return "?";
}

constexpr bool isValidSimdTernaryOp(SimdLaneType laneType, SimdTernaryOp op) {
  switch (op) {
  case SimdTernaryOp::Fma:
  case SimdTernaryOp::Fnma:
    return simdLaneIsFloat(laneType);
  }
  return false;
}

// Sub-opcodes for SimdCmp (results are all-1s / all-0s lane masks).
enum class SimdCmpOp : uint8_t {
  Eq = 0,
  Ne = 1,
  Lt = 2,
  Le = 3,
  Gt = 4,
  Ge = 5,
};

constexpr uint8_t SimdCmpOpMax = static_cast<uint8_t>(SimdCmpOp::Ge);

constexpr const char *simdCmpOpName(SimdCmpOp op) {
  switch (op) {
  case SimdCmpOp::Eq:
    return "eq";
  case SimdCmpOp::Ne:
    return "ne";
  case SimdCmpOp::Lt:
    return "lt";
  case SimdCmpOp::Le:
    return "le";
  case SimdCmpOp::Gt:
    return "gt";
  case SimdCmpOp::Ge:
    return "ge";
  }
  return "?";
}

constexpr bool isValidSimdCmpOp(SimdLaneType /*laneType*/, SimdCmpOp op) {
  return static_cast<uint8_t>(op) <= SimdCmpOpMax;
}

// Immediate bit layouts (uint64_t imm):
//   SimdSplat / SimdSelect:
//     [1:0]  = SimdLaneType, [63:2] = 0
//   SimdExtractLane / SimdReplaceLane:
//     [1:0]  = SimdLaneType, [5:2] = lane index (0..laneCount-1), [63:6] = 0
//   SimdLoad / SimdStore:
//     [1:0]  = SimdLaneType, [5:2] = alignExp (0..4 => 1,2,4,8,16 bytes),
//     [7:6]  = flags (reserved, 0), [63:8] = 0
//   SimdUnary / SimdBinary / SimdTernary / SimdCmp:
//     [1:0]  = SimdLaneType, [9:2] = sub-op,
//     [15:10] = flags (reserved, 0), [63:16] = 0
//   SimdShuffle:
//     64 bits = 16 nibbles (4 bits per destination byte i in 0..15).
//     Each nibble selects source byte index 0..15 from the single input Simd128.
//     All 64-bit values are valid; there are no unused bits.

struct SimdLaneImm {
  SimdLaneType laneType = SimdLaneType::F32x4;
  uint8_t laneIndex = 0;
};

struct SimdMemoryImm {
  SimdLaneType laneType = SimdLaneType::F32x4;
  uint8_t alignExp = SimdMaxAlignExp; // default 16-byte alignment
  uint8_t flags = 0;
};

template <typename SubOp> struct SimdOpImm {
  SimdLaneType laneType = SimdLaneType::F32x4;
  SubOp op{};
  uint8_t flags = 0;
};

constexpr bool isSimdOpcode(IrOpcode op) {
  switch (op) {
  case IrOpcode::SimdSplat:
  case IrOpcode::SimdExtractLane:
  case IrOpcode::SimdReplaceLane:
  case IrOpcode::SimdLoad:
  case IrOpcode::SimdStore:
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

constexpr uint64_t packSimdLaneTypeImm(SimdLaneType laneType) {
  return static_cast<uint64_t>(laneType) & 0x3ull;
}

constexpr bool unpackSimdLaneTypeImm(uint64_t imm, SimdLaneType &out) {
  if ((imm & ~0x3ull) != 0) {
    return false;
  }
  const uint64_t rawLane = imm & 0x3ull;
  if (!isValidSimdLaneType(rawLane)) {
    return false;
  }
  out = static_cast<SimdLaneType>(rawLane);
  return true;
}

constexpr bool packSimdLaneImm(SimdLaneType laneType, uint8_t laneIndex, uint64_t &out) {
  if (laneIndex >= simdLaneCount(laneType)) {
    return false;
  }
  out = (static_cast<uint64_t>(laneType) & 0x3ull) |
        ((static_cast<uint64_t>(laneIndex) & 0xFull) << 2);
  return true;
}

constexpr bool unpackSimdLaneImm(uint64_t imm, SimdLaneImm &out) {
  if ((imm & ~0x3Full) != 0) {
    return false;
  }
  const uint64_t rawLane = imm & 0x3ull;
  if (!isValidSimdLaneType(rawLane)) {
    return false;
  }
  const auto laneType = static_cast<SimdLaneType>(rawLane);
  const auto laneIndex = static_cast<uint8_t>((imm >> 2) & 0xFull);
  if (laneIndex >= simdLaneCount(laneType)) {
    return false;
  }
  out = SimdLaneImm{laneType, laneIndex};
  return true;
}

constexpr bool
packSimdMemoryImm(SimdLaneType laneType, uint8_t alignExp, uint64_t &out, uint8_t flags = 0) {
  if (alignExp > SimdMaxAlignExp || flags != 0) {
    return false;
  }
  out = (static_cast<uint64_t>(laneType) & 0x3ull) |
        ((static_cast<uint64_t>(alignExp) & 0xFull) << 2) |
        ((static_cast<uint64_t>(flags) & 0x3ull) << 6);
  return true;
}

constexpr bool unpackSimdMemoryImm(uint64_t imm, SimdMemoryImm &out) {
  if ((imm & ~0xFFull) != 0) {
    return false;
  }
  const uint64_t rawLane = imm & 0x3ull;
  if (!isValidSimdLaneType(rawLane)) {
    return false;
  }
  const auto alignExp = static_cast<uint8_t>((imm >> 2) & 0xFull);
  const auto flags = static_cast<uint8_t>((imm >> 6) & 0x3ull);
  if (alignExp > SimdMaxAlignExp || flags != 0) {
    return false;
  }
  out = SimdMemoryImm{static_cast<SimdLaneType>(rawLane), alignExp, flags};
  return true;
}

template <typename SubOp>
constexpr bool packSimdOpImm(SimdLaneType laneType, SubOp op, uint64_t &out, uint8_t flags = 0) {
  if (flags != 0) {
    return false;
  }
  out = (static_cast<uint64_t>(laneType) & 0x3ull) |
        ((static_cast<uint64_t>(op) & 0xFFull) << 2) |
        ((static_cast<uint64_t>(flags) & 0x3Full) << 10);
  return true;
}

template <typename SubOp, typename Validator>
constexpr bool
unpackSimdOpImm(uint64_t imm, uint8_t maxSubOp, Validator isValid, SimdOpImm<SubOp> &out) {
  if ((imm & ~0xFFFFull) != 0) {
    return false;
  }
  const uint64_t rawLane = imm & 0x3ull;
  const auto rawOp = static_cast<uint8_t>((imm >> 2) & 0xFFull);
  const auto flags = static_cast<uint8_t>((imm >> 10) & 0x3Full);
  if (!isValidSimdLaneType(rawLane) || rawOp > maxSubOp || flags != 0) {
    return false;
  }
  const auto laneType = static_cast<SimdLaneType>(rawLane);
  const auto op = static_cast<SubOp>(rawOp);
  if (!isValid(laneType, op)) {
    return false;
  }
  out = SimdOpImm<SubOp>{laneType, op, flags};
  return true;
}

constexpr bool unpackSimdUnaryImm(uint64_t imm, SimdOpImm<SimdUnaryOp> &out) {
  return unpackSimdOpImm(imm, SimdUnaryOpMax, isValidSimdUnaryOp, out);
}

constexpr bool unpackSimdBinaryImm(uint64_t imm, SimdOpImm<SimdBinaryOp> &out) {
  return unpackSimdOpImm(imm, SimdBinaryOpMax, isValidSimdBinaryOp, out);
}

constexpr bool unpackSimdTernaryImm(uint64_t imm, SimdOpImm<SimdTernaryOp> &out) {
  return unpackSimdOpImm(imm, SimdTernaryOpMax, isValidSimdTernaryOp, out);
}

constexpr bool unpackSimdCmpImm(uint64_t imm, SimdOpImm<SimdCmpOp> &out) {
  return unpackSimdOpImm(imm, SimdCmpOpMax, isValidSimdCmpOp, out);
}

constexpr bool packSimdShuffleImm(const std::array<uint8_t, 16> &indices, uint64_t &out) {
  uint64_t packed = 0;
  for (size_t i = 0; i < 16; ++i) {
    if (indices[i] >= 16) {
      return false;
    }
    packed |= static_cast<uint64_t>(indices[i]) << (i * 4);
  }
  out = packed;
  return true;
}

constexpr std::array<uint8_t, 16> unpackSimdShuffleImm(uint64_t imm) {
  std::array<uint8_t, 16> indices{};
  for (size_t i = 0; i < 16; ++i) {
    indices[i] = static_cast<uint8_t>((imm >> (i * 4)) & 0xFull);
  }
  return indices;
}

// Memory access fault rules shared by reference semantics, verifier helpers, and VM execution.
enum class SimdMemoryFault : uint8_t {
  None = 0,
  NullPointer,
  Misaligned,
  OutOfBounds,
};

constexpr uint64_t simdAlignmentBytes(uint8_t alignExp) {
  return uint64_t{1} << alignExp;
}

constexpr SimdMemoryFault checkSimdMemoryAccess(uint64_t address,
                                                uint64_t regionBase,
                                                uint64_t regionSizeBytes,
                                                uint8_t alignExp) {
  if (address == 0) {
    return SimdMemoryFault::NullPointer;
  }
  const uint64_t align = simdAlignmentBytes(alignExp);
  if ((address & (align - 1)) != 0) {
    return SimdMemoryFault::Misaligned;
  }
  if (address < regionBase) {
    return SimdMemoryFault::OutOfBounds;
  }
  const uint64_t offset = address - regionBase;
  if (offset > regionSizeBytes || regionSizeBytes - offset < Simd128ByteSize) {
    return SimdMemoryFault::OutOfBounds;
  }
  return SimdMemoryFault::None;
}

} // namespace primec
