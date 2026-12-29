#include "IrToOptCppSimd.h"

#include <cstdint>
#include <string>

namespace primec::optcpp {

bool moduleUsesSimd(const SsaModule &module) {
  for (const SsaFunction &function : module.functions) {
    if (isOptCppSimdType(function.returnType)) {
      return true;
    }
    for (const SsaType paramType : function.parameterTypes) {
      if (isOptCppSimdType(paramType)) {
        return true;
      }
    }
    for (const SsaValue &value : function.values) {
      if (isOptCppSimdType(value.type)) {
        return true;
      }
    }
    for (const SsaBlock &block : function.blocks) {
      for (const SsaInstruction &instruction : block.instructions) {
        if (instruction.kind == SsaInstructionKind::Op && isSimdOpcode(instruction.op)) {
          return true;
        }
      }
    }
  }
  return false;
}

bool validateOptCppSimdAbi(const SsaModule &module, std::string &error) {
  for (const SsaFunction &function : module.functions) {
    if (isOptCppSimdType(function.returnType)) {
      error = "optexe does not yet support SIMD return types in " + function.name;
      return false;
    }
    for (const SsaType paramType : function.parameterTypes) {
      if (isOptCppSimdType(paramType)) {
        error = "optexe does not yet support SIMD parameters in " + function.name;
        return false;
      }
    }
  }
  return true;
}

const char *optCppSimdRuntimePreamble() {
  return R"cpp(
struct alignas(16) PsSimd128 {
  uint64_t lo = 0;
  uint64_t hi = 0;
};

constexpr uint32_t PsSimdCanonicalF32NaNBits = 0x7FC00000u;

inline void ps_simd_to_bytes(PsSimd128 v, uint8_t out[16]) {
  for (size_t i = 0; i < 8; ++i) {
    out[i] = static_cast<uint8_t>((v.lo >> (i * 8)) & 0xFFu);
    out[i + 8] = static_cast<uint8_t>((v.hi >> (i * 8)) & 0xFFu);
  }
}

inline PsSimd128 ps_simd_from_bytes(const uint8_t b[16]) {
  PsSimd128 out{};
  for (size_t i = 0; i < 8; ++i) {
    out.lo |= static_cast<uint64_t>(b[i]) << (i * 8);
    out.hi |= static_cast<uint64_t>(b[i + 8]) << (i * 8);
  }
  return out;
}

template <typename T> inline T ps_simd_read_lane(PsSimd128 v, size_t idx) {
  uint8_t b[16];
  ps_simd_to_bytes(v, b);
  T out{};
  std::memcpy(&out, b + idx * sizeof(T), sizeof(T));
  return out;
}

template <typename T> inline void ps_simd_write_lane(uint8_t b[16], size_t idx, T val) {
  std::memcpy(b + idx * sizeof(T), &val, sizeof(T));
}

inline float ps_simd_canon_f32(float v) {
  return std::isnan(v) ? std::bit_cast<float>(PsSimdCanonicalF32NaNBits) : v;
}

inline float ps_simd_nearest_f32(float v) {
  if (std::isnan(v)) return std::bit_cast<float>(PsSimdCanonicalF32NaNBits);
  if (std::isinf(v) || v == 0.0f) return v;
  const float fl = std::floor(v);
  const float diff = v - fl;
  if (diff < 0.5f) return fl;
  if (diff > 0.5f) return fl + 1.0f;
  const float half = fl * 0.5f;
  return (std::floor(half) == half) ? fl : (fl + 1.0f);
}

template <typename S> inline S ps_simd_sat_add_s(S a, S b) {
  const int64_t sum = static_cast<int64_t>(a) + static_cast<int64_t>(b);
  if (sum > static_cast<int64_t>(std::numeric_limits<S>::max())) return std::numeric_limits<S>::max();
  if (sum < static_cast<int64_t>(std::numeric_limits<S>::min())) return std::numeric_limits<S>::min();
  return static_cast<S>(sum);
}

template <typename S> inline S ps_simd_sat_sub_s(S a, S b) {
  const int64_t diff = static_cast<int64_t>(a) - static_cast<int64_t>(b);
  if (diff > static_cast<int64_t>(std::numeric_limits<S>::max())) return std::numeric_limits<S>::max();
  if (diff < static_cast<int64_t>(std::numeric_limits<S>::min())) return std::numeric_limits<S>::min();
  return static_cast<S>(diff);
}

inline PsSimd128 ps_simd_splat(uint8_t laneType, uint64_t scalar) {
  uint8_t b[16] = {};
  if (laneType <= 1) {
    const uint32_t v = static_cast<uint32_t>(scalar);
    for (size_t i = 0; i < 4; ++i) ps_simd_write_lane(b, i, v);
  } else if (laneType == 2) {
    const uint16_t v = static_cast<uint16_t>(scalar);
    for (size_t i = 0; i < 8; ++i) ps_simd_write_lane(b, i, v);
  } else {
    std::memset(b, static_cast<uint8_t>(scalar), 16);
  }
  return ps_simd_from_bytes(b);
}

inline uint64_t ps_simd_extract(uint8_t laneType, uint8_t idx, PsSimd128 v) {
  if (laneType == 0) return static_cast<uint64_t>(ps_simd_read_lane<uint32_t>(v, idx));
  if (laneType == 1) return static_cast<uint64_t>(static_cast<int64_t>(ps_simd_read_lane<int32_t>(v, idx)));
  if (laneType == 2) return static_cast<uint64_t>(static_cast<int64_t>(ps_simd_read_lane<int16_t>(v, idx)));
  return static_cast<uint64_t>(ps_simd_read_lane<uint8_t>(v, idx));
}

inline PsSimd128 ps_simd_replace(uint8_t laneType, uint8_t idx, PsSimd128 v, uint64_t scalar) {
  uint8_t b[16];
  ps_simd_to_bytes(v, b);
  if (laneType <= 1) ps_simd_write_lane(b, idx, static_cast<uint32_t>(scalar));
  else if (laneType == 2) ps_simd_write_lane(b, idx, static_cast<uint16_t>(scalar));
  else ps_simd_write_lane(b, idx, static_cast<uint8_t>(scalar));
  return ps_simd_from_bytes(b);
}

inline uint8_t *ps_simd_span(Rt &rt, uint64_t address, uint8_t alignExp, bool write) {
  if (address == 0) ps_fault("null SIMD memory address in IR");
  const uint64_t align = uint64_t{1} << alignExp;
  if ((address & (align - 1)) != 0) {
    ps_fault("misaligned SIMD memory address in IR: " + std::to_string(address));
  }
  if (!VmHeapCore::isByteAddress(address)) {
    ps_fault("invalid SIMD memory address in IR: " + std::to_string(address));
  }
  uint8_t *span = rt.heap.byteSpan(address, 16, write);
  if (span == nullptr) {
    ps_fault("SIMD memory access out of bounds in IR: " + std::to_string(address));
  }
  return span;
}

inline PsSimd128 ps_simd_load(Rt &rt, uint64_t address, uint8_t alignExp) {
  const uint8_t *span = ps_simd_span(rt, address, alignExp, false);
  return ps_simd_from_bytes(span);
}

inline void ps_simd_store(Rt &rt, uint64_t address, uint8_t alignExp, PsSimd128 v) {
  uint8_t *span = ps_simd_span(rt, address, alignExp, true);
  ps_simd_to_bytes(v, span);
}

template <typename U, typename S> inline U ps_simd_int_unary(uint8_t op, U raw) {
  switch (op) {
  case 0: return static_cast<U>(U{0} - raw);
  case 1:
    if constexpr (!std::is_signed_v<S>) return raw;
    else return static_cast<S>(raw) < 0 ? static_cast<U>(U{0} - raw) : raw;
  case 7: return static_cast<U>(~raw);
  case 8:
    if (static_cast<S>(raw) == std::numeric_limits<S>::min()) return static_cast<U>(std::numeric_limits<S>::max());
    return static_cast<U>(U{0} - raw);
  case 9:
    if (static_cast<S>(raw) == std::numeric_limits<S>::min()) return static_cast<U>(std::numeric_limits<S>::max());
    return static_cast<S>(raw) < 0 ? static_cast<U>(U{0} - raw) : raw;
  default: return raw;
  }
}

inline PsSimd128 ps_simd_unary(uint8_t laneType, uint8_t op, PsSimd128 a) {
  uint8_t b[16] = {};
  if (laneType == 0) {
    for (size_t i = 0; i < 4; ++i) {
      const float av = ps_simd_read_lane<float>(a, i);
      float r = av;
      switch (op) {
      case 0: r = std::bit_cast<float>(std::bit_cast<uint32_t>(av) ^ 0x80000000u); break;
      case 1: r = std::bit_cast<float>(std::bit_cast<uint32_t>(av) & 0x7FFFFFFFu); break;
      case 2: r = ps_simd_canon_f32(std::sqrt(av)); break;
      case 3: r = ps_simd_canon_f32(std::floor(av)); break;
      case 4: r = ps_simd_canon_f32(std::ceil(av)); break;
      case 5: r = ps_simd_canon_f32(std::trunc(av)); break;
      case 6: r = ps_simd_nearest_f32(av); break;
      case 7: r = std::bit_cast<float>(~std::bit_cast<uint32_t>(av)); break;
      default: break;
      }
      ps_simd_write_lane(b, i, r);
    }
  } else if (laneType == 1) {
    for (size_t i = 0; i < 4; ++i) ps_simd_write_lane(b, i, ps_simd_int_unary<uint32_t, int32_t>(op, ps_simd_read_lane<uint32_t>(a, i)));
  } else if (laneType == 2) {
    for (size_t i = 0; i < 8; ++i) ps_simd_write_lane(b, i, ps_simd_int_unary<uint16_t, int16_t>(op, ps_simd_read_lane<uint16_t>(a, i)));
  } else {
    for (size_t i = 0; i < 16; ++i) ps_simd_write_lane(b, i, ps_simd_int_unary<uint8_t, uint8_t>(op, ps_simd_read_lane<uint8_t>(a, i)));
  }
  return ps_simd_from_bytes(b);
}

template <typename U, typename S> inline U ps_simd_int_binary(uint8_t op, U lhs, U rhs) {
  constexpr unsigned Mask = static_cast<unsigned>(sizeof(U) * 8 - 1);
  switch (op) {
  case 0: return static_cast<U>(lhs + rhs);
  case 1: return static_cast<U>(lhs - rhs);
  case 2: return static_cast<U>(lhs * rhs);
  case 4: return std::is_signed_v<S> ? (static_cast<S>(lhs) < static_cast<S>(rhs) ? lhs : rhs) : (lhs < rhs ? lhs : rhs);
  case 5: return std::is_signed_v<S> ? (static_cast<S>(lhs) > static_cast<S>(rhs) ? lhs : rhs) : (lhs > rhs ? lhs : rhs);
  case 6:
    if constexpr (std::is_signed_v<S>) return static_cast<U>(ps_simd_sat_add_s(static_cast<S>(lhs), static_cast<S>(rhs)));
    else return static_cast<U>((static_cast<uint32_t>(lhs) + static_cast<uint32_t>(rhs)) > 255u ? 255u : lhs + rhs);
  case 7:
    if constexpr (std::is_signed_v<S>) return static_cast<U>(ps_simd_sat_sub_s(static_cast<S>(lhs), static_cast<S>(rhs)));
    else return lhs < rhs ? U{0} : static_cast<U>(lhs - rhs);
  case 8: return static_cast<U>(lhs & rhs);
  case 9: return static_cast<U>(lhs | rhs);
  case 10: return static_cast<U>(lhs ^ rhs);
  case 11: return static_cast<U>(lhs & ~rhs);
  case 12: return static_cast<U>(lhs << (rhs & Mask));
  case 13: return static_cast<U>(static_cast<S>(lhs) >> (rhs & Mask));
  case 14: return static_cast<U>(lhs >> (rhs & Mask));
  default: return lhs;
  }
}

inline PsSimd128 ps_simd_binary(uint8_t laneType, uint8_t op, PsSimd128 a, PsSimd128 c) {
  uint8_t b[16] = {};
  if (laneType == 0) {
    for (size_t i = 0; i < 4; ++i) {
      const float av = ps_simd_read_lane<float>(a, i);
      const float bv = ps_simd_read_lane<float>(c, i);
      float r = av;
      switch (op) {
      case 0: r = ps_simd_canon_f32(av + bv); break;
      case 1: r = ps_simd_canon_f32(av - bv); break;
      case 2: r = ps_simd_canon_f32(av * bv); break;
      case 3: r = ps_simd_canon_f32(av / bv); break;
      case 4:
        if (std::isnan(av) || std::isnan(bv)) r = std::bit_cast<float>(PsSimdCanonicalF32NaNBits);
        else if (av == 0.0f && bv == 0.0f) r = (std::signbit(av) || std::signbit(bv)) ? -0.0f : 0.0f;
        else r = av < bv ? av : bv;
        break;
      case 5:
        if (std::isnan(av) || std::isnan(bv)) r = std::bit_cast<float>(PsSimdCanonicalF32NaNBits);
        else if (av == 0.0f && bv == 0.0f) r = (!std::signbit(av) || !std::signbit(bv)) ? 0.0f : -0.0f;
        else r = av > bv ? av : bv;
        break;
      case 8: r = std::bit_cast<float>(std::bit_cast<uint32_t>(av) & std::bit_cast<uint32_t>(bv)); break;
      case 9: r = std::bit_cast<float>(std::bit_cast<uint32_t>(av) | std::bit_cast<uint32_t>(bv)); break;
      case 10: r = std::bit_cast<float>(std::bit_cast<uint32_t>(av) ^ std::bit_cast<uint32_t>(bv)); break;
      case 11: r = std::bit_cast<float>(std::bit_cast<uint32_t>(av) & ~std::bit_cast<uint32_t>(bv)); break;
      default: break;
      }
      ps_simd_write_lane(b, i, r);
    }
  } else if (laneType == 1) {
    for (size_t i = 0; i < 4; ++i) ps_simd_write_lane(b, i, ps_simd_int_binary<uint32_t, int32_t>(op, ps_simd_read_lane<uint32_t>(a, i), ps_simd_read_lane<uint32_t>(c, i)));
  } else if (laneType == 2) {
    for (size_t i = 0; i < 8; ++i) ps_simd_write_lane(b, i, ps_simd_int_binary<uint16_t, int16_t>(op, ps_simd_read_lane<uint16_t>(a, i), ps_simd_read_lane<uint16_t>(c, i)));
  } else {
    for (size_t i = 0; i < 16; ++i) ps_simd_write_lane(b, i, ps_simd_int_binary<uint8_t, uint8_t>(op, ps_simd_read_lane<uint8_t>(a, i), ps_simd_read_lane<uint8_t>(c, i)));
  }
  return ps_simd_from_bytes(b);
}

inline PsSimd128 ps_simd_ternary(uint8_t laneType, uint8_t op, PsSimd128 a, PsSimd128 b, PsSimd128 c) {
  uint8_t out[16] = {};
  if (laneType == 0) {
    for (size_t i = 0; i < 4; ++i) {
      const float av = ps_simd_read_lane<float>(a, i);
      const float bv = ps_simd_read_lane<float>(b, i);
      const float cv = ps_simd_read_lane<float>(c, i);
      ps_simd_write_lane(out, i, ps_simd_canon_f32(op == 1 ? std::fma(-av, bv, cv) : std::fma(av, bv, cv)));
    }
  }
  return ps_simd_from_bytes(out);
}

template <typename T> inline bool ps_simd_cmp_pred(uint8_t op, T a, T b) {
  switch (op) {
  case 0: return a == b;
  case 1: return a != b;
  case 2: return a < b;
  case 3: return a <= b;
  case 4: return a > b;
  case 5: return a >= b;
  default: return false;
  }
}

inline PsSimd128 ps_simd_cmp(uint8_t laneType, uint8_t op, PsSimd128 a, PsSimd128 c) {
  uint8_t b[16] = {};
  if (laneType == 0) {
    for (size_t i = 0; i < 4; ++i) ps_simd_write_lane<uint32_t>(b, i, ps_simd_cmp_pred(op, ps_simd_read_lane<float>(a, i), ps_simd_read_lane<float>(c, i)) ? 0xFFFFFFFFu : 0u);
  } else if (laneType == 1) {
    for (size_t i = 0; i < 4; ++i) ps_simd_write_lane<uint32_t>(b, i, ps_simd_cmp_pred(op, ps_simd_read_lane<int32_t>(a, i), ps_simd_read_lane<int32_t>(c, i)) ? 0xFFFFFFFFu : 0u);
  } else if (laneType == 2) {
    for (size_t i = 0; i < 8; ++i) ps_simd_write_lane<uint16_t>(b, i, ps_simd_cmp_pred(op, ps_simd_read_lane<int16_t>(a, i), ps_simd_read_lane<int16_t>(c, i)) ? uint16_t{0xFFFF} : uint16_t{0});
  } else {
    for (size_t i = 0; i < 16; ++i) ps_simd_write_lane<uint8_t>(b, i, ps_simd_cmp_pred(op, ps_simd_read_lane<uint8_t>(a, i), ps_simd_read_lane<uint8_t>(c, i)) ? uint8_t{0xFF} : uint8_t{0});
  }
  return ps_simd_from_bytes(b);
}

inline PsSimd128 ps_simd_shuffle(PsSimd128 a, uint64_t mask) {
  uint8_t src[16], out[16];
  ps_simd_to_bytes(a, src);
  for (size_t i = 0; i < 16; ++i) out[i] = src[(mask >> (i * 4)) & 0xFu];
  return ps_simd_from_bytes(out);
}

inline PsSimd128 ps_simd_select(PsSimd128 a, PsSimd128 b, PsSimd128 mask) {
  return PsSimd128{(a.lo & mask.lo) | (b.lo & ~mask.lo), (a.hi & mask.hi) | (b.hi & ~mask.hi)};
}
)cpp";
}

bool emitOptCppSimdOp(const SsaInstruction &instruction,
                      const std::vector<std::string> &args,
                      std::string &expression,
                      bool &isEffect,
                      bool &readsMemory,
                      bool &mayFault,
                      std::string &error) {
  isEffect = false;
  readsMemory = false;
  mayFault = false;
  const uint64_t imm = instruction.imm;

  switch (instruction.op) {
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (args.size() != 1 || !unpackSimdLaneTypeImm(imm, laneType)) {
      error = "optexe found invalid SimdSplat instruction";
      return false;
    }
    expression = "ps_simd_splat(" + std::to_string(static_cast<unsigned>(laneType)) + ", " +
                 args[0] + ")";
    return true;
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm decoded{};
    if (args.size() != 1 || !unpackSimdLaneImm(imm, decoded)) {
      error = "optexe found invalid SimdExtractLane instruction";
      return false;
    }
    expression = "ps_simd_extract(" + std::to_string(static_cast<unsigned>(decoded.laneType)) +
                 ", " + std::to_string(static_cast<unsigned>(decoded.laneIndex)) + ", " + args[0] +
                 ")";
    return true;
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (args.size() != 2 || !unpackSimdLaneImm(imm, decoded)) {
      error = "optexe found invalid SimdReplaceLane instruction";
      return false;
    }
    expression = "ps_simd_replace(" + std::to_string(static_cast<unsigned>(decoded.laneType)) +
                 ", " + std::to_string(static_cast<unsigned>(decoded.laneIndex)) + ", " + args[0] +
                 ", " + args[1] + ")";
    return true;
  }
  case IrOpcode::SimdLoad: {
    SimdMemoryImm decoded{};
    if (args.size() != 1 || !unpackSimdMemoryImm(imm, decoded)) {
      error = "optexe found invalid SimdLoad instruction";
      return false;
    }
    readsMemory = true;
    mayFault = true;
    expression = "ps_simd_load(rt, " + args[0] + ", " +
                 std::to_string(static_cast<unsigned>(decoded.alignExp)) + ")";
    return true;
  }
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (args.size() != 2 || !unpackSimdMemoryImm(imm, decoded)) {
      error = "optexe found invalid SimdStore instruction";
      return false;
    }
    isEffect = true;
    mayFault = true;
    expression = "ps_simd_store(rt, " + args[0] + ", " +
                 std::to_string(static_cast<unsigned>(decoded.alignExp)) + ", " + args[1] + ")";
    return true;
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (args.size() != 1 || !unpackSimdUnaryImm(imm, decoded)) {
      error = "optexe found invalid SimdUnary instruction";
      return false;
    }
    expression = "ps_simd_unary(" + std::to_string(static_cast<unsigned>(decoded.laneType)) + ", " +
                 std::to_string(static_cast<unsigned>(decoded.op)) + ", " + args[0] + ")";
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (args.size() != 2 || !unpackSimdBinaryImm(imm, decoded)) {
      error = "optexe found invalid SimdBinary instruction";
      return false;
    }
    expression = "ps_simd_binary(" + std::to_string(static_cast<unsigned>(decoded.laneType)) +
                 ", " + std::to_string(static_cast<unsigned>(decoded.op)) + ", " + args[0] + ", " +
                 args[1] + ")";
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (args.size() != 3 || !unpackSimdTernaryImm(imm, decoded)) {
      error = "optexe found invalid SimdTernary instruction";
      return false;
    }
    expression = "ps_simd_ternary(" + std::to_string(static_cast<unsigned>(decoded.laneType)) +
                 ", " + std::to_string(static_cast<unsigned>(decoded.op)) + ", " + args[0] + ", " +
                 args[1] + ", " + args[2] + ")";
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (args.size() != 2 || !unpackSimdCmpImm(imm, decoded)) {
      error = "optexe found invalid SimdCmp instruction";
      return false;
    }
    expression = "ps_simd_cmp(" + std::to_string(static_cast<unsigned>(decoded.laneType)) + ", " +
                 std::to_string(static_cast<unsigned>(decoded.op)) + ", " + args[0] + ", " +
                 args[1] + ")";
    return true;
  }
  case IrOpcode::SimdShuffle:
    if (args.size() != 1) {
      error = "optexe found invalid SimdShuffle instruction";
      return false;
    }
    expression = "ps_simd_shuffle(" + args[0] + ", UINT64_C(" + std::to_string(imm) + "))";
    return true;
  case IrOpcode::SimdSelect: {
    SimdLaneType laneType = SimdLaneType::F32x4;
    if (args.size() != 3 || !unpackSimdLaneTypeImm(imm, laneType)) {
      error = "optexe found invalid SimdSelect instruction";
      return false;
    }
    expression = "ps_simd_select(" + args[0] + ", " + args[1] + ", " + args[2] + ")";
    return true;
  }
  default:
    error = "optexe encountered unsupported SIMD opcode";
    return false;
  }
}

} // namespace primec::optcpp
