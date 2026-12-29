#include "third_party/doctest.h"

#include "primec/ir/Ir.h"
#include "primec/ir/IrCfg.h"
#include "primec/ir/IrOpcodeTable.h"
#include "primec/ir/IrOperandTable.h"
#include "primec/ir/IrPureSemantics.h"
#include "primec/ir/IrSerializer.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/ir/ssa/SsaOpSignature.h"
#include "primec/ir/ssa/SsaPrinter.h"
#include "primec/ir/ssa/SsaVerifier.h"

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("primestruct.ir.ssa.signature");

namespace {

using primec::IrFunction;
using primec::IrInstruction;
using primec::IrModule;
using primec::IrOpcode;
using primec::IrValidationTarget;
using primec::Simd128;
using primec::SimdBinaryOp;
using primec::SimdCmpOp;
using primec::SimdLaneImm;
using primec::SimdLaneType;
using primec::SimdMemoryFault;
using primec::SimdMemoryImm;
using primec::SimdOpImm;
using primec::SimdTernaryOp;
using primec::SimdUnaryOp;
using primec::SsaBlock;
using primec::SsaFunction;
using primec::SsaInstruction;
using primec::SsaModule;
using primec::SsaOpSignature;
using primec::SsaSignatureStatus;
using primec::SsaTerminatorKind;
using primec::SsaType;
using primec::SsaValueId;

uint64_t f32Bits(float v) {
  return static_cast<uint64_t>(std::bit_cast<uint32_t>(v));
}

float bitsToF32(uint64_t raw) {
  return std::bit_cast<float>(static_cast<uint32_t>(raw));
}

Simd128 makeF32x4(float a, float b, float c, float d) {
  Simd128 v{};
  v = primec::evalSimdReplaceLane(SimdLaneType::F32x4, 0, v, f32Bits(a));
  v = primec::evalSimdReplaceLane(SimdLaneType::F32x4, 1, v, f32Bits(b));
  v = primec::evalSimdReplaceLane(SimdLaneType::F32x4, 2, v, f32Bits(c));
  v = primec::evalSimdReplaceLane(SimdLaneType::F32x4, 3, v, f32Bits(d));
  return v;
}

Simd128 makeI32x4(int32_t a, int32_t b, int32_t c, int32_t d) {
  Simd128 v{};
  v = primec::evalSimdReplaceLane(
      SimdLaneType::I32x4, 0, v, static_cast<uint64_t>(static_cast<int64_t>(a)));
  v = primec::evalSimdReplaceLane(
      SimdLaneType::I32x4, 1, v, static_cast<uint64_t>(static_cast<int64_t>(b)));
  v = primec::evalSimdReplaceLane(
      SimdLaneType::I32x4, 2, v, static_cast<uint64_t>(static_cast<int64_t>(c)));
  v = primec::evalSimdReplaceLane(
      SimdLaneType::I32x4, 3, v, static_cast<uint64_t>(static_cast<int64_t>(d)));
  return v;
}

Simd128 makeI16x8(const std::array<int16_t, 8> &lanes) {
  Simd128 v{};
  for (uint8_t i = 0; i < 8; ++i) {
    v = primec::evalSimdReplaceLane(
        SimdLaneType::I16x8, i, v, static_cast<uint64_t>(static_cast<int64_t>(lanes[i])));
  }
  return v;
}

Simd128 makeU8x16(const std::array<uint8_t, 16> &lanes) {
  Simd128 v{};
  for (uint8_t i = 0; i < 16; ++i) {
    v = primec::evalSimdReplaceLane(SimdLaneType::U8x16, i, v, static_cast<uint64_t>(lanes[i]));
  }
  return v;
}

} // namespace

TEST_CASE("simd imm pack unpack and fault rules") {
  static_assert(sizeof(IrInstruction) == 24);
  static_assert(primec::IrSchemaVersion == 49u);
  static_assert(primec::SsaTypeCount == 13u);
  static_assert(primec::SsaMaskSimd != 0);

  // Lane type pack/unpack
  for (uint8_t raw = 0; raw <= primec::SimdLaneTypeMax; ++raw) {
    const auto laneType = static_cast<SimdLaneType>(raw);
    const uint64_t imm = primec::packSimdLaneTypeImm(laneType);
    SimdLaneType out{};
    REQUIRE(primec::unpackSimdLaneTypeImm(imm, out));
    CHECK(out == laneType);
  }
  SimdLaneType badLane{};
  CHECK_FALSE(primec::unpackSimdLaneTypeImm(1ull << 2, badLane));

  // Lane index pack/unpack and bounds
  uint64_t imm = 0;
  REQUIRE(primec::packSimdLaneImm(SimdLaneType::F32x4, 3, imm));
  SimdLaneImm laneImm{};
  REQUIRE(primec::unpackSimdLaneImm(imm, laneImm));
  CHECK(laneImm.laneType == SimdLaneType::F32x4);
  CHECK(laneImm.laneIndex == 3);
  CHECK_FALSE(primec::packSimdLaneImm(SimdLaneType::F32x4, 4, imm));
  CHECK_FALSE(primec::packSimdLaneImm(SimdLaneType::I16x8, 8, imm));
  CHECK_FALSE(primec::packSimdLaneImm(SimdLaneType::U8x16, 16, imm));
  CHECK_FALSE(primec::unpackSimdLaneImm(imm | (1ull << 6), laneImm));

  // Memory imm pack/unpack and alignment/flag rejection
  REQUIRE(primec::packSimdMemoryImm(SimdLaneType::I32x4, 4, imm));
  SimdMemoryImm memImm{};
  REQUIRE(primec::unpackSimdMemoryImm(imm, memImm));
  CHECK(memImm.laneType == SimdLaneType::I32x4);
  CHECK(memImm.alignExp == 4);
  CHECK(primec::simdAlignmentBytes(memImm.alignExp) == 16u);
  CHECK_FALSE(primec::packSimdMemoryImm(SimdLaneType::I32x4, 5, imm));
  CHECK_FALSE(primec::packSimdMemoryImm(SimdLaneType::I32x4, 4, imm, 1));
  CHECK_FALSE(primec::unpackSimdMemoryImm(imm | (1ull << 6), memImm));
  CHECK_FALSE(primec::unpackSimdMemoryImm(imm | (1ull << 8), memImm));

  // Sub-op legality checks
  REQUIRE(primec::packSimdOpImm(SimdLaneType::F32x4, SimdUnaryOp::Sqrt, imm));
  SimdOpImm<SimdUnaryOp> uImm{};
  REQUIRE(primec::unpackSimdUnaryImm(imm, uImm));
  CHECK(uImm.op == SimdUnaryOp::Sqrt);
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I32x4, SimdUnaryOp::Sqrt, imm));
  CHECK_FALSE(primec::unpackSimdUnaryImm(imm, uImm));
  REQUIRE(primec::packSimdOpImm(SimdLaneType::U8x16, SimdUnaryOp::SatNeg, imm));
  CHECK_FALSE(primec::unpackSimdUnaryImm(imm, uImm));
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I16x8, SimdUnaryOp::SatAbs, imm));
  CHECK(primec::unpackSimdUnaryImm(imm, uImm));

  SimdOpImm<SimdBinaryOp> bImm{};
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I32x4, SimdBinaryOp::Div, imm));
  CHECK_FALSE(primec::unpackSimdBinaryImm(imm, bImm));
  REQUIRE(primec::packSimdOpImm(SimdLaneType::F32x4, SimdBinaryOp::SatAdd, imm));
  CHECK_FALSE(primec::unpackSimdBinaryImm(imm, bImm));
  REQUIRE(primec::packSimdOpImm(SimdLaneType::U8x16, SimdBinaryOp::ShrS, imm));
  CHECK_FALSE(primec::unpackSimdBinaryImm(imm, bImm));
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I32x4, SimdBinaryOp::ShrS, imm));
  CHECK(primec::unpackSimdBinaryImm(imm, bImm));
  CHECK_FALSE(primec::unpackSimdBinaryImm(imm | (1ull << 10), bImm));
  CHECK_FALSE(primec::unpackSimdBinaryImm(imm | (1ull << 16), bImm));

  SimdOpImm<SimdTernaryOp> tImm{};
  REQUIRE(primec::packSimdOpImm(SimdLaneType::F32x4, SimdTernaryOp::Fma, imm));
  CHECK(primec::unpackSimdTernaryImm(imm, tImm));
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I32x4, SimdTernaryOp::Fma, imm));
  CHECK_FALSE(primec::unpackSimdTernaryImm(imm, tImm));

  // Shuffle 16x4-bit mask round-trip
  const std::array<uint8_t, 16> mask = {15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
  REQUIRE(primec::packSimdShuffleImm(mask, imm));
  CHECK(primec::unpackSimdShuffleImm(imm) == mask);
  auto badMask = mask;
  badMask[0] = 16;
  CHECK_FALSE(primec::packSimdShuffleImm(badMask, imm));

  // Memory fault helper
  CHECK(primec::checkSimdMemoryAccess(0, 0x1000, 64, 4) == SimdMemoryFault::NullPointer);
  CHECK(primec::checkSimdMemoryAccess(0x1004, 0x1000, 64, 4) == SimdMemoryFault::Misaligned);
  CHECK(primec::checkSimdMemoryAccess(0x1004, 0x1000, 64, 2) == SimdMemoryFault::None);
  CHECK(primec::checkSimdMemoryAccess(0x1038, 0x1000, 64, 3) == SimdMemoryFault::OutOfBounds);
  CHECK(primec::checkSimdMemoryAccess(0x0FF0, 0x1000, 64, 4) == SimdMemoryFault::OutOfBounds);
  CHECK(primec::checkSimdMemoryAccess(0x1030, 0x1000, 64, 4) == SimdMemoryFault::None);
}

TEST_CASE("simd pure reference semantics") {
  // Splat / extract
  const Simd128 splatU8 = primec::evalSimdSplat(SimdLaneType::U8x16, 0xABu);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::U8x16, 0, splatU8) == 0xABu);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::U8x16, 15, splatU8) == 0xABu);

  // Integer wrapping vs saturating (I32x4)
  const int32_t i32Max = std::numeric_limits<int32_t>::max();
  const int32_t i32Min = std::numeric_limits<int32_t>::min();
  const Simd128 a32 = makeI32x4(i32Max, i32Min, -5, 10);
  const Simd128 b32 = makeI32x4(1, -1, 3, 33);
  const Simd128 wrapAdd = primec::evalSimdBinary(SimdLaneType::I32x4, SimdBinaryOp::Add, a32, b32);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 0, wrapAdd)) ==
        i32Min);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 1, wrapAdd)) ==
        i32Max);
  const Simd128 satAdd =
      primec::evalSimdBinary(SimdLaneType::I32x4, SimdBinaryOp::SatAdd, a32, b32);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 0, satAdd)) ==
        i32Max);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 1, satAdd)) ==
        i32Min);
  const Simd128 satNeg = primec::evalSimdUnary(SimdLaneType::I32x4, SimdUnaryOp::SatNeg, a32);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 1, satNeg)) ==
        i32Max);
  // Shift count masked modulo 32 (33 & 31 == 1)
  const Simd128 shl32 = primec::evalSimdBinary(SimdLaneType::I32x4, SimdBinaryOp::Shl, a32, b32);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 3, shl32)) == 20);

  // I16x8 saturating sub
  const Simd128 a16 = makeI16x8({-32768, 32767, 10, 0, 0, 0, 0, 0});
  const Simd128 b16 = makeI16x8({1, -1, 20, 0, 0, 0, 0, 0});
  const Simd128 satSub16 =
      primec::evalSimdBinary(SimdLaneType::I16x8, SimdBinaryOp::SatSub, a16, b16);
  CHECK(static_cast<int16_t>(primec::evalSimdExtractLane(SimdLaneType::I16x8, 0, satSub16)) ==
        -32768);
  CHECK(static_cast<int16_t>(primec::evalSimdExtractLane(SimdLaneType::I16x8, 1, satSub16)) ==
        32767);

  // U8x16 saturating add/sub
  const Simd128 a8 = makeU8x16({250, 5, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13});
  const Simd128 b8 = makeU8x16({10, 10, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0});
  const Simd128 satAdd8 = primec::evalSimdBinary(SimdLaneType::U8x16, SimdBinaryOp::SatAdd, a8, b8);
  const Simd128 satSub8 = primec::evalSimdBinary(SimdLaneType::U8x16, SimdBinaryOp::SatSub, a8, b8);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::U8x16, 0, satAdd8) == 255u);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::U8x16, 1, satSub8) == 0u);

  // Float rounding (ties to even), canonical NaN, min/max, and FMA
  const float payloadNaN = std::bit_cast<float>(0x7FC12345u);
  const Simd128 rf = makeF32x4(2.5f, 3.5f, -2.5f, payloadNaN);
  const Simd128 nearest = primec::evalSimdUnary(SimdLaneType::F32x4, SimdUnaryOp::Nearest, rf);
  CHECK(bitsToF32(primec::evalSimdExtractLane(SimdLaneType::F32x4, 0, nearest)) == 2.0f);
  CHECK(bitsToF32(primec::evalSimdExtractLane(SimdLaneType::F32x4, 1, nearest)) == 4.0f);
  CHECK(bitsToF32(primec::evalSimdExtractLane(SimdLaneType::F32x4, 2, nearest)) == -2.0f);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::F32x4, 3, nearest) ==
        primec::SimdCanonicalF32NaNBits);

  const Simd128 zf = makeF32x4(-0.0f, 1.0f, 0.0f, 2.0f);
  const Simd128 pf = makeF32x4(0.0f, payloadNaN, 1.0f, 3.0f);
  const Simd128 fmin = primec::evalSimdBinary(SimdLaneType::F32x4, SimdBinaryOp::Min, zf, pf);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::F32x4, 0, fmin) == 0x80000000u);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::F32x4, 1, fmin) ==
        primec::SimdCanonicalF32NaNBits);

  // FMA single rounding: (1 + 2^-24) * (1 + 2^-24) - 1 == 2^-23 + 2^-48 (not 2^-23 when unrounded)
  const float onePlusEps = std::bit_cast<float>(0x3F800001u); // 1 + 2^-23
  const Simd128 fa = makeF32x4(onePlusEps, 2.0f, 0.0f, 0.0f);
  const Simd128 fb = makeF32x4(onePlusEps, 3.0f, 0.0f, 0.0f);
  const Simd128 fc = makeF32x4(-1.0f, 1.0f, 0.0f, 0.0f);
  const Simd128 fma = primec::evalSimdTernary(SimdLaneType::F32x4, SimdTernaryOp::Fma, fa, fb, fc);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::F32x4, 0, fma) ==
        f32Bits(std::fma(onePlusEps, onePlusEps, -1.0f)));
  CHECK(bitsToF32(primec::evalSimdExtractLane(SimdLaneType::F32x4, 1, fma)) == 7.0f);

  // Compare masks (all-1s / all-0s) and bitwise select
  const Simd128 cmp = primec::evalSimdCmp(SimdLaneType::I32x4, SimdCmpOp::Gt, a32, b32);
  CHECK(static_cast<uint32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 0, cmp)) ==
        0xFFFFFFFFu);
  CHECK(static_cast<uint32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 1, cmp)) == 0u);
  const Simd128 sel = primec::evalSimdSelect(a32, b32, cmp);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 0, sel)) == i32Max);
  CHECK(static_cast<int32_t>(primec::evalSimdExtractLane(SimdLaneType::I32x4, 1, sel)) == -1);

  // Shuffle (reverse bytes)
  uint64_t revMask = 0;
  REQUIRE(primec::packSimdShuffleImm({15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0},
                                     revMask));
  const Simd128 shuf = primec::evalSimdShuffle(a8, revMask);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::U8x16, 0, shuf) == 13u);
  CHECK(primec::evalSimdExtractLane(SimdLaneType::U8x16, 15, shuf) == 250u);
}

TEST_CASE("simd ssa signature verifier and printer") {
  SsaModule module;
  SsaFunction fn;
  fn.name = "/simd_test";
  fn.parameterTypes = {SsaType::F32};
  fn.returnType = SsaType::F32;

  SsaBlock entry;
  const SsaValueId scalar = fn.addValue(SsaType::F32, true, 0, 0);
  entry.params.push_back(scalar);

  uint64_t addImm = 0;
  REQUIRE(primec::packSimdOpImm(SimdLaneType::F32x4, SimdBinaryOp::Add, addImm));
  uint64_t extImm = 0;
  REQUIRE(primec::packSimdLaneImm(SimdLaneType::F32x4, 2, extImm));

  const SsaValueId vec = fn.addValue(SsaType::F32x4, false, 0, 0);
  entry.instructions.push_back(
      SsaInstruction{primec::SsaInstructionKind::Op,
                     IrOpcode::SimdSplat,
                     primec::packSimdLaneTypeImm(SimdLaneType::F32x4),
                     0,
                     false,
                     {scalar},
                     vec});
  const SsaValueId sum = fn.addValue(SsaType::F32x4, false, 0, 1);
  entry.instructions.push_back(SsaInstruction{
      primec::SsaInstructionKind::Op, IrOpcode::SimdBinary, addImm, 0, false, {vec, vec}, sum});
  const SsaValueId out = fn.addValue(SsaType::F32, false, 0, 2);
  entry.instructions.push_back(SsaInstruction{
      primec::SsaInstructionKind::Op, IrOpcode::SimdExtractLane, extImm, 0, false, {sum}, out});
  entry.terminator.kind = SsaTerminatorKind::Ret;
  entry.terminator.value = out;
  fn.blocks.push_back(std::move(entry));
  module.functions.push_back(std::move(fn));
  module.entryIndex = 0;

  std::string error;
  CHECK(primec::verifySsaModule(module, error));
  const std::string printed = primec::formatSsaModule(module);
  CHECK(printed.find("SimdSplat f32x4") != std::string::npos);
  CHECK(printed.find("SimdBinary f32x4.add") != std::string::npos);
  CHECK(printed.find("SimdExtractLane f32x4 lane#2") != std::string::npos);

  // Negative: wrong operand type for SimdBinary
  uint64_t badImm = 0;
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I32x4, SimdBinaryOp::Add, badImm));
  module.functions[0].blocks[0].instructions[1].imm = badImm;
  CHECK_FALSE(primec::verifySsaModule(module, error));

  // Negative: illegal sub-op for lane type
  SsaOpSignature sig;
  uint64_t illegal = 0;
  REQUIRE(primec::packSimdOpImm(SimdLaneType::I32x4, SimdUnaryOp::Sqrt, illegal));
  CHECK(primec::ssaOpSignature(module, IrOpcode::SimdUnary, illegal, sig) ==
        SsaSignatureStatus::BadImmediate);
}

TEST_CASE("simd serialization validation and cfg stack effects") {
  IrModule module;
  module.entryIndex = 0;
  IrFunction fn;
  fn.name = "/main";
  uint64_t addImm = 0;
  REQUIRE(primec::packSimdOpImm(SimdLaneType::F32x4, SimdBinaryOp::Add, addImm));
  uint64_t extImm = 0;
  REQUIRE(primec::packSimdLaneImm(SimdLaneType::F32x4, 0, extImm));
  fn.instructions = {
      {IrOpcode::PushF32, f32Bits(1.0f)},
      {IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4)},
      {IrOpcode::Dup, 0},
      {IrOpcode::SimdBinary, addImm},
      {IrOpcode::SimdExtractLane, extImm},
      {IrOpcode::ReturnF32, 0},
  };
  module.functions.push_back(fn);

  std::string error;
  CHECK(primec::validateIrModule(module, IrValidationTarget::Any, error));
  CHECK(primec::validateIrModule(module, IrValidationTarget::Serialized, error));
  CHECK(primec::validateIrModule(module, IrValidationTarget::Vm, error));
  CHECK(primec::validateIrModule(module, IrValidationTarget::OptCpp, error));
  CHECK(primec::validateIrModule(module, IrValidationTarget::Native, error));
  CHECK(primec::validateIrModule(module, IrValidationTarget::Wasm, error));
  CHECK(primec::validateIrModule(module, IrValidationTarget::WasmBrowser, error));
  CHECK_FALSE(primec::validateIrModule(module, IrValidationTarget::Glsl, error));

  primec::IrCfg cfg;
  primec::IrCfgError cfgError;
  CHECK(primec::buildIrCfg(fn, module, cfg, cfgError));
  CHECK(cfg.maxStackDepth == 2);

  std::vector<uint8_t> bytes;
  REQUIRE(primec::serializeIr(module, bytes, error));
  IrModule decoded;
  REQUIRE(primec::deserializeIr(bytes, decoded, error));
  CHECK(decoded.schemaVersion == 49u);
  REQUIRE(decoded.functions.size() == 1);
  REQUIRE(decoded.functions[0].instructions.size() == fn.instructions.size());
  CHECK(decoded.functions[0].instructions[3].op == IrOpcode::SimdBinary);
  CHECK(decoded.functions[0].instructions[3].imm == addImm);

  // Invalid SIMD immediate rejected by validator
  module.functions[0].instructions[3].imm = 1ull << 20;
  CHECK_FALSE(primec::validateIrModule(module, IrValidationTarget::Any, error));
}

TEST_SUITE_END();
