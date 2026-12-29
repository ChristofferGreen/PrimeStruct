#include "WasmEmitterSimdInternal.h"

#include <algorithm>
#include <limits>

namespace primec::wasm_simd_detail {

bool emitSimdSsaFunctionBody(const SsaFunction &fn,
                             uint32_t fma32Fn,
                             uint32_t allocBytesFn,
                             uint32_t checkAddrFn,
                             uint32_t printI64Fn,
                             uint32_t procExitFn,
                             bool browserProfile,
                             WasmCodeBody &body,
                             std::string &error) {
  const size_t numParams = fn.parameterTypes.size();
  std::vector<uint8_t> locals;
  std::vector<uint32_t> valLocal(fn.values.size(), UINT32_MAX);

  // Entry parameters map directly to wasm locals 0..numParams-1.
  if (!fn.blocks.empty()) {
    for (size_t i = 0; i < fn.blocks[0].params.size() && i < numParams; ++i) {
      valLocal[fn.blocks[0].params[i]] = static_cast<uint32_t>(i);
    }
  }
  for (size_t v = 0; v < fn.values.size(); ++v) {
    if (valLocal[v] != UINT32_MAX) {
      continue;
    }
    const uint8_t wt = ssaTypeToWasmType(fn.values[v].type);
    valLocal[v] = static_cast<uint32_t>(numParams + locals.size());
    locals.push_back(wt);
  }
  // Scratch locals
  const uint32_t tmpV1 = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeV128);
  const uint32_t tmpV2 = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeV128);
  const uint32_t tmpV3 = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeV128);
  const uint32_t tmpI32 = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeI32);
  const uint32_t tmpI64 = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeI64);
  const uint32_t tmpF32A = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeF32);
  const uint32_t tmpF32B = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeF32);
  const uint32_t tmpF32C = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeF32);
  const uint32_t blockLocal = static_cast<uint32_t>(numParams + locals.size());
  locals.push_back(WasmTypeI32);

  encodeLocalDecls(locals, body.localDecls);
  auto &o = body.instructions;

  const auto valType = [&](SsaValueId id) -> SsaType {
    return id < fn.values.size() ? fn.values[id].type : SsaType::Void;
  };
  const auto emitOperand = [&](SsaValueId id) { emitLocalGet(valLocal[id], o); };

  const auto emitAssign = [&](SsaValueId dst, SsaType fromType) {
    if (dst == SsaNoValue || dst >= valLocal.size()) {
      o.push_back(WasmOpDrop);
      return;
    }
    const uint8_t dstWt = ssaTypeToWasmType(valType(dst));
    const uint8_t srcWt = ssaTypeToWasmType(fromType);
    if (srcWt != dstWt) {
      if (srcWt == WasmTypeF32 && dstWt == WasmTypeI32) {
        o.push_back(WasmOpI32ReinterpretF32);
      } else if (srcWt == WasmTypeI32 && dstWt == WasmTypeF32) {
        o.push_back(WasmOpF32ReinterpretI32);
      } else if (srcWt == WasmTypeI64 && dstWt == WasmTypeI32) {
        o.push_back(WasmOpI32WrapI64);
      } else if (srcWt == WasmTypeI32 && dstWt == WasmTypeI64) {
        o.push_back(WasmOpI64ExtendI32S);
      } else if (srcWt == WasmTypeF64 && dstWt == WasmTypeI64) {
        o.push_back(WasmOpI64ReinterpretF64);
      } else if (srcWt == WasmTypeI64 && dstWt == WasmTypeF64) {
        o.push_back(WasmOpF64ReinterpretI64);
      }
    }
    emitLocalSet(valLocal[dst], o);
  };

  const auto emitBlockInsts = [&](const SsaBlock &block) -> bool {
    for (const SsaInstruction &inst : block.instructions) {
      if (inst.kind == SsaInstructionKind::Cast) {
        if (inst.operands.size() != 1 || inst.result == SsaNoValue) {
          error = "wasm simd: invalid Cast instruction in " + fn.name;
          return false;
        }
        emitOperand(inst.operands[0]);
        emitAssign(inst.result, valType(inst.operands[0]));
        continue;
      }
      if (inst.kind != SsaInstructionKind::Op) {
        continue;
      }
      switch (inst.op) {
      case IrOpcode::PushI32:
        emitI32Const(static_cast<int32_t>(inst.imm), o);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::PushI64:
        emitI64Const(static_cast<int64_t>(inst.imm), o);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::PushF32:
        o.push_back(WasmOpF32Const);
        appendFixedU32Le(static_cast<uint32_t>(inst.imm), o);
        emitAssign(inst.result, SsaType::F32);
        break;
      case IrOpcode::SextI32:
        emitOperand(inst.operands[0]);
        emitAssign(inst.result, valType(inst.operands[0]));
        break;
      case IrOpcode::ZextU8:
        emitOperand(inst.operands[0]);
        emitI32Const(0xFF, o);
        o.push_back(WasmOpI32And);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::AddI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32Add);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::SubI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32Sub);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::MulI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32Mul);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::AddI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64Add);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::SubI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64Sub);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::MulI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64Mul);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::AndI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32And);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::OrI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32Or);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::XorI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32Xor);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::ShlI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32Shl);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::ShrI32:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI32ShrS);
        emitAssign(inst.result, SsaType::I32);
        break;
      case IrOpcode::AndI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64And);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::OrI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64Or);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::XorI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64Xor);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::ShlI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64Shl);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::ShrI64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64ShrS);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::ShrU64:
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        o.push_back(WasmOpI64ShrU);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::HeapAllocBytes:
        emitOperand(inst.operands[0]);
        if (ssaTypeToWasmType(valType(inst.operands[0])) == WasmTypeI32) {
          o.push_back(WasmOpI64ExtendI32U);
        }
        emitCall(allocBytesFn, o);
        emitAssign(inst.result, SsaType::I64);
        break;
      case IrOpcode::HeapFree:
        break;
      case IrOpcode::PrintI32:
      case IrOpcode::PrintI64:
      case IrOpcode::PrintU64: {
        if (!browserProfile && printI64Fn != UINT32_MAX) {
          emitOperand(inst.operands[0]);
          if (ssaTypeToWasmType(valType(inst.operands[0])) == WasmTypeI32) {
            o.push_back(WasmOpI64ExtendI32S);
          }
          emitI32Const((inst.imm & 1u) != 0 ? 1 : 0, o);
          emitCall(printI64Fn, o);
        }
        break;
      }
      case IrOpcode::Trap:
        emitFault(procExitFn, browserProfile, o);
        break;
      case IrOpcode::SimdSplat: {
        SimdLaneType laneType{};
        if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
          error = "wasm simd: invalid SimdSplat immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        switch (laneType) {
        case SimdLaneType::F32x4:
          emitSimdOp(SimdF32x4Splat, o);
          break;
        case SimdLaneType::I32x4:
          emitSimdOp(SimdI32x4Splat, o);
          break;
        case SimdLaneType::I16x8:
          emitSimdOp(SimdI16x8Splat, o);
          break;
        case SimdLaneType::U8x16:
          emitSimdOp(SimdI8x16Splat, o);
          break;
        }
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdExtractLane: {
        SimdLaneImm decoded{};
        if (!unpackSimdLaneImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdExtractLane immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        switch (decoded.laneType) {
        case SimdLaneType::F32x4:
          emitSimdOp(SimdF32x4ExtractLane, o);
          o.push_back(decoded.laneIndex);
          emitAssign(inst.result, SsaType::F32);
          break;
        case SimdLaneType::I32x4:
          emitSimdOp(SimdI32x4ExtractLane, o);
          o.push_back(decoded.laneIndex);
          emitAssign(inst.result, SsaType::I32);
          break;
        case SimdLaneType::I16x8:
          emitSimdOp(SimdI16x8ExtractLaneS, o);
          o.push_back(decoded.laneIndex);
          emitAssign(inst.result, SsaType::I32);
          break;
        case SimdLaneType::U8x16:
          emitSimdOp(SimdI8x16ExtractLaneU, o);
          o.push_back(decoded.laneIndex);
          emitAssign(inst.result, SsaType::U8);
          break;
        }
        break;
      }
      case IrOpcode::SimdReplaceLane: {
        SimdLaneImm decoded{};
        if (!unpackSimdLaneImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdReplaceLane immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        switch (decoded.laneType) {
        case SimdLaneType::F32x4:
          emitSimdOp(SimdF32x4ReplaceLane, o);
          break;
        case SimdLaneType::I32x4:
          emitSimdOp(SimdI32x4ReplaceLane, o);
          break;
        case SimdLaneType::I16x8:
          emitSimdOp(SimdI16x8ReplaceLane, o);
          break;
        case SimdLaneType::U8x16:
          emitSimdOp(SimdI8x16ReplaceLane, o);
          break;
        }
        o.push_back(decoded.laneIndex);
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdLoad: {
        SimdMemoryImm decoded{};
        if (!unpackSimdMemoryImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdLoad immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        if (ssaTypeToWasmType(valType(inst.operands[0])) == WasmTypeI32) {
          o.push_back(WasmOpI64ExtendI32U);
        }
        emitI32Const(static_cast<int32_t>(decoded.alignExp), o);
        emitCall(checkAddrFn, o);
        emitSimdOp(SimdV128Load, o);
        appendU32Leb(0, o); // byte-safe alignment (we already checked alignment explicitly)
        appendU32Leb(0, o);
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdStore: {
        SimdMemoryImm decoded{};
        if (!unpackSimdMemoryImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdStore immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        if (ssaTypeToWasmType(valType(inst.operands[0])) == WasmTypeI32) {
          o.push_back(WasmOpI64ExtendI32U);
        }
        emitI32Const(static_cast<int32_t>(decoded.alignExp), o);
        emitCall(checkAddrFn, o);
        emitOperand(inst.operands[1]);
        emitSimdOp(SimdV128Store, o);
        appendU32Leb(0, o);
        appendU32Leb(0, o);
        break;
      }
      case IrOpcode::SimdUnary: {
        SimdOpImm<SimdUnaryOp> decoded{};
        if (!unpackSimdUnaryImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdUnary immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        if (decoded.op == SimdUnaryOp::Not) {
          emitSimdOp(SimdV128Not, o);
          emitLocalSet(valLocal[inst.result], o);
          break;
        }
        if (decoded.laneType == SimdLaneType::F32x4) {
          switch (decoded.op) {
          case SimdUnaryOp::Neg:
            emitSimdOp(SimdF32x4Neg, o);
            break;
          case SimdUnaryOp::Abs:
            emitSimdOp(SimdF32x4Abs, o);
            break;
          case SimdUnaryOp::Sqrt:
            emitSimdOp(SimdF32x4Sqrt, o);
            emitCanonicalizeF32x4(tmpV1, o);
            break;
          case SimdUnaryOp::Floor:
            emitSimdOp(SimdF32x4Floor, o);
            emitCanonicalizeF32x4(tmpV1, o);
            break;
          case SimdUnaryOp::Ceil:
            emitSimdOp(SimdF32x4Ceil, o);
            emitCanonicalizeF32x4(tmpV1, o);
            break;
          case SimdUnaryOp::Trunc:
            emitSimdOp(SimdF32x4Trunc, o);
            emitCanonicalizeF32x4(tmpV1, o);
            break;
          case SimdUnaryOp::Nearest:
            emitSimdOp(SimdF32x4Nearest, o);
            emitCanonicalizeF32x4(tmpV1, o);
            break;
          default:
            break;
          }
        } else if (decoded.laneType == SimdLaneType::I32x4) {
          switch (decoded.op) {
          case SimdUnaryOp::Neg:
            emitSimdOp(SimdI32x4Neg, o);
            break;
          case SimdUnaryOp::Abs:
            emitSimdOp(SimdI32x4Abs, o);
            break;
          case SimdUnaryOp::SatNeg:
            emitLocalSet(tmpV1, o);
            emitV128SplatU32(0x7FFFFFFFu, o);
            emitLocalGet(tmpV1, o);
            emitSimdOp(SimdI32x4Neg, o);
            emitLocalGet(tmpV1, o);
            emitV128SplatU32(0x80000000u, o);
            emitSimdOp(SimdI32x4Eq, o);
            emitSimdOp(SimdV128Bitselect, o);
            break;
          case SimdUnaryOp::SatAbs:
            emitLocalSet(tmpV1, o);
            emitV128SplatU32(0x7FFFFFFFu, o);
            emitLocalGet(tmpV1, o);
            emitSimdOp(SimdI32x4Abs, o);
            emitLocalGet(tmpV1, o);
            emitV128SplatU32(0x80000000u, o);
            emitSimdOp(SimdI32x4Eq, o);
            emitSimdOp(SimdV128Bitselect, o);
            break;
          default:
            break;
          }
        } else if (decoded.laneType == SimdLaneType::I16x8) {
          switch (decoded.op) {
          case SimdUnaryOp::Neg:
            emitSimdOp(SimdI16x8Neg, o);
            break;
          case SimdUnaryOp::Abs:
            emitSimdOp(SimdI16x8Abs, o);
            break;
          case SimdUnaryOp::SatNeg:
            emitLocalSet(tmpV1, o);
            emitV128SplatU16(0u, o);
            emitLocalGet(tmpV1, o);
            emitSimdOp(SimdI16x8SubSatS, o);
            break;
          case SimdUnaryOp::SatAbs:
            emitLocalSet(tmpV1, o);
            emitV128SplatU16(0x7FFFu, o);
            emitLocalGet(tmpV1, o);
            emitSimdOp(SimdI16x8Abs, o);
            emitLocalGet(tmpV1, o);
            emitV128SplatU16(0x8000u, o);
            emitSimdOp(SimdI16x8Eq, o);
            emitSimdOp(SimdV128Bitselect, o);
            break;
          default:
            break;
          }
        } else {
          // U8x16
          switch (decoded.op) {
          case SimdUnaryOp::Neg:
            emitSimdOp(SimdI8x16Neg, o);
            break;
          case SimdUnaryOp::Abs:
            break; // identity for u8
          default:
            break;
          }
        }
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdBinary: {
        SimdOpImm<SimdBinaryOp> decoded{};
        if (!unpackSimdBinaryImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdBinary immediate";
          return false;
        }
        if (decoded.op == SimdBinaryOp::And || decoded.op == SimdBinaryOp::Or ||
            decoded.op == SimdBinaryOp::Xor || decoded.op == SimdBinaryOp::AndNot) {
          emitOperand(inst.operands[0]);
          emitOperand(inst.operands[1]);
          const uint32_t opCode = decoded.op == SimdBinaryOp::And   ? SimdV128And
                                  : decoded.op == SimdBinaryOp::Or  ? SimdV128Or
                                  : decoded.op == SimdBinaryOp::Xor ? SimdV128Xor
                                                                    : SimdV128AndNot;
          emitSimdOp(opCode, o);
          emitLocalSet(valLocal[inst.result], o);
          break;
        }
        if (decoded.op == SimdBinaryOp::Shl || decoded.op == SimdBinaryOp::ShrS ||
            decoded.op == SimdBinaryOp::ShrU) {
          // Per-lane masked shift counts
          emitOperand(inst.operands[0]);
          emitLocalSet(tmpV1, o);
          emitOperand(inst.operands[1]);
          emitLocalSet(tmpV2, o);
          const uint32_t lanes = simdLaneCount(decoded.laneType);
          const uint32_t mask = simdLaneBitWidth(decoded.laneType) - 1;
          for (uint32_t lane = 0; lane < lanes; ++lane) {
            emitLocalGet(tmpV1, o);
            if (decoded.laneType == SimdLaneType::I32x4) {
              emitSimdOp(SimdI32x4ExtractLane, o);
            } else if (decoded.laneType == SimdLaneType::I16x8) {
              emitSimdOp(SimdI16x8ExtractLaneS, o);
            } else {
              emitSimdOp(SimdI8x16ExtractLaneU, o);
            }
            o.push_back(static_cast<uint8_t>(lane));
            if (decoded.op == SimdBinaryOp::ShrU) {
              if (decoded.laneType == SimdLaneType::I16x8) {
                emitI32Const(0xFFFF, o);
                o.push_back(WasmOpI32And);
              }
            }
            emitLocalGet(tmpV2, o);
            if (decoded.laneType == SimdLaneType::I32x4) {
              emitSimdOp(SimdI32x4ExtractLane, o);
            } else if (decoded.laneType == SimdLaneType::I16x8) {
              emitSimdOp(SimdI16x8ExtractLaneS, o);
            } else {
              emitSimdOp(SimdI8x16ExtractLaneU, o);
            }
            o.push_back(static_cast<uint8_t>(lane));
            emitI32Const(static_cast<int32_t>(mask), o);
            o.push_back(WasmOpI32And);
            if (decoded.op == SimdBinaryOp::Shl) {
              o.push_back(WasmOpI32Shl);
            } else if (decoded.op == SimdBinaryOp::ShrS) {
              o.push_back(WasmOpI32ShrS);
            } else {
              o.push_back(WasmOpI32ShrU);
            }
            emitLocalSet(tmpI32, o);
            emitLocalGet(tmpV3, o);
            emitLocalGet(tmpI32, o);
            if (decoded.laneType == SimdLaneType::I32x4) {
              emitSimdOp(SimdI32x4ReplaceLane, o);
            } else if (decoded.laneType == SimdLaneType::I16x8) {
              emitSimdOp(SimdI16x8ReplaceLane, o);
            } else {
              emitSimdOp(SimdI8x16ReplaceLane, o);
            }
            o.push_back(static_cast<uint8_t>(lane));
            emitLocalSet(tmpV3, o);
          }
          emitLocalGet(tmpV3, o);
          emitLocalSet(valLocal[inst.result], o);
          break;
        }
        if (decoded.laneType == SimdLaneType::F32x4) {
          emitOperand(inst.operands[0]);
          emitLocalSet(tmpV1, o);
          emitOperand(inst.operands[1]);
          emitLocalSet(tmpV2, o);
          if (decoded.op == SimdBinaryOp::Min || decoded.op == SimdBinaryOp::Max) {
            emitF32x4MinMax(decoded.op == SimdBinaryOp::Max, tmpV1, tmpV2, tmpV3, o);
          } else {
            emitLocalGet(tmpV1, o);
            emitLocalGet(tmpV2, o);
            const uint32_t opCode = decoded.op == SimdBinaryOp::Add   ? SimdF32x4Add
                                    : decoded.op == SimdBinaryOp::Sub ? SimdF32x4Sub
                                    : decoded.op == SimdBinaryOp::Mul ? SimdF32x4Mul
                                                                      : SimdF32x4Div;
            emitSimdOp(opCode, o);
            emitCanonicalizeF32x4(tmpV3, o);
          }
          emitLocalSet(valLocal[inst.result], o);
        } else if (decoded.laneType == SimdLaneType::I32x4) {
          emitOperand(inst.operands[0]);
          emitOperand(inst.operands[1]);
          switch (decoded.op) {
          case SimdBinaryOp::Add:
            emitSimdOp(SimdI32x4Add, o);
            break;
          case SimdBinaryOp::Sub:
            emitSimdOp(SimdI32x4Sub, o);
            break;
          case SimdBinaryOp::Mul:
            emitSimdOp(SimdI32x4Mul, o);
            break;
          case SimdBinaryOp::Min:
            emitSimdOp(SimdI32x4MinS, o);
            break;
          case SimdBinaryOp::Max:
            emitSimdOp(SimdI32x4MaxS, o);
            break;
          case SimdBinaryOp::SatAdd:
          case SimdBinaryOp::SatSub: {
            const bool isSub = decoded.op == SimdBinaryOp::SatSub;
            emitLocalSet(tmpV2, o);
            emitLocalSet(tmpV1, o);
            for (uint8_t lane = 0; lane < 4; ++lane) {
              emitLocalGet(tmpV1, o);
              emitSimdOp(SimdI32x4ExtractLane, o);
              o.push_back(lane);
              o.push_back(WasmOpI64ExtendI32S);
              emitLocalGet(tmpV2, o);
              emitSimdOp(SimdI32x4ExtractLane, o);
              o.push_back(lane);
              o.push_back(WasmOpI64ExtendI32S);
              o.push_back(isSub ? WasmOpI64Sub : WasmOpI64Add);
              emitLocalSet(tmpI64, o);

              // if sum > INT32_MAX -> INT32_MAX
              emitI32Const(std::numeric_limits<int32_t>::max(), o);
              emitLocalGet(tmpI64, o);
              o.push_back(WasmOpI32WrapI64);
              emitLocalGet(tmpI64, o);
              emitI64Const(std::numeric_limits<int32_t>::max(), o);
              o.push_back(WasmOpI64GtS);
              o.push_back(WasmOpSelect);
              emitLocalSet(tmpI32, o);

              // if sum < INT32_MIN -> INT32_MIN
              emitI32Const(std::numeric_limits<int32_t>::min(), o);
              emitLocalGet(tmpI32, o);
              emitLocalGet(tmpI64, o);
              emitI64Const(std::numeric_limits<int32_t>::min(), o);
              o.push_back(WasmOpI64LtS);
              o.push_back(WasmOpSelect);
              emitLocalSet(tmpI32, o);

              emitLocalGet(tmpV3, o);
              emitLocalGet(tmpI32, o);
              emitSimdOp(SimdI32x4ReplaceLane, o);
              o.push_back(lane);
              emitLocalSet(tmpV3, o);
            }
            emitLocalGet(tmpV3, o);
            break;
          }
          default:
            break;
          }
          emitLocalSet(valLocal[inst.result], o);
        } else if (decoded.laneType == SimdLaneType::I16x8) {
          emitOperand(inst.operands[0]);
          emitOperand(inst.operands[1]);
          switch (decoded.op) {
          case SimdBinaryOp::Add:
            emitSimdOp(SimdI16x8Add, o);
            break;
          case SimdBinaryOp::Sub:
            emitSimdOp(SimdI16x8Sub, o);
            break;
          case SimdBinaryOp::Mul:
            emitSimdOp(SimdI16x8Mul, o);
            break;
          case SimdBinaryOp::Min:
            emitSimdOp(SimdI16x8MinS, o);
            break;
          case SimdBinaryOp::Max:
            emitSimdOp(SimdI16x8MaxS, o);
            break;
          case SimdBinaryOp::SatAdd:
            emitSimdOp(SimdI16x8AddSatS, o);
            break;
          case SimdBinaryOp::SatSub:
            emitSimdOp(SimdI16x8SubSatS, o);
            break;
          default:
            break;
          }
          emitLocalSet(valLocal[inst.result], o);
        } else {
          // U8x16
          emitOperand(inst.operands[0]);
          emitLocalSet(tmpV1, o);
          emitOperand(inst.operands[1]);
          emitLocalSet(tmpV2, o);
          if (decoded.op == SimdBinaryOp::Mul) {
            emitU8x16Mul(tmpV1, tmpV2, o);
          } else {
            emitLocalGet(tmpV1, o);
            emitLocalGet(tmpV2, o);
            switch (decoded.op) {
            case SimdBinaryOp::Add:
              emitSimdOp(SimdI8x16Add, o);
              break;
            case SimdBinaryOp::Sub:
              emitSimdOp(SimdI8x16Sub, o);
              break;
            case SimdBinaryOp::Min:
              emitSimdOp(SimdI8x16MinU, o);
              break;
            case SimdBinaryOp::Max:
              emitSimdOp(SimdI8x16MaxU, o);
              break;
            case SimdBinaryOp::SatAdd:
              emitSimdOp(SimdI8x16AddSatU, o);
              break;
            case SimdBinaryOp::SatSub:
              emitSimdOp(SimdI8x16SubSatU, o);
              break;
            default:
              break;
            }
          }
          emitLocalSet(valLocal[inst.result], o);
        }
        break;
      }
      case IrOpcode::SimdTernary: {
        SimdOpImm<SimdTernaryOp> decoded{};
        if (!unpackSimdTernaryImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdTernary immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        emitLocalSet(tmpV1, o);
        emitOperand(inst.operands[1]);
        emitLocalSet(tmpV2, o);
        emitOperand(inst.operands[2]);
        emitLocalSet(tmpV3, o);
        for (uint8_t lane = 0; lane < 4; ++lane) {
          emitLocalGet(tmpV1, o);
          emitSimdOp(SimdF32x4ExtractLane, o);
          o.push_back(lane);
          if (decoded.op == SimdTernaryOp::Fnma) {
            o.push_back(WasmOpF32Neg);
          }
          emitLocalSet(tmpF32A, o);
          emitLocalGet(tmpV2, o);
          emitSimdOp(SimdF32x4ExtractLane, o);
          o.push_back(lane);
          emitLocalSet(tmpF32B, o);
          emitLocalGet(tmpV3, o);
          emitSimdOp(SimdF32x4ExtractLane, o);
          o.push_back(lane);
          emitLocalSet(tmpF32C, o);

          emitLocalGet(valLocal[inst.result], o);
          emitLocalGet(tmpF32A, o);
          emitLocalGet(tmpF32B, o);
          emitLocalGet(tmpF32C, o);
          emitCall(fma32Fn, o);
          emitSimdOp(SimdF32x4ReplaceLane, o);
          o.push_back(lane);
          emitLocalSet(valLocal[inst.result], o);
        }
        emitLocalGet(valLocal[inst.result], o);
        emitCanonicalizeF32x4(tmpV1, o);
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdCmp: {
        SimdOpImm<SimdCmpOp> decoded{};
        if (!unpackSimdCmpImm(inst.imm, decoded)) {
          error = "wasm simd: invalid SimdCmp immediate";
          return false;
        }
        emitOperand(inst.operands[0]);
        emitOperand(inst.operands[1]);
        uint32_t opCode = 0;
        bool negate = false;
        if (decoded.laneType == SimdLaneType::F32x4) {
          switch (decoded.op) {
          case SimdCmpOp::Eq: opCode = SimdF32x4Eq; break;
          case SimdCmpOp::Ne: opCode = SimdF32x4Ne; break;
          case SimdCmpOp::Lt: opCode = SimdF32x4Lt; break;
          case SimdCmpOp::Le: opCode = SimdF32x4Le; break;
          case SimdCmpOp::Gt: opCode = SimdF32x4Gt; break;
          case SimdCmpOp::Ge: opCode = SimdF32x4Ge; break;
          }
        } else if (decoded.laneType == SimdLaneType::I32x4) {
          switch (decoded.op) {
          case SimdCmpOp::Eq: opCode = SimdI32x4Eq; break;
          case SimdCmpOp::Ne: opCode = SimdI32x4Ne; break;
          case SimdCmpOp::Lt: opCode = SimdI32x4LtS; break;
          case SimdCmpOp::Le: opCode = SimdI32x4LeS; break;
          case SimdCmpOp::Gt: opCode = SimdI32x4GtS; break;
          case SimdCmpOp::Ge: opCode = SimdI32x4GeS; break;
          }
        } else if (decoded.laneType == SimdLaneType::I16x8) {
          switch (decoded.op) {
          case SimdCmpOp::Eq: opCode = SimdI16x8Eq; break;
          case SimdCmpOp::Ne: opCode = SimdI16x8Ne; break;
          case SimdCmpOp::Lt: opCode = SimdI16x8LtS; break;
          case SimdCmpOp::Le: opCode = SimdI16x8LeS; break;
          case SimdCmpOp::Gt: opCode = SimdI16x8GtS; break;
          case SimdCmpOp::Ge: opCode = SimdI16x8GeS; break;
          }
        } else {
          switch (decoded.op) {
          case SimdCmpOp::Eq: opCode = SimdI8x16Eq; break;
          case SimdCmpOp::Ne: opCode = SimdI8x16Ne; break;
          case SimdCmpOp::Lt: opCode = SimdI8x16LtU; break;
          case SimdCmpOp::Le: opCode = SimdI8x16LeU; break;
          case SimdCmpOp::Gt: opCode = SimdI8x16GtU; break;
          case SimdCmpOp::Ge: opCode = SimdI8x16GeU; break;
          }
        }
        (void)negate;
        emitSimdOp(opCode, o);
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdShuffle: {
        const auto indices = unpackSimdShuffleImm(inst.imm);
        emitOperand(inst.operands[0]);
        emitV128ConstBytes(indices.data(), o);
        emitSimdOp(SimdI8x16Swizzle, o);
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      case IrOpcode::SimdSelect: {
        SimdLaneType laneType{};
        if (!unpackSimdLaneTypeImm(inst.imm, laneType)) {
          error = "wasm simd: invalid SimdSelect immediate";
          return false;
        }
        emitOperand(inst.operands[0]); // a
        emitOperand(inst.operands[1]); // b
        emitOperand(inst.operands[2]); // mask
        emitSimdOp(SimdV128Bitselect, o);
        emitLocalSet(valLocal[inst.result], o);
        break;
      }
      default:
        error = "wasm simd: unsupported opcode in " + fn.name;
        return false;
      }
    }
    return true;
  };

  // Emit CFG using a dispatcher loop if multiple blocks exist.
  const auto emitEdgeArgs = [&](const SsaBranchTarget &target) {
    if (target.block == SsaNoBlock || target.block >= fn.blocks.size()) {
      return;
    }
    const auto &params = fn.blocks[target.block].params;
    for (size_t i = 0; i < params.size() && i < target.args.size(); ++i) {
      emitOperand(target.args[i]);
      emitAssign(params[i], valType(target.args[i]));
    }
  };

  if (fn.blocks.size() == 1) {
    if (!emitBlockInsts(fn.blocks[0])) {
      return false;
    }
    const SsaTerminator &term = fn.blocks[0].terminator;
    if (term.kind == SsaTerminatorKind::Ret) {
      if (term.value != SsaNoValue) {
        emitOperand(term.value);
      }
      o.push_back(WasmOpReturn);
    } else {
      o.push_back(WasmOpUnreachable);
    }
    o.push_back(WasmOpEnd);
    return true;
  }

  emitI32Const(0, o);
  emitLocalSet(blockLocal, o);
  o.push_back(WasmOpLoop);
  o.push_back(0x40);
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    emitLocalGet(blockLocal, o);
    emitI32Const(static_cast<int32_t>(b), o);
    o.push_back(WasmOpI32Eq);
    o.push_back(WasmOpIf);
    o.push_back(0x40);
    if (!emitBlockInsts(fn.blocks[b])) {
      return false;
    }
    const SsaTerminator &term = fn.blocks[b].terminator;
    switch (term.kind) {
    case SsaTerminatorKind::Br:
      emitEdgeArgs(term.onTrue);
      emitI32Const(static_cast<int32_t>(term.onTrue.block), o);
      emitLocalSet(blockLocal, o);
      o.push_back(WasmOpBr);
      appendU32Leb(1, o);
      break;
    case SsaTerminatorKind::CondBr:
      emitOperand(term.value);
      o.push_back(WasmOpIf);
      o.push_back(0x40);
      emitEdgeArgs(term.onTrue);
      emitI32Const(static_cast<int32_t>(term.onTrue.block), o);
      emitLocalSet(blockLocal, o);
      o.push_back(WasmOpBr);
      appendU32Leb(2, o);
      o.push_back(WasmOpElse);
      emitEdgeArgs(term.onFalse);
      emitI32Const(static_cast<int32_t>(term.onFalse.block), o);
      emitLocalSet(blockLocal, o);
      o.push_back(WasmOpBr);
      appendU32Leb(2, o);
      o.push_back(WasmOpEnd);
      break;
    case SsaTerminatorKind::Ret:
      if (term.value != SsaNoValue) {
        emitOperand(term.value);
      }
      o.push_back(WasmOpReturn);
      break;
    case SsaTerminatorKind::Trap:
      o.push_back(WasmOpUnreachable);
      break;
    default:
      o.push_back(WasmOpUnreachable);
      break;
    }
    o.push_back(WasmOpEnd);
  }
  o.push_back(WasmOpUnreachable);
  o.push_back(WasmOpEnd);
  o.push_back(WasmOpEnd);
  return true;
}


} // namespace primec::wasm_simd_detail
