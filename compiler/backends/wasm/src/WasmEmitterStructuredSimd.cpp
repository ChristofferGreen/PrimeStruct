#include "WasmEmitterStructuredSimd.h"

#include "WasmEmitterSimdInternal.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace primec {

using namespace wasm_simd_detail;

namespace {

uint8_t simdLaneScalarWasmType(SimdLaneType laneType) {
  return laneType == SimdLaneType::F32x4 ? WasmTypeF32 : WasmTypeI32;
}

void emitSimdFault(const WasmRuntimeContext &runtime, std::vector<uint8_t> &out) {
  if (runtime.hasMemoryFault && runtime.hasTrap) {
    emitI32Const(3, out);
    emitCall(runtime.procExitImportIndex, out);
  }
  out.push_back(WasmOpUnreachable);
}

void emitCheckSimdByteSpan(uint32_t addrLocal,
                           uint32_t ptrLocal,
                           uint8_t alignExp,
                           const WasmRuntimeContext &runtime,
                           std::vector<uint8_t> &out) {
  // 1. NullPointer check: addr == 0 -> fault
  emitLocalGet(addrLocal, out);
  out.push_back(WasmOpI64Eqz);
  out.push_back(WasmOpIf);
  out.push_back(0x40);
  emitSimdFault(runtime, out);
  out.push_back(WasmOpEnd);

  // 2. Misaligned check: (addr & ((1 << alignExp) - 1)) != 0 -> fault
  const uint64_t alignMask = (uint64_t{1} << alignExp) - 1;
  if (alignMask != 0) {
    emitLocalGet(addrLocal, out);
    emitI64Const(static_cast<int64_t>(alignMask), out);
    out.push_back(WasmOpI64And);
    out.push_back(WasmOpI64Eqz);
    out.push_back(WasmOpI32Eqz);
    out.push_back(WasmOpIf);
    out.push_back(0x40);
    emitSimdFault(runtime, out);
    out.push_back(WasmOpEnd);
  }

  // 3. Byte-region bounds check (including partial overhang < 16 bytes) via WasmByteHelper::Span
  emitLocalGet(addrLocal, out);
  emitI64Const(static_cast<int64_t>(Simd128ByteSize), out);
  emitCall(runtime.byteFunction[static_cast<size_t>(WasmByteHelper::Span)], out);
  out.push_back(WasmOpLocalTee);
  appendU32Leb(ptrLocal, out);
  out.push_back(WasmOpI32Eqz);
  out.push_back(WasmOpIf);
  out.push_back(0x40);
  emitSimdFault(runtime, out);
  out.push_back(WasmOpEnd);
}

void emitSimdFmaTernary(SimdTernaryOp op,
                        uint32_t aVec,
                        uint32_t bVec,
                        uint32_t cVec,
                        uint32_t resVec,
                        uint32_t tmpF32A,
                        uint32_t tmpF32B,
                        uint32_t tmpF32C,
                        uint32_t fma32Fn,
                        std::vector<uint8_t> &out) {
  for (uint8_t lane = 0; lane < 4; ++lane) {
    emitLocalGet(aVec, out);
    emitSimdOp(SimdF32x4ExtractLane, out);
    out.push_back(lane);
    if (op == SimdTernaryOp::Fnma) {
      out.push_back(WasmOpF32Neg);
    }
    emitLocalSet(tmpF32A, out);
    emitLocalGet(bVec, out);
    emitSimdOp(SimdF32x4ExtractLane, out);
    out.push_back(lane);
    emitLocalSet(tmpF32B, out);
    emitLocalGet(cVec, out);
    emitSimdOp(SimdF32x4ExtractLane, out);
    out.push_back(lane);
    emitLocalSet(tmpF32C, out);

    emitLocalGet(resVec, out);
    emitLocalGet(tmpF32A, out);
    emitLocalGet(tmpF32B, out);
    emitLocalGet(tmpF32C, out);
    emitCall(fma32Fn, out);
    emitSimdOp(SimdF32x4ReplaceLane, out);
    out.push_back(lane);
    emitLocalSet(resVec, out);
  }
  emitLocalGet(resVec, out);
  emitCanonicalizeF32x4(aVec, out);
}

} // namespace

bool isWasmSimdOpcode(IrOpcode op) {
  return isSimdOpcode(op);
}

bool getStructuredSimdWantedTypes(const SsaInstruction &inst,
                                  std::vector<uint8_t> &wanted,
                                  uint8_t &result,
                                  std::string &error) {
  wanted.clear();
  result = WasmTypeUnknown;
  switch (inst.op) {
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType{};
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      error = "wasm emitter: invalid SimdSplat immediate";
      return false;
    }
    wanted = {simdLaneScalarWasmType(laneType)};
    result = WasmTypeV128;
    return true;
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdExtractLane immediate";
      return false;
    }
    wanted = {WasmTypeV128};
    result = simdLaneScalarWasmType(decoded.laneType);
    return true;
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdReplaceLane immediate";
      return false;
    }
    wanted = {WasmTypeV128, simdLaneScalarWasmType(decoded.laneType)};
    result = WasmTypeV128;
    return true;
  }
  case IrOpcode::SimdLoad:
    wanted = {WasmTypeI64};
    result = WasmTypeV128;
    return true;
  case IrOpcode::SimdStore:
    wanted = {WasmTypeI64, WasmTypeV128};
    result = WasmTypeUnknown;
    return true;
  case IrOpcode::SimdUnary:
  case IrOpcode::SimdShuffle:
    wanted = {WasmTypeV128};
    result = WasmTypeV128;
    return true;
  case IrOpcode::SimdBinary:
  case IrOpcode::SimdCmp:
    wanted = {WasmTypeV128, WasmTypeV128};
    result = WasmTypeV128;
    return true;
  case IrOpcode::SimdTernary:
  case IrOpcode::SimdSelect:
    wanted = {WasmTypeV128, WasmTypeV128, WasmTypeV128};
    result = WasmTypeV128;
    return true;
  default:
    error = "wasm emitter: unknown SIMD opcode";
    return false;
  }
}

bool emitStructuredSimdOp(const SsaInstruction &inst,
                            const WasmRuntimeContext &runtime,
                            const std::string &functionName,
                            const std::function<uint32_t(uint8_t)> &acquireScratch,
                            const std::function<void()> &resetPeephole,
                            std::vector<uint8_t> &out,
                            std::string &error) {
  resetPeephole();
  switch (inst.op) {
  case IrOpcode::SimdSplat: {
    SimdLaneType laneType{};
    if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
      error = "wasm emitter: invalid SimdSplat immediate in " + functionName;
      return false;
    }
    switch (laneType) {
    case SimdLaneType::F32x4:
      emitSimdOp(SimdF32x4Splat, out);
      break;
    case SimdLaneType::I32x4:
      emitSimdOp(SimdI32x4Splat, out);
      break;
    case SimdLaneType::I16x8:
      emitSimdOp(SimdI16x8Splat, out);
      break;
    case SimdLaneType::U8x16:
      emitSimdOp(SimdI8x16Splat, out);
      break;
    }
    return true;
  }
  case IrOpcode::SimdExtractLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdExtractLane immediate in " + functionName;
      return false;
    }
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
      emitSimdOp(SimdF32x4ExtractLane, out);
      break;
    case SimdLaneType::I32x4:
      emitSimdOp(SimdI32x4ExtractLane, out);
      break;
    case SimdLaneType::I16x8:
      emitSimdOp(SimdI16x8ExtractLaneS, out);
      break;
    case SimdLaneType::U8x16:
      emitSimdOp(SimdI8x16ExtractLaneU, out);
      break;
    }
    out.push_back(decoded.laneIndex);
    return true;
  }
  case IrOpcode::SimdReplaceLane: {
    SimdLaneImm decoded{};
    if (!unpackSimdLaneImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdReplaceLane immediate in " + functionName;
      return false;
    }
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
      emitSimdOp(SimdF32x4ReplaceLane, out);
      break;
    case SimdLaneType::I32x4:
      emitSimdOp(SimdI32x4ReplaceLane, out);
      break;
    case SimdLaneType::I16x8:
      emitSimdOp(SimdI16x8ReplaceLane, out);
      break;
    case SimdLaneType::U8x16:
      emitSimdOp(SimdI8x16ReplaceLane, out);
      break;
    }
    out.push_back(decoded.laneIndex);
    return true;
  }
  case IrOpcode::SimdLoad: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdLoad immediate in " + functionName;
      return false;
    }
    if (!runtime.hasBytes) {
      error = "wasm emitter: SimdLoad requires byte heap in " + functionName;
      return false;
    }
    const uint32_t addrLocal = acquireScratch(WasmTypeI64);
    const uint32_t ptrLocal = acquireScratch(WasmTypeI32);
    emitLocalSet(addrLocal, out);
    emitCheckSimdByteSpan(addrLocal, ptrLocal, decoded.alignExp, runtime, out);
    emitLocalGet(ptrLocal, out);
    emitSimdOp(SimdV128Load, out);
    appendU32Leb(0, out);
    appendU32Leb(0, out);
    return true;
  }
  case IrOpcode::SimdStore: {
    SimdMemoryImm decoded{};
    if (!unpackSimdMemoryImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdStore immediate in " + functionName;
      return false;
    }
    if (!runtime.hasBytes) {
      error = "wasm emitter: SimdStore requires byte heap in " + functionName;
      return false;
    }
    const uint32_t valLocal = acquireScratch(WasmTypeV128);
    const uint32_t addrLocal = acquireScratch(WasmTypeI64);
    const uint32_t ptrLocal = acquireScratch(WasmTypeI32);
    emitLocalSet(valLocal, out);
    emitLocalSet(addrLocal, out);
    emitCheckSimdByteSpan(addrLocal, ptrLocal, decoded.alignExp, runtime, out);
    emitLocalGet(ptrLocal, out);
    emitLocalGet(valLocal, out);
    emitSimdOp(SimdV128Store, out);
    appendU32Leb(0, out);
    appendU32Leb(0, out);
    return true;
  }
  case IrOpcode::SimdUnary: {
    SimdOpImm<SimdUnaryOp> decoded{};
    if (!unpackSimdUnaryImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdUnary immediate in " + functionName;
      return false;
    }
    if (decoded.op == SimdUnaryOp::Not) {
      emitSimdOp(SimdV128Not, out);
      return true;
    }
    const uint32_t tmpV = acquireScratch(WasmTypeV128);
    if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdUnaryOp::Neg:
        emitSimdOp(SimdF32x4Neg, out);
        break;
      case SimdUnaryOp::Abs:
        emitSimdOp(SimdF32x4Abs, out);
        break;
      case SimdUnaryOp::Sqrt:
        emitSimdOp(SimdF32x4Sqrt, out);
        emitCanonicalizeF32x4(tmpV, out);
        break;
      case SimdUnaryOp::Floor:
        emitSimdOp(SimdF32x4Floor, out);
        emitCanonicalizeF32x4(tmpV, out);
        break;
      case SimdUnaryOp::Ceil:
        emitSimdOp(SimdF32x4Ceil, out);
        emitCanonicalizeF32x4(tmpV, out);
        break;
      case SimdUnaryOp::Trunc:
        emitSimdOp(SimdF32x4Trunc, out);
        emitCanonicalizeF32x4(tmpV, out);
        break;
      case SimdUnaryOp::Nearest:
        emitSimdOp(SimdF32x4Nearest, out);
        emitCanonicalizeF32x4(tmpV, out);
        break;
      default:
        error = "wasm emitter: invalid f32x4 SimdUnary op in " + functionName;
        return false;
      }
      return true;
    }
    if (decoded.laneType == SimdLaneType::U8x16) {
      if (decoded.op == SimdUnaryOp::Neg) {
        emitSimdOp(SimdI8x16Neg, out);
      }
      // Abs on u8x16 is identity
      return true;
    }
    const bool isI16 = decoded.laneType == SimdLaneType::I16x8;
    switch (decoded.op) {
    case SimdUnaryOp::Neg:
      emitSimdOp(isI16 ? SimdI16x8Neg : SimdI32x4Neg, out);
      break;
    case SimdUnaryOp::Abs:
      emitSimdOp(isI16 ? SimdI16x8Abs : SimdI32x4Abs, out);
      break;
    case SimdUnaryOp::SatNeg: {
      const uint32_t intMin = isI16 ? 0x8000u : 0x80000000u;
      const uint32_t intMax = isI16 ? 0x7FFFu : 0x7FFFFFFFu;
      emitLocalSet(tmpV, out);
      if (isI16) {
        emitV128SplatU16(static_cast<uint16_t>(intMax), out);
      } else {
        emitV128SplatU32(intMax, out);
      }
      emitLocalGet(tmpV, out);
      emitSimdOp(isI16 ? SimdI16x8Neg : SimdI32x4Neg, out);
      emitLocalGet(tmpV, out);
      if (isI16) {
        emitV128SplatU16(static_cast<uint16_t>(intMin), out);
      } else {
        emitV128SplatU32(intMin, out);
      }
      emitSimdOp(isI16 ? SimdI16x8Eq : SimdI32x4Eq, out);
      emitSimdOp(SimdV128Bitselect, out);
      break;
    }
    case SimdUnaryOp::SatAbs: {
      const uint32_t intMin = isI16 ? 0x8000u : 0x80000000u;
      const uint32_t intMax = isI16 ? 0x7FFFu : 0x7FFFFFFFu;
      emitLocalSet(tmpV, out);
      if (isI16) {
        emitV128SplatU16(static_cast<uint16_t>(intMax), out);
      } else {
        emitV128SplatU32(intMax, out);
      }
      emitLocalGet(tmpV, out);
      emitSimdOp(isI16 ? SimdI16x8Abs : SimdI32x4Abs, out);
      emitLocalGet(tmpV, out);
      if (isI16) {
        emitV128SplatU16(static_cast<uint16_t>(intMin), out);
      } else {
        emitV128SplatU32(intMin, out);
      }
      emitSimdOp(isI16 ? SimdI16x8Eq : SimdI32x4Eq, out);
      emitSimdOp(SimdV128Bitselect, out);
      break;
    }
    default:
      error = "wasm emitter: invalid int SimdUnary op in " + functionName;
      return false;
    }
    return true;
  }
  case IrOpcode::SimdBinary: {
    SimdOpImm<SimdBinaryOp> decoded{};
    if (!unpackSimdBinaryImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdBinary immediate in " + functionName;
      return false;
    }
    switch (decoded.op) {
    case SimdBinaryOp::And:
      emitSimdOp(SimdV128And, out);
      return true;
    case SimdBinaryOp::Or:
      emitSimdOp(SimdV128Or, out);
      return true;
    case SimdBinaryOp::Xor:
      emitSimdOp(SimdV128Xor, out);
      return true;
    case SimdBinaryOp::AndNot:
      emitSimdOp(SimdV128AndNot, out);
      return true;
    default:
      break;
    }
    const uint32_t tmpV1 = acquireScratch(WasmTypeV128);
    const uint32_t tmpV2 = acquireScratch(WasmTypeV128);
    const uint32_t tmpV3 = acquireScratch(WasmTypeV128);
    if (decoded.laneType == SimdLaneType::F32x4) {
      switch (decoded.op) {
      case SimdBinaryOp::Add:
        emitSimdOp(SimdF32x4Add, out);
        emitCanonicalizeF32x4(tmpV1, out);
        break;
      case SimdBinaryOp::Sub:
        emitSimdOp(SimdF32x4Sub, out);
        emitCanonicalizeF32x4(tmpV1, out);
        break;
      case SimdBinaryOp::Mul:
        emitSimdOp(SimdF32x4Mul, out);
        emitCanonicalizeF32x4(tmpV1, out);
        break;
      case SimdBinaryOp::Div:
        emitSimdOp(SimdF32x4Div, out);
        emitCanonicalizeF32x4(tmpV1, out);
        break;
      case SimdBinaryOp::Min:
      case SimdBinaryOp::Max:
        emitLocalSet(tmpV2, out);
        emitLocalSet(tmpV1, out);
        emitF32x4MinMax(decoded.op == SimdBinaryOp::Max, tmpV1, tmpV2, tmpV3, out);
        break;
      default:
        error = "wasm emitter: invalid f32x4 SimdBinary op in " + functionName;
        return false;
      }
      return true;
    }
    if (decoded.op == SimdBinaryOp::Shl || decoded.op == SimdBinaryOp::ShrS ||
        decoded.op == SimdBinaryOp::ShrU) {
      emitLocalSet(tmpV2, out); // shift counts
      emitLocalSet(tmpV1, out); // values
      const uint32_t laneCount = simdLaneCount(decoded.laneType);
      const uint32_t mask = simdLaneBitWidth(decoded.laneType) - 1;
      const uint32_t tmpI32 = acquireScratch(WasmTypeI32);
      for (uint32_t lane = 0; lane < laneCount; ++lane) {
        emitLocalGet(tmpV3, out);
        emitLocalGet(tmpV1, out);
        if (decoded.laneType == SimdLaneType::I32x4) {
          emitSimdOp(SimdI32x4ExtractLane, out);
          out.push_back(static_cast<uint8_t>(lane));
          emitLocalGet(tmpV2, out);
          emitSimdOp(SimdI32x4ExtractLane, out);
          out.push_back(static_cast<uint8_t>(lane));
          emitI32Const(static_cast<int32_t>(mask), out);
          out.push_back(WasmOpI32And);
          out.push_back(decoded.op == SimdBinaryOp::Shl
                            ? WasmOpI32Shl
                            : (decoded.op == SimdBinaryOp::ShrS ? WasmOpI32ShrS : WasmOpI32ShrU));
          emitSimdOp(SimdI32x4ReplaceLane, out);
        } else if (decoded.laneType == SimdLaneType::I16x8) {
          emitSimdOp(SimdI16x8ExtractLaneS, out);
          out.push_back(static_cast<uint8_t>(lane));
          if (decoded.op == SimdBinaryOp::ShrU) {
            emitI32Const(0xFFFF, out);
            out.push_back(WasmOpI32And);
          }
          emitLocalSet(tmpI32, out);
          emitLocalGet(tmpI32, out);
          emitLocalGet(tmpV2, out);
          emitSimdOp(SimdI16x8ExtractLaneS, out);
          out.push_back(static_cast<uint8_t>(lane));
          emitI32Const(static_cast<int32_t>(mask), out);
          out.push_back(WasmOpI32And);
          out.push_back(decoded.op == SimdBinaryOp::Shl
                            ? WasmOpI32Shl
                            : (decoded.op == SimdBinaryOp::ShrS ? WasmOpI32ShrS : WasmOpI32ShrU));
          emitSimdOp(SimdI16x8ReplaceLane, out);
        } else {
          emitSimdOp(SimdI8x16ExtractLaneU, out);
          out.push_back(static_cast<uint8_t>(lane));
          emitLocalGet(tmpV2, out);
          emitSimdOp(SimdI8x16ExtractLaneU, out);
          out.push_back(static_cast<uint8_t>(lane));
          emitI32Const(static_cast<int32_t>(mask), out);
          out.push_back(WasmOpI32And);
          out.push_back(decoded.op == SimdBinaryOp::Shl ? WasmOpI32Shl : WasmOpI32ShrU);
          emitSimdOp(SimdI8x16ReplaceLane, out);
        }
        out.push_back(static_cast<uint8_t>(lane));
        emitLocalSet(tmpV3, out);
      }
      emitLocalGet(tmpV3, out);
      return true;
    }
    if (decoded.laneType == SimdLaneType::I32x4) {
      switch (decoded.op) {
      case SimdBinaryOp::Add:
        emitSimdOp(SimdI32x4Add, out);
        break;
      case SimdBinaryOp::Sub:
        emitSimdOp(SimdI32x4Sub, out);
        break;
      case SimdBinaryOp::Mul:
        emitSimdOp(SimdI32x4Mul, out);
        break;
      case SimdBinaryOp::Min:
        emitSimdOp(SimdI32x4MinS, out);
        break;
      case SimdBinaryOp::Max:
        emitSimdOp(SimdI32x4MaxS, out);
        break;
      case SimdBinaryOp::SatAdd:
      case SimdBinaryOp::SatSub: {
        emitLocalSet(tmpV2, out);
        emitLocalSet(tmpV1, out);
        const uint32_t tmpA = acquireScratch(WasmTypeI64);
        const uint32_t tmpB = acquireScratch(WasmTypeI64);
        for (uint8_t lane = 0; lane < 4; ++lane) {
          emitLocalGet(tmpV3, out);
          emitLocalGet(tmpV1, out);
          emitSimdOp(SimdI32x4ExtractLane, out);
          out.push_back(lane);
          out.push_back(WasmOpI64ExtendI32S);
          emitLocalGet(tmpV2, out);
          emitSimdOp(SimdI32x4ExtractLane, out);
          out.push_back(lane);
          out.push_back(WasmOpI64ExtendI32S);
          out.push_back(decoded.op == SimdBinaryOp::SatAdd ? WasmOpI64Add : WasmOpI64Sub);
          emitLocalSet(tmpA, out);
          emitLocalGet(tmpA, out);
          emitI64Const(INT32_MAX, out);
          out.push_back(WasmOpI64GtS);
          emitI32Const(INT32_MAX, out);
          emitLocalGet(tmpA, out);
          emitI64Const(INT32_MIN, out);
          out.push_back(WasmOpI64LtS);
          emitI32Const(INT32_MIN, out);
          emitLocalGet(tmpA, out);
          out.push_back(WasmOpI32WrapI64);
          out.push_back(WasmOpSelect);
          out.push_back(WasmOpSelect);
          emitSimdOp(SimdI32x4ReplaceLane, out);
          out.push_back(lane);
          emitLocalSet(tmpV3, out);
        }
        (void)tmpB;
        emitLocalGet(tmpV3, out);
        break;
      }
      default:
        error = "wasm emitter: invalid i32x4 SimdBinary op in " + functionName;
        return false;
      }
      return true;
    }
    if (decoded.laneType == SimdLaneType::I16x8) {
      switch (decoded.op) {
      case SimdBinaryOp::Add:
        emitSimdOp(SimdI16x8Add, out);
        break;
      case SimdBinaryOp::Sub:
        emitSimdOp(SimdI16x8Sub, out);
        break;
      case SimdBinaryOp::Mul:
        emitSimdOp(SimdI16x8Mul, out);
        break;
      case SimdBinaryOp::Min:
        emitSimdOp(SimdI16x8MinS, out);
        break;
      case SimdBinaryOp::Max:
        emitSimdOp(SimdI16x8MaxS, out);
        break;
      case SimdBinaryOp::SatAdd:
        emitSimdOp(SimdI16x8AddSatS, out);
        break;
      case SimdBinaryOp::SatSub:
        emitSimdOp(SimdI16x8SubSatS, out);
        break;
      default:
        error = "wasm emitter: invalid i16x8 SimdBinary op in " + functionName;
        return false;
      }
      return true;
    }
    // u8x16
    switch (decoded.op) {
    case SimdBinaryOp::Add:
      emitSimdOp(SimdI8x16Add, out);
      break;
    case SimdBinaryOp::Sub:
      emitSimdOp(SimdI8x16Sub, out);
      break;
    case SimdBinaryOp::Mul:
      emitLocalSet(tmpV2, out);
      emitLocalSet(tmpV1, out);
      emitU8x16Mul(tmpV1, tmpV2, out);
      break;
    case SimdBinaryOp::Min:
      emitSimdOp(SimdI8x16MinU, out);
      break;
    case SimdBinaryOp::Max:
      emitSimdOp(SimdI8x16MaxU, out);
      break;
    case SimdBinaryOp::SatAdd:
      emitSimdOp(SimdI8x16AddSatU, out);
      break;
    case SimdBinaryOp::SatSub:
      emitSimdOp(SimdI8x16SubSatU, out);
      break;
    default:
      error = "wasm emitter: invalid u8x16 SimdBinary op in " + functionName;
      return false;
    }
    return true;
  }
  case IrOpcode::SimdTernary: {
    SimdOpImm<SimdTernaryOp> decoded{};
    if (!unpackSimdTernaryImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdTernary immediate in " + functionName;
      return false;
    }
    if (!runtime.hasFma32 || runtime.fma32Function == UINT32_MAX) {
      error = "wasm emitter: SimdTernary requires fma32 helper in " + functionName;
      return false;
    }
    const uint32_t cVec = acquireScratch(WasmTypeV128);
    const uint32_t bVec = acquireScratch(WasmTypeV128);
    const uint32_t aVec = acquireScratch(WasmTypeV128);
    const uint32_t resVec = acquireScratch(WasmTypeV128);
    const uint32_t tmpF32A = acquireScratch(WasmTypeF32);
    const uint32_t tmpF32B = acquireScratch(WasmTypeF32);
    const uint32_t tmpF32C = acquireScratch(WasmTypeF32);
    emitLocalSet(cVec, out);
    emitLocalSet(bVec, out);
    emitLocalSet(aVec, out);
    emitSimdFmaTernary(
        decoded.op, aVec, bVec, cVec, resVec, tmpF32A, tmpF32B, tmpF32C, runtime.fma32Function, out);
    return true;
  }
  case IrOpcode::SimdCmp: {
    SimdOpImm<SimdCmpOp> decoded{};
    if (!unpackSimdCmpImm(inst.imm, decoded)) {
      error = "wasm emitter: invalid SimdCmp immediate in " + functionName;
      return false;
    }
    uint32_t subOp = SimdF32x4Eq;
    switch (decoded.laneType) {
    case SimdLaneType::F32x4:
      switch (decoded.op) {
      case SimdCmpOp::Eq: subOp = SimdF32x4Eq; break;
      case SimdCmpOp::Ne: subOp = SimdF32x4Ne; break;
      case SimdCmpOp::Lt: subOp = SimdF32x4Lt; break;
      case SimdCmpOp::Le: subOp = SimdF32x4Le; break;
      case SimdCmpOp::Gt: subOp = SimdF32x4Gt; break;
      case SimdCmpOp::Ge: subOp = SimdF32x4Ge; break;
      }
      break;
    case SimdLaneType::I32x4:
      switch (decoded.op) {
      case SimdCmpOp::Eq: subOp = SimdI32x4Eq; break;
      case SimdCmpOp::Ne: subOp = SimdI32x4Ne; break;
      case SimdCmpOp::Lt: subOp = SimdI32x4LtS; break;
      case SimdCmpOp::Le: subOp = SimdI32x4LeS; break;
      case SimdCmpOp::Gt: subOp = SimdI32x4GtS; break;
      case SimdCmpOp::Ge: subOp = SimdI32x4GeS; break;
      }
      break;
    case SimdLaneType::I16x8:
      switch (decoded.op) {
      case SimdCmpOp::Eq: subOp = SimdI16x8Eq; break;
      case SimdCmpOp::Ne: subOp = SimdI16x8Ne; break;
      case SimdCmpOp::Lt: subOp = SimdI16x8LtS; break;
      case SimdCmpOp::Le: subOp = SimdI16x8LeS; break;
      case SimdCmpOp::Gt: subOp = SimdI16x8GtS; break;
      case SimdCmpOp::Ge: subOp = SimdI16x8GeS; break;
      }
      break;
    case SimdLaneType::U8x16:
      switch (decoded.op) {
      case SimdCmpOp::Eq: subOp = SimdI8x16Eq; break;
      case SimdCmpOp::Ne: subOp = SimdI8x16Ne; break;
      case SimdCmpOp::Lt: subOp = SimdI8x16LtU; break;
      case SimdCmpOp::Le: subOp = SimdI8x16LeU; break;
      case SimdCmpOp::Gt: subOp = SimdI8x16GtU; break;
      case SimdCmpOp::Ge: subOp = SimdI8x16GeU; break;
      }
      break;
    }
    emitSimdOp(subOp, out);
    return true;
  }
  case IrOpcode::SimdShuffle: {
    const auto indices = unpackSimdShuffleImm(inst.imm);
    emitV128ConstBytes(indices.data(), out);
    emitSimdOp(SimdI8x16Swizzle, out);
    return true;
  }
  case IrOpcode::SimdSelect:
    // stack: [a, b, mask] -> v128.bitselect(a, b, mask)
    emitSimdOp(SimdV128Bitselect, out);
    return true;
  default:
    error = "wasm emitter: unsupported SIMD opcode in " + functionName;
    return false;
  }
}

} // namespace primec
