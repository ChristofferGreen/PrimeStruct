#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "primec/runtime/Vm.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.optexe");

namespace {

using primec::IrFunction;
using primec::IrModule;
using primec::IrOpcode;
using primec::SimdBinaryOp;
using primec::SimdCmpOp;
using primec::SimdLaneType;
using primec::SimdTernaryOp;
using primec::SimdUnaryOp;
using primec::SsaBlock;
using primec::SsaFunction;
using primec::SsaInstruction;
using primec::SsaInstructionKind;
using primec::SsaModule;
using primec::SsaTerminatorKind;
using primec::SsaType;
using primec::SsaValueId;

uint64_t f32Bits(float v) {
  return static_cast<uint64_t>(std::bit_cast<uint32_t>(v));
}

uint64_t packUnary(SimdLaneType laneType, SimdUnaryOp op) {
  uint64_t imm = 0;
  REQUIRE(primec::packSimdOpImm(laneType, op, imm));
  return imm;
}

uint64_t packBinary(SimdLaneType laneType, SimdBinaryOp op) {
  uint64_t imm = 0;
  REQUIRE(primec::packSimdOpImm(laneType, op, imm));
  return imm;
}

uint64_t packTernary(SimdLaneType laneType, SimdTernaryOp op) {
  uint64_t imm = 0;
  REQUIRE(primec::packSimdOpImm(laneType, op, imm));
  return imm;
}

uint64_t packCmp(SimdLaneType laneType, SimdCmpOp op) {
  uint64_t imm = 0;
  REQUIRE(primec::packSimdOpImm(laneType, op, imm));
  return imm;
}

uint64_t packLane(SimdLaneType laneType, uint8_t idx) {
  uint64_t imm = 0;
  REQUIRE(primec::packSimdLaneImm(laneType, idx, imm));
  return imm;
}

uint64_t packMem(SimdLaneType laneType, uint8_t alignExp) {
  uint64_t imm = 0;
  REQUIRE(primec::packSimdMemoryImm(laneType, alignExp, imm));
  return imm;
}

struct CapturedOutput {
  std::string out;
  std::string err;
};

void collectOutput(int fd, std::string_view chunk, void *userData) {
  auto *captured = static_cast<CapturedOutput *>(userData);
  (fd == 2 ? captured->err : captured->out).append(chunk);
}

std::string readText(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("optcpp_simd/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

struct ParityRun {
  bool vmOk = false;
  uint64_t vmResult = 0;
  std::string vmOut;
  std::string vmErr;
  bool built = false;
  int exitCode = -1;
  std::string cppOut;
  std::string cppErr;
  std::string buildError;
};

struct SsaBuilder {
  SsaModule ssa;
  IrModule psir;
  SsaFunction fn;
  SsaBlock block;

  explicit SsaBuilder(SsaType retType = SsaType::I32) {
    fn.name = "/main";
    fn.returnType = retType;
  }

  SsaValueId op(IrOpcode opcode,
                uint64_t imm,
                std::vector<SsaValueId> operands,
                SsaType resultType = SsaType::Void) {
    SsaValueId id = primec::SsaNoValue;
    if (resultType != SsaType::Void) {
      id = fn.addValue(resultType, false, 0, static_cast<uint32_t>(block.instructions.size()));
    }
    block.instructions.push_back(
        SsaInstruction{SsaInstructionKind::Op, opcode, imm, 0, false, std::move(operands), id});
    return id;
  }

  SsaValueId cast(SsaValueId operand, SsaType toType) {
    const SsaValueId id =
        fn.addValue(toType, false, 0, static_cast<uint32_t>(block.instructions.size()));
    block.instructions.push_back(
        SsaInstruction{SsaInstructionKind::Cast, IrOpcode::PushI32, 0, 0, false, {operand}, id});
    return id;
  }

  void printF32Bits(SsaValueId f32Val) {
    const auto asI32 = cast(f32Val, SsaType::I32);
    op(IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {asI32});
  }

  void printI32(SsaValueId i32Val) {
    op(IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {i32Val});
  }

  ParityRun runParity(const std::string &name, SsaValueId retValue) {
    block.terminator.kind = SsaTerminatorKind::Ret;
    block.terminator.value = retValue;
    fn.blocks.push_back(block);
    ssa.functions.push_back(fn);
    ssa.entryIndex = 0;

    IrFunction psirFn;
    psirFn.name = "/main";
    psir.functions.push_back(psirFn);
    psir.entryIndex = 0;

    std::string verifyError;
    REQUIRE_MESSAGE(primec::verifySsaModule(ssa, verifyError), verifyError);

    ParityRun p;
    CapturedOutput vmCap;
    primec::Vm vm;
    vm.setOutputSink({&collectOutput, &vmCap});
    p.vmOk = vm.executeSsa(ssa, psir, p.vmResult, p.vmErr, {}, {});
    p.vmOut = std::move(vmCap.out);

    std::string source;
    if (!primec::IrToOptCppEmitter().emitSsaSource(ssa, source, p.buildError)) {
      return p;
    }
    const std::filesystem::path cppPath = scratch(name + ".cpp");
    const std::filesystem::path binary = scratch(name + ".bin");
    std::ofstream(cppPath) << source;
    if (!primec::compileCppExecutableOptimized(
            primec::systemProcessRunner(), cppPath, binary, 1)) {
      p.buildError = "host compiler failed on " + cppPath.string();
      return p;
    }
    p.built = true;
    const std::filesystem::path outPath = scratch(name + ".stdout");
    const std::filesystem::path errPath = scratch(name + ".stderr");
    const std::string cmd = "'" + binary.string() + "' >'" + outPath.string() + "' 2>'" +
                            errPath.string() + "'";
    const int status = std::system(cmd.c_str());
#if defined(__unix__) || defined(__APPLE__)
    p.exitCode = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
    p.exitCode = status;
#endif
    p.cppOut = readText(outPath);
    p.cppErr = readText(errPath);
    return p;
  }
};

} // namespace

TEST_CASE("optcpp simd float rounding nan min max sqrt and fma match vm") {
  SsaBuilder b;
  const float onePlusEps = std::bit_cast<float>(0x3F800001u);
  const float payloadNaN = std::bit_cast<float>(0x7FC12345u);

  const auto sOne = b.op(IrOpcode::PushF32, f32Bits(onePlusEps), {}, SsaType::F32);
  const auto sNegOne = b.op(IrOpcode::PushF32, f32Bits(-1.0f), {}, SsaType::F32);
  const auto sHalf = b.op(IrOpcode::PushF32, f32Bits(2.5f), {}, SsaType::F32);
  const auto sHalf3 = b.op(IrOpcode::PushF32, f32Bits(3.5f), {}, SsaType::F32);
  const auto sNan = b.op(IrOpcode::PushF32, f32Bits(payloadNaN), {}, SsaType::F32);
  const auto sNz = b.op(IrOpcode::PushF32, 0x80000000u, {}, SsaType::F32);
  const auto sPz = b.op(IrOpcode::PushF32, 0u, {}, SsaType::F32);
  const auto sNine = b.op(IrOpcode::PushF32, f32Bits(9.0f), {}, SsaType::F32);

  const auto vOne = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {sOne}, SsaType::F32x4);
  const auto vNegOne = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {sNegOne}, SsaType::F32x4);
  const auto vFma = b.op(IrOpcode::SimdTernary, packTernary(SimdLaneType::F32x4, SimdTernaryOp::Fma), {vOne, vOne, vNegOne}, SsaType::F32x4);
  const auto vFnma = b.op(IrOpcode::SimdTernary, packTernary(SimdLaneType::F32x4, SimdTernaryOp::Fnma), {vOne, vOne, vNegOne}, SsaType::F32x4);
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 0), {vFma}, SsaType::F32));
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 1), {vFnma}, SsaType::F32));

  auto vRound = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {sHalf}, SsaType::F32x4);
  vRound = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 1), {vRound, sHalf3}, SsaType::F32x4);
  vRound = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 2), {vRound, sNan}, SsaType::F32x4);
  vRound = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 3), {vRound, sNine}, SsaType::F32x4);
  const auto vNear = b.op(IrOpcode::SimdUnary, packUnary(SimdLaneType::F32x4, SimdUnaryOp::Nearest), {vRound}, SsaType::F32x4);
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 0), {vNear}, SsaType::F32));
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 1), {vNear}, SsaType::F32));
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 2), {vNear}, SsaType::F32));
  const auto vSqrt = b.op(IrOpcode::SimdUnary, packUnary(SimdLaneType::F32x4, SimdUnaryOp::Sqrt), {vRound}, SsaType::F32x4);
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 3), {vSqrt}, SsaType::F32));

  const auto vNz = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {sNz}, SsaType::F32x4);
  const auto vPz = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {sPz}, SsaType::F32x4);
  const auto vMin = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::F32x4, SimdBinaryOp::Min), {vNz, vPz}, SsaType::F32x4);
  const auto vMax = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::F32x4, SimdBinaryOp::Max), {vNz, vPz}, SsaType::F32x4);
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 0), {vMin}, SsaType::F32));
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 0), {vMax}, SsaType::F32));

  const auto zero = b.op(IrOpcode::PushI32, 0, {}, SsaType::I32);
  const ParityRun p = b.runParity("float_ops", zero);
  REQUIRE_MESSAGE(p.vmOk, p.vmErr);
  REQUIRE_MESSAGE(p.built, p.buildError);
  CHECK(p.exitCode == 0);
  CHECK(p.cppOut == p.vmOut);
  CHECK(p.cppOut.find(std::to_string(static_cast<int32_t>(primec::SimdCanonicalF32NaNBits))) !=
        std::string::npos);
}

TEST_CASE("optcpp simd integer ops cmp select and shuffle match vm") {
  SsaBuilder b;
  const uint64_t i32Max = static_cast<uint64_t>(std::numeric_limits<int32_t>::max());
  const auto sMax = b.op(IrOpcode::PushI32, i32Max, {}, SsaType::I32);
  const auto sOne = b.op(IrOpcode::PushI32, 1, {}, SsaType::I32);
  const auto sSeven = b.op(IrOpcode::PushI32, 7, {}, SsaType::I32);
  const auto sShift = b.op(IrOpcode::PushI32, 33, {}, SsaType::I32);

  const auto vMax = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {sMax}, SsaType::I32x4);
  const auto vOne = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {sOne}, SsaType::I32x4);
  const auto vSeven = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {sSeven}, SsaType::I32x4);
  const auto vShift = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {sShift}, SsaType::I32x4);

  const auto vWrap = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::I32x4, SimdBinaryOp::Add), {vMax, vOne}, SsaType::I32x4);
  const auto vSat = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::I32x4, SimdBinaryOp::SatAdd), {vMax, vOne}, SsaType::I32x4);
  const auto vShl = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::I32x4, SimdBinaryOp::Shl), {vSeven, vShift}, SsaType::I32x4);
  const auto vCmp = b.op(IrOpcode::SimdCmp, packCmp(SimdLaneType::I32x4, SimdCmpOp::Gt), {vSat, vWrap}, SsaType::I32x4);
  const auto vSel = b.op(IrOpcode::SimdSelect, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {vSat, vSeven, vCmp}, SsaType::I32x4);
  b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {vWrap}, SsaType::I32));
  b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {vSat}, SsaType::I32));
  b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {vShl}, SsaType::I32));
  b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {vSel}, SsaType::I32));

  // I16x8 SatNeg(INT16_MIN)
  const auto sMin16 = b.op(IrOpcode::PushI32, static_cast<uint64_t>(int64_t{-32768}), {}, SsaType::I32);
  const auto vMin16 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I16x8), {sMin16}, SsaType::I16x8);
  const auto vNeg16 = b.op(IrOpcode::SimdUnary, packUnary(SimdLaneType::I16x8, SimdUnaryOp::SatNeg), {vMin16}, SsaType::I16x8);
  b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I16x8, 3), {vNeg16}, SsaType::I32));

  // U8x16 SatAdd + Shuffle
  const auto s250 = b.op(IrOpcode::ZextU8, 0, {b.op(IrOpcode::PushI32, 250, {}, SsaType::I32)}, SsaType::U8);
  const auto s10 = b.op(IrOpcode::ZextU8, 0, {b.op(IrOpcode::PushI32, 10, {}, SsaType::I32)}, SsaType::U8);
  const auto s0xAB = b.op(IrOpcode::ZextU8, 0, {b.op(IrOpcode::PushI32, 0xAB, {}, SsaType::I32)}, SsaType::U8);
  const auto v250 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::U8x16), {s250}, SsaType::U8x16);
  const auto v10 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::U8x16), {s10}, SsaType::U8x16);
  const auto vSat8 = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::U8x16, SimdBinaryOp::SatAdd), {v250, v10}, SsaType::U8x16);
  const auto vSet = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::U8x16, 0), {vSat8, s0xAB}, SsaType::U8x16);
  uint64_t revMask = 0;
  REQUIRE(primec::packSimdShuffleImm({15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0}, revMask));
  const auto vRev = b.op(IrOpcode::SimdShuffle, revMask, {vSet}, SsaType::U8x16);
  b.printI32(b.op(IrOpcode::SextI32, 0, {b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::U8x16, 0), {vRev}, SsaType::U8)}, SsaType::I32));
  b.printI32(b.op(IrOpcode::SextI32, 0, {b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::U8x16, 15), {vRev}, SsaType::U8)}, SsaType::I32));

  const auto zero = b.op(IrOpcode::PushI32, 0, {}, SsaType::I32);
  const ParityRun p = b.runParity("int_ops", zero);
  REQUIRE_MESSAGE(p.vmOk, p.vmErr);
  REQUIRE_MESSAGE(p.built, p.buildError);
  CHECK(p.exitCode == 0);
  CHECK(p.cppOut == p.vmOut);
}

TEST_CASE("optcpp simd load store and fault parity match vm") {
  // Valid aligned store + load
  {
    SsaBuilder b;
    const auto sz = b.op(IrOpcode::PushI64, 32, {}, SsaType::I64);
    const auto ptr = b.op(IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
    const auto v = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {b.op(IrOpcode::PushI32, 99, {}, SsaType::I32)}, SsaType::I32x4);
    b.op(IrOpcode::SimdStore, packMem(SimdLaneType::I32x4, 4), {ptr, v});
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 4), {ptr}, SsaType::I32x4);
    const auto out = b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 2), {loaded}, SsaType::I32);
    const ParityRun p = b.runParity("mem_ok", out);
    REQUIRE_MESSAGE(p.vmOk, p.vmErr);
    REQUIRE_MESSAGE(p.built, p.buildError);
    CHECK(p.vmResult == 99u);
    CHECK(p.exitCode == 99);
  }

  // Null pointer fault parity
  {
    SsaBuilder b;
    const auto ptr = b.cast(b.op(IrOpcode::PushI64, 0, {}, SsaType::I64), SsaType::Ptr);
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 4), {ptr}, SsaType::I32x4);
    const auto out = b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {loaded}, SsaType::I32);
    const ParityRun p = b.runParity("mem_null", out);
    CHECK_FALSE(p.vmOk);
    REQUIRE_MESSAGE(p.built, p.buildError);
    CHECK(p.exitCode != 0);
    CHECK(p.vmErr.find("null SIMD memory address") != std::string::npos);
    CHECK(p.cppErr.find("null SIMD memory address") != std::string::npos);
  }

  // Misaligned fault parity
  {
    SsaBuilder b;
    const auto sz = b.op(IrOpcode::PushI64, 32, {}, SsaType::I64);
    const auto ptr = b.op(IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
    const auto badPtr = b.cast(b.op(IrOpcode::AddI64, 0, {b.cast(ptr, SsaType::I64), b.op(IrOpcode::PushI64, 4, {}, SsaType::I64)}, SsaType::I64), SsaType::Ptr);
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 4), {badPtr}, SsaType::I32x4);
    const auto out = b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {loaded}, SsaType::I32);
    const ParityRun p = b.runParity("mem_align", out);
    CHECK_FALSE(p.vmOk);
    REQUIRE_MESSAGE(p.built, p.buildError);
    CHECK(p.exitCode != 0);
    CHECK(p.vmErr.find("misaligned SIMD memory address") != std::string::npos);
    CHECK(p.cppErr.find("misaligned SIMD memory address") != std::string::npos);
  }

  // Out-of-bounds partial overhang fault parity
  {
    SsaBuilder b;
    const auto sz = b.op(IrOpcode::PushI64, 32, {}, SsaType::I64);
    const auto ptr = b.op(IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
    const auto badPtr = b.cast(b.op(IrOpcode::AddI64, 0, {b.cast(ptr, SsaType::I64), b.op(IrOpcode::PushI64, 24, {}, SsaType::I64)}, SsaType::I64), SsaType::Ptr);
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 3), {badPtr}, SsaType::I32x4);
    const auto out = b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {loaded}, SsaType::I32);
    const ParityRun p = b.runParity("mem_oob", out);
    CHECK_FALSE(p.vmOk);
    REQUIRE_MESSAGE(p.built, p.buildError);
    CHECK(p.exitCode != 0);
    CHECK(p.vmErr.find("out of bounds") != std::string::npos);
    CHECK(p.cppErr.find("out of bounds") != std::string::npos);
  }
}

TEST_CASE("optcpp simd preamble omitted for non-simd modules") {
  SsaModule ssa;
  ssa.entryIndex = 0;
  SsaFunction fn;
  fn.name = "/main";
  fn.returnType = SsaType::I32;
  SsaBlock entry;
  const auto val = fn.addValue(SsaType::I32, false, 0, 0);
  entry.instructions.push_back({SsaInstructionKind::Op, IrOpcode::PushI32, 0, 0, false, {}, val});
  entry.terminator.kind = SsaTerminatorKind::Ret;
  entry.terminator.value = val;
  fn.blocks.push_back(entry);
  ssa.functions.push_back(fn);

  std::string source;
  std::string error;
  REQUIRE_MESSAGE(primec::IrToOptCppEmitter().emitSsaSource(ssa, source, error), error);
  CHECK(source.find("PsSimd128") == std::string::npos);
}

TEST_SUITE_END();
