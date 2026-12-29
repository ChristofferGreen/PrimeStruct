#pragma once

#include "WasmEmitterInternal.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"
#include "primec/ir/ssa/SsaModule.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace primec::wasm_simd_detail {


constexpr uint8_t WasmTypeV128 = 0x7b;
constexpr uint8_t WasmOpSimdPrefix = 0xfd;
constexpr uint8_t WasmOpUnreachable = 0x00;
constexpr uint8_t WasmOpBlock = 0x02;
constexpr uint8_t WasmOpLoop = 0x03;
constexpr uint8_t WasmOpIf = 0x04;
constexpr uint8_t WasmOpElse = 0x05;
constexpr uint8_t WasmOpEnd = 0x0b;
constexpr uint8_t WasmOpBr = 0x0c;
constexpr uint8_t WasmOpBrIf = 0x0d;
constexpr uint8_t WasmOpReturn = 0x0f;
constexpr uint8_t WasmOpCall = 0x10;
constexpr uint8_t WasmOpDrop = 0x1a;
constexpr uint8_t WasmOpSelect = 0x1b;
constexpr uint8_t WasmOpLocalGet = 0x20;
constexpr uint8_t WasmOpLocalSet = 0x21;
constexpr uint8_t WasmOpLocalTee = 0x22;
constexpr uint8_t WasmOpGlobalGet = 0x23;
constexpr uint8_t WasmOpGlobalSet = 0x24;
constexpr uint8_t WasmOpI64Load = 0x29;
constexpr uint8_t WasmOpI32Store = 0x36;
constexpr uint8_t WasmOpI64Store = 0x37;
constexpr uint8_t WasmOpI32Store8 = 0x3a;
constexpr uint8_t WasmOpMemorySize = 0x3f;
constexpr uint8_t WasmOpMemoryGrow = 0x40;
constexpr uint8_t WasmOpI32Const = 0x41;
constexpr uint8_t WasmOpI64Const = 0x42;
constexpr uint8_t WasmOpF32Const = 0x43;
constexpr uint8_t WasmOpI32Eqz = 0x45;
constexpr uint8_t WasmOpI32Eq = 0x46;
constexpr uint8_t WasmOpI32LtU = 0x49;
constexpr uint8_t WasmOpI32GtU = 0x4b;
constexpr uint8_t WasmOpI32GeU = 0x4f;
constexpr uint8_t WasmOpI64Eqz = 0x50;
constexpr uint8_t WasmOpI64Ne = 0x52;
constexpr uint8_t WasmOpI64LtS = 0x53;
constexpr uint8_t WasmOpI64GtS = 0x55;
constexpr uint8_t WasmOpI64LeU = 0x58;
constexpr uint8_t WasmOpI64GeU = 0x5a;
constexpr uint8_t WasmOpI32Add = 0x6a;
constexpr uint8_t WasmOpI32Sub = 0x6b;
constexpr uint8_t WasmOpI32Mul = 0x6c;
constexpr uint8_t WasmOpI32And = 0x71;
constexpr uint8_t WasmOpI32Or = 0x72;
constexpr uint8_t WasmOpI32Xor = 0x73;
constexpr uint8_t WasmOpI32Shl = 0x74;
constexpr uint8_t WasmOpI32ShrS = 0x75;
constexpr uint8_t WasmOpI32ShrU = 0x76;
constexpr uint8_t WasmOpI64Add = 0x7c;
constexpr uint8_t WasmOpI64Sub = 0x7d;
constexpr uint8_t WasmOpI64Mul = 0x7e;
constexpr uint8_t WasmOpI64And = 0x83;
constexpr uint8_t WasmOpI64Or = 0x84;
constexpr uint8_t WasmOpI64Xor = 0x85;
constexpr uint8_t WasmOpI64Shl = 0x86;
constexpr uint8_t WasmOpI64ShrS = 0x87;
constexpr uint8_t WasmOpI64ShrU = 0x88;
constexpr uint8_t WasmOpF32Neg = 0x8c;
constexpr uint8_t WasmOpI32WrapI64 = 0xa7;
constexpr uint8_t WasmOpI64ExtendI32S = 0xac;
constexpr uint8_t WasmOpI64ExtendI32U = 0xad;
constexpr uint8_t WasmOpI32ReinterpretF32 = 0xbc;
constexpr uint8_t WasmOpI64ReinterpretF64 = 0xbd;
constexpr uint8_t WasmOpF32ReinterpretI32 = 0xbe;
constexpr uint8_t WasmOpF64ReinterpretI64 = 0xbf;

// SIMD128 sub-opcodes (following 0xfd prefix, LEB128-encoded).
constexpr uint32_t SimdV128Load = 0x00;
constexpr uint32_t SimdV128Store = 0x0b;
constexpr uint32_t SimdV128Const = 0x0c;
constexpr uint32_t SimdI8x16Swizzle = 0x0e;
constexpr uint32_t SimdI8x16Splat = 0x0f;
constexpr uint32_t SimdI16x8Splat = 0x10;
constexpr uint32_t SimdI32x4Splat = 0x11;
constexpr uint32_t SimdF32x4Splat = 0x13;
constexpr uint32_t SimdI8x16ExtractLaneU = 0x16;
constexpr uint32_t SimdI8x16ReplaceLane = 0x17;
constexpr uint32_t SimdI16x8ExtractLaneS = 0x18;
constexpr uint32_t SimdI16x8ReplaceLane = 0x1a;
constexpr uint32_t SimdI32x4ExtractLane = 0x1b;
constexpr uint32_t SimdI32x4ReplaceLane = 0x1c;
constexpr uint32_t SimdF32x4ExtractLane = 0x1f;
constexpr uint32_t SimdF32x4ReplaceLane = 0x20;
constexpr uint32_t SimdI8x16Eq = 0x23;
constexpr uint32_t SimdI8x16Ne = 0x24;
constexpr uint32_t SimdI8x16LtU = 0x26;
constexpr uint32_t SimdI8x16GtU = 0x28;
constexpr uint32_t SimdI8x16LeU = 0x2a;
constexpr uint32_t SimdI8x16GeU = 0x2c;
constexpr uint32_t SimdI16x8Eq = 0x2d;
constexpr uint32_t SimdI16x8Ne = 0x2e;
constexpr uint32_t SimdI16x8LtS = 0x2f;
constexpr uint32_t SimdI16x8GtS = 0x31;
constexpr uint32_t SimdI16x8LeS = 0x33;
constexpr uint32_t SimdI16x8GeS = 0x35;
constexpr uint32_t SimdI32x4Eq = 0x37;
constexpr uint32_t SimdI32x4Ne = 0x38;
constexpr uint32_t SimdI32x4LtS = 0x39;
constexpr uint32_t SimdI32x4GtS = 0x3b;
constexpr uint32_t SimdI32x4LeS = 0x3d;
constexpr uint32_t SimdI32x4GeS = 0x3f;
constexpr uint32_t SimdF32x4Eq = 0x41;
constexpr uint32_t SimdF32x4Ne = 0x42;
constexpr uint32_t SimdF32x4Lt = 0x43;
constexpr uint32_t SimdF32x4Gt = 0x44;
constexpr uint32_t SimdF32x4Le = 0x45;
constexpr uint32_t SimdF32x4Ge = 0x46;
constexpr uint32_t SimdV128Not = 0x4d;
constexpr uint32_t SimdV128And = 0x4e;
constexpr uint32_t SimdV128AndNot = 0x4f;
constexpr uint32_t SimdV128Or = 0x50;
constexpr uint32_t SimdV128Xor = 0x51;
constexpr uint32_t SimdV128Bitselect = 0x52;
constexpr uint32_t SimdI8x16Neg = 0x61;
constexpr uint32_t SimdF32x4Ceil = 0x67;
constexpr uint32_t SimdF32x4Floor = 0x68;
constexpr uint32_t SimdF32x4Trunc = 0x69;
constexpr uint32_t SimdF32x4Nearest = 0x6a;
constexpr uint32_t SimdI8x16Add = 0x6e;
constexpr uint32_t SimdI8x16AddSatU = 0x70;
constexpr uint32_t SimdI8x16Sub = 0x71;
constexpr uint32_t SimdI8x16SubSatU = 0x73;
constexpr uint32_t SimdI8x16MinU = 0x77;
constexpr uint32_t SimdI8x16MaxU = 0x79;
constexpr uint32_t SimdI16x8Abs = 0x80;
constexpr uint32_t SimdI16x8Neg = 0x81;
constexpr uint32_t SimdI16x8Shl = 0x8b;
constexpr uint32_t SimdI16x8ShrU = 0x8d;
constexpr uint32_t SimdI16x8Add = 0x8e;
constexpr uint32_t SimdI16x8AddSatS = 0x8f;
constexpr uint32_t SimdI16x8Sub = 0x91;
constexpr uint32_t SimdI16x8SubSatS = 0x92;
constexpr uint32_t SimdI16x8Mul = 0x95;
constexpr uint32_t SimdI16x8MinS = 0x96;
constexpr uint32_t SimdI16x8MaxS = 0x98;
constexpr uint32_t SimdI32x4Abs = 0xa0;
constexpr uint32_t SimdI32x4Neg = 0xa1;
constexpr uint32_t SimdI32x4Add = 0xae;
constexpr uint32_t SimdI32x4Sub = 0xb1;
constexpr uint32_t SimdI32x4Mul = 0xb5;
constexpr uint32_t SimdI32x4MinS = 0xb6;
constexpr uint32_t SimdI32x4MaxS = 0xb8;
constexpr uint32_t SimdF32x4Abs = 0xe0;
constexpr uint32_t SimdF32x4Neg = 0xe1;
constexpr uint32_t SimdF32x4Sqrt = 0xe3;
constexpr uint32_t SimdF32x4Add = 0xe4;
constexpr uint32_t SimdF32x4Sub = 0xe5;
constexpr uint32_t SimdF32x4Mul = 0xe6;
constexpr uint32_t SimdF32x4Div = 0xe7;
constexpr uint32_t SimdF32x4Min = 0xe8;
constexpr uint32_t SimdF32x4Max = 0xe9;

// Linear memory layout for standalone SIMD SSA modules:
// [0..1023]: I/O scratch (iov, nwritten, digits buffer)
// [1024..1024+4095]: allocation table (256 entries x (u64 base, u64 size))
// [8192..]: 16-byte aligned bump-allocated heap
constexpr uint32_t IoScratchIov = 0;
constexpr uint32_t IoScratchWritten = 16;
constexpr uint32_t IoScratchDigits = 32;
constexpr uint32_t AllocTableBase = 1024;
constexpr uint32_t AllocTableMax = 256;
constexpr uint32_t HeapInitialBase = 8192;

// Globals: 0 = heapBump (i32), 1 = allocCount (i32)
constexpr uint32_t GlobalHeapBump = 0;
constexpr uint32_t GlobalAllocCount = 1;

inline bool isSimdSsaType(SsaType type) {
  return type == SsaType::F32x4 || type == SsaType::I32x4 || type == SsaType::I16x8 ||
         type == SsaType::U8x16;
}

inline uint8_t ssaTypeToWasmType(SsaType type) {
  switch (type) {
  case SsaType::F32x4:
  case SsaType::I32x4:
  case SsaType::I16x8:
  case SsaType::U8x16:
    return WasmTypeV128;
  case SsaType::F32:
    return WasmTypeF32;
  case SsaType::F64:
    return WasmTypeF64;
  case SsaType::I64:
  case SsaType::U64:
  case SsaType::Ptr:
    return WasmTypeI64;
  case SsaType::I32:
  case SsaType::U8:
  case SsaType::Bool:
  case SsaType::Void:
    return WasmTypeI32;
  }
  return WasmTypeI32;
}

inline void emitSimdOp(uint32_t subOp, std::vector<uint8_t> &out) {
  out.push_back(WasmOpSimdPrefix);
  appendU32Leb(subOp, out);
}

inline void emitI32Const(int32_t value, std::vector<uint8_t> &out) {
  out.push_back(WasmOpI32Const);
  appendS32Leb(value, out);
}

inline void emitI64Const(int64_t value, std::vector<uint8_t> &out) {
  out.push_back(WasmOpI64Const);
  appendS64Leb(value, out);
}

inline void emitV128ConstBytes(const uint8_t bytes[16], std::vector<uint8_t> &out) {
  emitSimdOp(SimdV128Const, out);
  out.insert(out.end(), bytes, bytes + 16);
}

inline void emitV128SplatU32(uint32_t value, std::vector<uint8_t> &out) {
  uint8_t bytes[16];
  for (size_t i = 0; i < 4; ++i) {
    std::memcpy(bytes + i * 4, &value, 4);
  }
  emitV128ConstBytes(bytes, out);
}

inline void emitV128SplatU16(uint16_t value, std::vector<uint8_t> &out) {
  uint8_t bytes[16];
  for (size_t i = 0; i < 8; ++i) {
    std::memcpy(bytes + i * 2, &value, 2);
  }
  emitV128ConstBytes(bytes, out);
}

inline void emitLocalGet(uint32_t idx, std::vector<uint8_t> &out) {
  out.push_back(WasmOpLocalGet);
  appendU32Leb(idx, out);
}

inline void emitLocalSet(uint32_t idx, std::vector<uint8_t> &out) {
  out.push_back(WasmOpLocalSet);
  appendU32Leb(idx, out);
}

inline void emitCall(uint32_t fnIdx, std::vector<uint8_t> &out) {
  out.push_back(WasmOpCall);
  appendU32Leb(fnIdx, out);
}

inline void emitCanonicalizeF32x4(uint32_t tmpVec, std::vector<uint8_t> &out) {
  // stack: [vec]
  // bitselect(vec, canonNaN, f32x4.eq(vec, vec))
  emitLocalSet(tmpVec, out);
  emitLocalGet(tmpVec, out);
  emitV128SplatU32(SimdCanonicalF32NaNBits, out);
  emitLocalGet(tmpVec, out);
  emitLocalGet(tmpVec, out);
  emitSimdOp(SimdF32x4Eq, out);
  emitSimdOp(SimdV128Bitselect, out);
}

inline void emitF32x4MinMax(bool isMax,
                     uint32_t aVec,
                     uint32_t bVec,
                     uint32_t resVec,
                     std::vector<uint8_t> &out) {
  // Exact IrSimdSemantics.h parity:
  // if isnan(a) || isnan(b) -> 0x7FC00000u
  // else if a == 0 && b == 0 -> (isMax ? (a & b) : (a | b))
  // else hardware f32x4.min / f32x4.max
  emitLocalGet(aVec, out);
  emitLocalGet(bVec, out);
  emitSimdOp(isMax ? SimdF32x4Max : SimdF32x4Min, out);
  emitLocalSet(resVec, out);

  // eqZero = (a == 0) & (b == 0)
  emitLocalGet(aVec, out);
  emitLocalGet(bVec, out);
  emitSimdOp(isMax ? SimdV128And : SimdV128Or, out);
  emitLocalGet(resVec, out);
  emitLocalGet(aVec, out);
  emitV128SplatU32(0u, out);
  emitSimdOp(SimdF32x4Eq, out);
  emitLocalGet(bVec, out);
  emitV128SplatU32(0u, out);
  emitSimdOp(SimdF32x4Eq, out);
  emitSimdOp(SimdV128And, out);
  emitSimdOp(SimdV128Bitselect, out);
  emitLocalSet(resVec, out);

  // bothOrdered = (a == a) & (b == b)
  emitLocalGet(resVec, out);
  emitV128SplatU32(SimdCanonicalF32NaNBits, out);
  emitLocalGet(aVec, out);
  emitLocalGet(aVec, out);
  emitSimdOp(SimdF32x4Eq, out);
  emitLocalGet(bVec, out);
  emitLocalGet(bVec, out);
  emitSimdOp(SimdF32x4Eq, out);
  emitSimdOp(SimdV128And, out);
  emitSimdOp(SimdV128Bitselect, out);
}

inline void emitU8x16Mul(uint32_t aVec, uint32_t bVec, std::vector<uint8_t> &out) {
  // Even bytes: (a & 0x00FF) * (b & 0x00FF) in i16x8, masked back to 0x00FF
  // Odd bytes:  ((a >> 8) * (b >> 8)) << 8
  emitLocalGet(aVec, out);
  emitV128SplatU16(0x00FFu, out);
  emitSimdOp(SimdV128And, out);
  emitLocalGet(bVec, out);
  emitV128SplatU16(0x00FFu, out);
  emitSimdOp(SimdV128And, out);
  emitSimdOp(SimdI16x8Mul, out);
  emitV128SplatU16(0x00FFu, out);
  emitSimdOp(SimdV128And, out);

  emitLocalGet(aVec, out);
  emitI32Const(8, out);
  emitSimdOp(SimdI16x8ShrU, out);
  emitLocalGet(bVec, out);
  emitI32Const(8, out);
  emitSimdOp(SimdI16x8ShrU, out);
  emitSimdOp(SimdI16x8Mul, out);
  emitI32Const(8, out);
  emitSimdOp(SimdI16x8Shl, out);

  emitSimdOp(SimdV128Or, out);
}

inline void emitFault(uint32_t procExitFn, bool browserProfile, std::vector<uint8_t> &out) {
  if (browserProfile) {
    out.push_back(WasmOpUnreachable);
  } else {
    emitI32Const(3, out);
    emitCall(procExitFn, out);
    out.push_back(WasmOpUnreachable);
  }
}

inline void encodeLocalDecls(const std::vector<uint8_t> &locals, std::vector<uint8_t> &out) {
  std::vector<std::pair<uint32_t, uint8_t>> runs;
  for (const uint8_t t : locals) {
    if (!runs.empty() && runs.back().second == t) {
      ++runs.back().first;
    } else {
      runs.emplace_back(1u, t);
    }
  }
  appendU32Leb(static_cast<uint32_t>(runs.size()), out);
  for (const auto &[count, type] : runs) {
    appendU32Leb(count, out);
    out.push_back(type);
  }
}


bool emitSimdSsaFunctionBody(const SsaFunction &fn,
                             uint32_t fma32Fn,
                             uint32_t allocBytesFn,
                             uint32_t checkAddrFn,
                             uint32_t printI64Fn,
                             uint32_t procExitFn,
                             bool browserProfile,
                             WasmCodeBody &body,
                             std::string &error);

} // namespace primec::wasm_simd_detail
