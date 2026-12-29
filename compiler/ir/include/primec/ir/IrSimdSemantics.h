#pragma once

#include "primec/ir/IrSimd.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace primec {

// Deterministic quiet canonical NaN used for every f32x4 SIMD operation that produces a NaN.
constexpr uint32_t SimdCanonicalF32NaNBits = 0x7FC00000u;

namespace ir_simd_detail {

inline std::array<uint8_t, 16> toBytes(Simd128 value) {
  std::array<uint8_t, 16> bytes{};
  for (size_t i = 0; i < 8; ++i) {
    bytes[i] = static_cast<uint8_t>((value.lo >> (i * 8)) & 0xFFu);
    bytes[i + 8] = static_cast<uint8_t>((value.hi >> (i * 8)) & 0xFFu);
  }
  return bytes;
}

inline Simd128 fromBytes(const std::array<uint8_t, 16> &bytes) {
  Simd128 out;
  for (size_t i = 0; i < 8; ++i) {
    out.lo |= static_cast<uint64_t>(bytes[i]) << (i * 8);
    out.hi |= static_cast<uint64_t>(bytes[i + 8]) << (i * 8);
  }
  return out;
}

template <typename T> inline T readLane(Simd128 value, size_t laneIndex) {
  const auto bytes = toBytes(value);
  T out{};
  std::memcpy(&out, bytes.data() + laneIndex * sizeof(T), sizeof(T));
  return out;
}

template <typename T> inline void writeLane(std::array<uint8_t, 16> &bytes, size_t laneIndex, T value) {
  std::memcpy(bytes.data() + laneIndex * sizeof(T), &value, sizeof(T));
}

inline float canonicalizeF32(float value) {
  const uint32_t bits = std::bit_cast<uint32_t>(value);
  if ((bits & 0x7F800000u) == 0x7F800000u && (bits & 0x007FFFFFu) != 0u) {
    return std::bit_cast<float>(SimdCanonicalF32NaNBits);
  }
  return value;
}

inline float roundNearestEvenF32(float value) {
  if (std::isnan(value)) {
    return std::bit_cast<float>(SimdCanonicalF32NaNBits);
  }
  if (std::isinf(value) || value == 0.0f) {
    return value;
  }
  const float floored = std::floor(value);
  const float diff = value - floored;
  if (diff < 0.5f) {
    return floored;
  }
  if (diff > 0.5f) {
    return floored + 1.0f;
  }
  // Exact half-way: pick the even integer neighbor.
  const float half = floored * 0.5f;
  if (std::floor(half) == half) {
    return floored;
  }
  return floored + 1.0f;
}

template <typename Signed> inline Signed satAddSigned(Signed a, Signed b) {
  using Wide = int64_t;
  const Wide sum = static_cast<Wide>(a) + static_cast<Wide>(b);
  if (sum > static_cast<Wide>(std::numeric_limits<Signed>::max())) {
    return std::numeric_limits<Signed>::max();
  }
  if (sum < static_cast<Wide>(std::numeric_limits<Signed>::min())) {
    return std::numeric_limits<Signed>::min();
  }
  return static_cast<Signed>(sum);
}

template <typename Signed> inline Signed satSubSigned(Signed a, Signed b) {
  using Wide = int64_t;
  const Wide diff = static_cast<Wide>(a) - static_cast<Wide>(b);
  if (diff > static_cast<Wide>(std::numeric_limits<Signed>::max())) {
    return std::numeric_limits<Signed>::max();
  }
  if (diff < static_cast<Wide>(std::numeric_limits<Signed>::min())) {
    return std::numeric_limits<Signed>::min();
  }
  return static_cast<Signed>(diff);
}

inline uint8_t satAddU8(uint8_t a, uint8_t b) {
  const uint32_t sum = static_cast<uint32_t>(a) + static_cast<uint32_t>(b);
  return sum > 255u ? uint8_t{255} : static_cast<uint8_t>(sum);
}

inline uint8_t satSubU8(uint8_t a, uint8_t b) {
  return a < b ? uint8_t{0} : static_cast<uint8_t>(a - b);
}

template <typename Unsigned, typename Signed>
inline Unsigned evalIntUnaryLane(SimdUnaryOp op, Unsigned raw) {
  constexpr bool IsSigned = std::is_signed_v<Signed>;
  switch (op) {
  case SimdUnaryOp::Neg:
    return static_cast<Unsigned>(Unsigned{0} - raw);
  case SimdUnaryOp::Abs: {
    if constexpr (!IsSigned) {
      return raw;
    } else {
      const auto s = static_cast<Signed>(raw);
      return s < 0 ? static_cast<Unsigned>(Unsigned{0} - raw) : raw;
    }
  }
  case SimdUnaryOp::SatNeg: {
    const auto s = static_cast<Signed>(raw);
    if (s == std::numeric_limits<Signed>::min()) {
      return static_cast<Unsigned>(std::numeric_limits<Signed>::max());
    }
    return static_cast<Unsigned>(Unsigned{0} - raw);
  }
  case SimdUnaryOp::SatAbs: {
    const auto s = static_cast<Signed>(raw);
    if (s == std::numeric_limits<Signed>::min()) {
      return static_cast<Unsigned>(std::numeric_limits<Signed>::max());
    }
    return s < 0 ? static_cast<Unsigned>(Unsigned{0} - raw) : raw;
  }
  case SimdUnaryOp::Not:
    return static_cast<Unsigned>(~raw);
  default:
    return raw;
  }
}

template <typename Unsigned, typename Signed>
inline Unsigned evalIntBinaryLane(SimdBinaryOp op, Unsigned lhs, Unsigned rhs) {
  constexpr bool IsSigned = std::is_signed_v<Signed>;
  constexpr unsigned ShiftMask = static_cast<unsigned>(sizeof(Unsigned) * 8 - 1);
  switch (op) {
  case SimdBinaryOp::Add:
    return static_cast<Unsigned>(lhs + rhs);
  case SimdBinaryOp::Sub:
    return static_cast<Unsigned>(lhs - rhs);
  case SimdBinaryOp::Mul:
    return static_cast<Unsigned>(lhs * rhs);
  case SimdBinaryOp::Min:
    if constexpr (IsSigned) {
      return static_cast<Signed>(lhs) < static_cast<Signed>(rhs) ? lhs : rhs;
    } else {
      return lhs < rhs ? lhs : rhs;
    }
  case SimdBinaryOp::Max:
    if constexpr (IsSigned) {
      return static_cast<Signed>(lhs) > static_cast<Signed>(rhs) ? lhs : rhs;
    } else {
      return lhs > rhs ? lhs : rhs;
    }
  case SimdBinaryOp::SatAdd:
    if constexpr (IsSigned) {
      return static_cast<Unsigned>(
          satAddSigned(static_cast<Signed>(lhs), static_cast<Signed>(rhs)));
    } else {
      return satAddU8(lhs, rhs);
    }
  case SimdBinaryOp::SatSub:
    if constexpr (IsSigned) {
      return static_cast<Unsigned>(
          satSubSigned(static_cast<Signed>(lhs), static_cast<Signed>(rhs)));
    } else {
      return satSubU8(lhs, rhs);
    }
  case SimdBinaryOp::And:
    return static_cast<Unsigned>(lhs & rhs);
  case SimdBinaryOp::Or:
    return static_cast<Unsigned>(lhs | rhs);
  case SimdBinaryOp::Xor:
    return static_cast<Unsigned>(lhs ^ rhs);
  case SimdBinaryOp::AndNot:
    return static_cast<Unsigned>(lhs & ~rhs);
  case SimdBinaryOp::Shl:
    return static_cast<Unsigned>(lhs << (rhs & ShiftMask));
  case SimdBinaryOp::ShrS:
    return static_cast<Unsigned>(static_cast<Signed>(lhs) >> (rhs & ShiftMask));
  case SimdBinaryOp::ShrU:
    return static_cast<Unsigned>(lhs >> (rhs & ShiftMask));
  default:
    return lhs;
  }
}

template <typename T> inline bool evalCmpOrdered(SimdCmpOp op, T lhs, T rhs) {
  switch (op) {
  case SimdCmpOp::Eq:
    return lhs == rhs;
  case SimdCmpOp::Ne:
    return lhs != rhs;
  case SimdCmpOp::Lt:
    return lhs < rhs;
  case SimdCmpOp::Le:
    return lhs <= rhs;
  case SimdCmpOp::Gt:
    return lhs > rhs;
  case SimdCmpOp::Ge:
    return lhs >= rhs;
  }
  return false;
}

inline float evalFloatUnaryLane(SimdUnaryOp op, float a) {
  switch (op) {
  case SimdUnaryOp::Neg:
    return std::bit_cast<float>(std::bit_cast<uint32_t>(a) ^ 0x80000000u);
  case SimdUnaryOp::Abs:
    return std::bit_cast<float>(std::bit_cast<uint32_t>(a) & 0x7FFFFFFFu);
  case SimdUnaryOp::Sqrt:
    return canonicalizeF32(std::sqrt(a));
  case SimdUnaryOp::Floor:
    return canonicalizeF32(std::floor(a));
  case SimdUnaryOp::Ceil:
    return canonicalizeF32(std::ceil(a));
  case SimdUnaryOp::Trunc:
    return canonicalizeF32(std::trunc(a));
  case SimdUnaryOp::Nearest:
    return roundNearestEvenF32(a);
  case SimdUnaryOp::Not:
    return std::bit_cast<float>(~std::bit_cast<uint32_t>(a));
  default:
    return a;
  }
}

inline float evalFloatBinaryLane(SimdBinaryOp op, float a, float b) {
  switch (op) {
  case SimdBinaryOp::Add:
    return canonicalizeF32(a + b);
  case SimdBinaryOp::Sub:
    return canonicalizeF32(a - b);
  case SimdBinaryOp::Mul:
    return canonicalizeF32(a * b);
  case SimdBinaryOp::Div:
    return canonicalizeF32(a / b);
  case SimdBinaryOp::Min:
    if (std::isnan(a) || std::isnan(b)) {
      return std::bit_cast<float>(SimdCanonicalF32NaNBits);
    }
    if (a == 0.0f && b == 0.0f) {
      return (std::signbit(a) || std::signbit(b)) ? -0.0f : 0.0f;
    }
    return a < b ? a : b;
  case SimdBinaryOp::Max:
    if (std::isnan(a) || std::isnan(b)) {
      return std::bit_cast<float>(SimdCanonicalF32NaNBits);
    }
    if (a == 0.0f && b == 0.0f) {
      return (!std::signbit(a) || !std::signbit(b)) ? 0.0f : -0.0f;
    }
    return a > b ? a : b;
  case SimdBinaryOp::And:
    return std::bit_cast<float>(std::bit_cast<uint32_t>(a) & std::bit_cast<uint32_t>(b));
  case SimdBinaryOp::Or:
    return std::bit_cast<float>(std::bit_cast<uint32_t>(a) | std::bit_cast<uint32_t>(b));
  case SimdBinaryOp::Xor:
    return std::bit_cast<float>(std::bit_cast<uint32_t>(a) ^ std::bit_cast<uint32_t>(b));
  case SimdBinaryOp::AndNot:
    return std::bit_cast<float>(std::bit_cast<uint32_t>(a) & ~std::bit_cast<uint32_t>(b));
  default:
    return a;
  }
}

} // namespace ir_simd_detail

inline Simd128 evalSimdSplat(SimdLaneType laneType, uint64_t scalarSlot) {
  using namespace ir_simd_detail;
  std::array<uint8_t, 16> out{};
  switch (laneType) {
  case SimdLaneType::F32x4:
  case SimdLaneType::I32x4: {
    const auto lane = static_cast<uint32_t>(scalarSlot);
    for (size_t i = 0; i < 4; ++i) {
      writeLane(out, i, lane);
    }
    break;
  }
  case SimdLaneType::I16x8: {
    const auto lane = static_cast<uint16_t>(scalarSlot);
    for (size_t i = 0; i < 8; ++i) {
      writeLane(out, i, lane);
    }
    break;
  }
  case SimdLaneType::U8x16: {
    const auto lane = static_cast<uint8_t>(scalarSlot);
    out.fill(lane);
    break;
  }
  }
  return fromBytes(out);
}

inline uint64_t evalSimdExtractLane(SimdLaneType laneType, uint8_t laneIndex, Simd128 value) {
  using namespace ir_simd_detail;
  switch (laneType) {
  case SimdLaneType::F32x4:
    return static_cast<uint64_t>(readLane<uint32_t>(value, laneIndex));
  case SimdLaneType::I32x4:
    return static_cast<uint64_t>(static_cast<int64_t>(readLane<int32_t>(value, laneIndex)));
  case SimdLaneType::I16x8:
    return static_cast<uint64_t>(static_cast<int64_t>(readLane<int16_t>(value, laneIndex)));
  case SimdLaneType::U8x16:
    return static_cast<uint64_t>(readLane<uint8_t>(value, laneIndex));
  }
  return 0;
}

inline Simd128
evalSimdReplaceLane(SimdLaneType laneType, uint8_t laneIndex, Simd128 value, uint64_t scalarSlot) {
  using namespace ir_simd_detail;
  auto out = toBytes(value);
  switch (laneType) {
  case SimdLaneType::F32x4:
  case SimdLaneType::I32x4:
    writeLane(out, laneIndex, static_cast<uint32_t>(scalarSlot));
    break;
  case SimdLaneType::I16x8:
    writeLane(out, laneIndex, static_cast<uint16_t>(scalarSlot));
    break;
  case SimdLaneType::U8x16:
    writeLane(out, laneIndex, static_cast<uint8_t>(scalarSlot));
    break;
  }
  return fromBytes(out);
}

inline Simd128 evalSimdUnary(SimdLaneType laneType, SimdUnaryOp op, Simd128 a) {
  using namespace ir_simd_detail;
  std::array<uint8_t, 16> out{};
  switch (laneType) {
  case SimdLaneType::F32x4:
    for (size_t i = 0; i < 4; ++i) {
      writeLane(out, i, evalFloatUnaryLane(op, readLane<float>(a, i)));
    }
    break;
  case SimdLaneType::I32x4:
    for (size_t i = 0; i < 4; ++i) {
      writeLane(out, i, evalIntUnaryLane<uint32_t, int32_t>(op, readLane<uint32_t>(a, i)));
    }
    break;
  case SimdLaneType::I16x8:
    for (size_t i = 0; i < 8; ++i) {
      writeLane(out, i, evalIntUnaryLane<uint16_t, int16_t>(op, readLane<uint16_t>(a, i)));
    }
    break;
  case SimdLaneType::U8x16:
    for (size_t i = 0; i < 16; ++i) {
      writeLane(out, i, evalIntUnaryLane<uint8_t, uint8_t>(op, readLane<uint8_t>(a, i)));
    }
    break;
  }
  return fromBytes(out);
}

inline Simd128 evalSimdBinary(SimdLaneType laneType, SimdBinaryOp op, Simd128 a, Simd128 b) {
  using namespace ir_simd_detail;
  std::array<uint8_t, 16> out{};
  switch (laneType) {
  case SimdLaneType::F32x4:
    for (size_t i = 0; i < 4; ++i) {
      writeLane(out, i, evalFloatBinaryLane(op, readLane<float>(a, i), readLane<float>(b, i)));
    }
    break;
  case SimdLaneType::I32x4:
    for (size_t i = 0; i < 4; ++i) {
      writeLane(out,
                i,
                evalIntBinaryLane<uint32_t, int32_t>(
                    op, readLane<uint32_t>(a, i), readLane<uint32_t>(b, i)));
    }
    break;
  case SimdLaneType::I16x8:
    for (size_t i = 0; i < 8; ++i) {
      writeLane(out,
                i,
                evalIntBinaryLane<uint16_t, int16_t>(
                    op, readLane<uint16_t>(a, i), readLane<uint16_t>(b, i)));
    }
    break;
  case SimdLaneType::U8x16:
    for (size_t i = 0; i < 16; ++i) {
      writeLane(out,
                i,
                evalIntBinaryLane<uint8_t, uint8_t>(
                    op, readLane<uint8_t>(a, i), readLane<uint8_t>(b, i)));
    }
    break;
  }
  return fromBytes(out);
}

inline Simd128
evalSimdTernary(SimdLaneType laneType, SimdTernaryOp op, Simd128 a, Simd128 b, Simd128 c) {
  using namespace ir_simd_detail;
  std::array<uint8_t, 16> out{};
  if (laneType == SimdLaneType::F32x4) {
    for (size_t i = 0; i < 4; ++i) {
      const float av = readLane<float>(a, i);
      const float bv = readLane<float>(b, i);
      const float cv = readLane<float>(c, i);
      const float res = (op == SimdTernaryOp::Fnma) ? std::fma(-av, bv, cv) : std::fma(av, bv, cv);
      writeLane(out, i, canonicalizeF32(res));
    }
  }
  return fromBytes(out);
}

inline Simd128 evalSimdCmp(SimdLaneType laneType, SimdCmpOp op, Simd128 a, Simd128 b) {
  using namespace ir_simd_detail;
  std::array<uint8_t, 16> out{};
  switch (laneType) {
  case SimdLaneType::F32x4:
    for (size_t i = 0; i < 4; ++i) {
      const bool pred = evalCmpOrdered(op, readLane<float>(a, i), readLane<float>(b, i));
      writeLane<uint32_t>(out, i, pred ? 0xFFFFFFFFu : 0u);
    }
    break;
  case SimdLaneType::I32x4:
    for (size_t i = 0; i < 4; ++i) {
      const bool pred = evalCmpOrdered(op, readLane<int32_t>(a, i), readLane<int32_t>(b, i));
      writeLane<uint32_t>(out, i, pred ? 0xFFFFFFFFu : 0u);
    }
    break;
  case SimdLaneType::I16x8:
    for (size_t i = 0; i < 8; ++i) {
      const bool pred = evalCmpOrdered(op, readLane<int16_t>(a, i), readLane<int16_t>(b, i));
      writeLane<uint16_t>(out, i, pred ? uint16_t{0xFFFF} : uint16_t{0});
    }
    break;
  case SimdLaneType::U8x16:
    for (size_t i = 0; i < 16; ++i) {
      const bool pred = evalCmpOrdered(op, readLane<uint8_t>(a, i), readLane<uint8_t>(b, i));
      writeLane<uint8_t>(out, i, pred ? uint8_t{0xFF} : uint8_t{0});
    }
    break;
  }
  return fromBytes(out);
}

inline Simd128 evalSimdShuffle(Simd128 a, uint64_t shuffleImm) {
  using namespace ir_simd_detail;
  const auto src = toBytes(a);
  const auto indices = unpackSimdShuffleImm(shuffleImm);
  std::array<uint8_t, 16> out{};
  for (size_t i = 0; i < 16; ++i) {
    out[i] = src[indices[i]];
  }
  return fromBytes(out);
}

// Bitwise select: `(a & mask) | (b & ~mask)`.
inline Simd128 evalSimdSelect(Simd128 a, Simd128 b, Simd128 mask) {
  return Simd128{
      (a.lo & mask.lo) | (b.lo & ~mask.lo),
      (a.hi & mask.hi) | (b.hi & ~mask.hi),
  };
}

} // namespace primec
