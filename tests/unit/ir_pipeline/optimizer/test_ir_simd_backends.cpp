#include "primec/backend/NativeEmitter.h"
#include "primec/backend/WasmEmitter.h"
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
#include <sys/stat.h>
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.simd_backends");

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
  const std::filesystem::path path = primec::testing::testScratchPath("simd_backends/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

int decodeExitCode(int rawStatus) {
#if defined(__unix__) || defined(__APPLE__)
  return WIFEXITED(rawStatus) ? WEXITSTATUS(rawStatus) : -1;
#else
  return rawStatus;
#endif
}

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

  void printI32(SsaValueId val) {
    op(IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {val});
  }

  void printF32Bits(SsaValueId f32Val) {
    printI32(cast(f32Val, SsaType::I32));
  }

  void finish(SsaValueId retVal) {
    block.terminator.kind = SsaTerminatorKind::Ret;
    block.terminator.value = retVal;
    fn.blocks.push_back(std::move(block));
    ssa.functions.push_back(std::move(fn));
    ssa.entryIndex = 0;

    IrFunction stubFn;
    stubFn.name = "/main";
    stubFn.instructions.push_back({IrOpcode::ReturnVoid, 0});
    psir.functions.push_back(std::move(stubFn));
    psir.entryIndex = 0;
  }
};

struct ParityResult {
  bool vmOk = false;
  uint64_t vmRet = 0;
  std::string vmOut;
  std::string vmErr;

  bool arm64Ran = false;
  int arm64Exit = -1;
  std::string arm64Out;
  std::string arm64Err;
  std::string arm64BuildError;

  bool wasmRan = false;
  int wasmExit = -1;
  std::string wasmOut;
  std::string wasmErr;
  std::string wasmBuildError;
};

bool hasNode() {
  return std::filesystem::exists("/opt/homebrew/bin/node");
}

void writeBytes(const std::filesystem::path &path, const std::vector<uint8_t> &bytes) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  REQUIRE(file.good());
  file.write(reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
  REQUIRE(file.good());
}

void writeText(const std::filesystem::path &path, const std::string &text) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  REQUIRE(file.good());
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  REQUIRE(file.good());
}

ParityResult runAllBackends(const std::string &name,
                            const SsaModule &ssa,
                            const IrModule &psir,
                            bool expectVerify = true) {
  ParityResult res;
  std::string error;
  if (expectVerify) {
    REQUIRE_MESSAGE(primec::verifySsaModule(ssa, error), error);
  }

  // 1. VM reference
  primec::Vm vm;
  CapturedOutput vmCap;
  vm.setOutputSink({&collectOutput, &vmCap});
  res.vmOk = vm.executeSsa(ssa, psir, res.vmRet, res.vmErr, {}, {});
  res.vmOut = std::move(vmCap.out);

  // 2. ARM64 NEON native Mach-O (macOS ARM64)
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  {
    const auto exePath = scratch(name + "_arm64");
    primec::NativeEmitter emitter;
    primec::NativeEmitterOptions opts;
    opts.ssa = &ssa;
    if (emitter.emitExecutable(psir, exePath.string(), res.arm64BuildError, nullptr, opts)) {
      ::chmod(exePath.c_str(), 0755);
      const auto outPath = scratch(name + "_arm64.stdout");
      const auto errPath = scratch(name + "_arm64.stderr");
      const std::string cmd = "'" + exePath.string() + "' >'" + outPath.string() + "' 2>'" +
                              errPath.string() + "'";
      const int raw = std::system(cmd.c_str());
      res.arm64Exit = decodeExitCode(raw);
      res.arm64Out = readText(outPath);
      res.arm64Err = readText(errPath);
      res.arm64Ran = true;
    }
  }
#endif

  // 3. Wasm SIMD128 via /opt/homebrew/bin/node
  if (hasNode()) {
    primec::WasmEmitter wasmEmitter;
    wasmEmitter.browserProfile = false;
    std::vector<uint8_t> wasmBytes;
    if (wasmEmitter.emitSsaModule(ssa, wasmBytes, res.wasmBuildError)) {
      const auto wasmPath = scratch(name + ".wasm");
      const auto runnerPath = scratch(name + ".mjs");
      writeBytes(wasmPath, wasmBytes);
      const std::string runner =
          "import fs from 'node:fs';\n"
          "import { WASI } from 'node:wasi';\n"
          "const wasi = new WASI({ version: 'preview1', args: ['prog'], env: {}, returnOnExit: true });\n"
          "class ProgramExit { constructor(code) { this.code = code; } }\n"
          "const imports = wasi.getImportObject();\n"
          "imports.wasi_snapshot_preview1.proc_exit = (code) => { throw new ProgramExit(code); };\n"
          "const bytes = fs.readFileSync(process.argv[2]);\n"
          "const mod = new WebAssembly.Module(bytes);\n"
          "const inst = new WebAssembly.Instance(mod, imports);\n"
          "if (inst.exports.memory) wasi.initialize(inst);\n"
          "try {\n"
          "  const rc = inst.exports.main();\n"
          "  process.exitCode = rc === undefined ? 0 : Number(BigInt.asUintN(8, BigInt(rc)));\n"
          "} catch (e) {\n"
          "  if (!(e instanceof ProgramExit)) { console.error('unexpected ' + e); process.exit(99); }\n"
          "  process.exitCode = e.code;\n"
          "}\n";
      writeText(runnerPath, runner);
      const auto outPath = scratch(name + "_wasm.stdout");
      const auto errPath = scratch(name + "_wasm.stderr");
      const std::string cmd = "'/opt/homebrew/bin/node' '" + runnerPath.string() + "' '" +
                              wasmPath.string() + "' >'" + outPath.string() + "' 2>'" +
                              errPath.string() + "'";
      const int raw = std::system(cmd.c_str());
      res.wasmExit = decodeExitCode(raw);
      res.wasmOut = readText(outPath);
      res.wasmErr = readText(errPath);
      res.wasmRan = true;
    }
  }
  return res;
}

} // namespace

TEST_CASE("simd backends f32x4 arithmetic rounding canonical nan signed zero and fma") {
  SsaBuilder b;
  const uint32_t nonCanonNan = 0x7FC12345u;
  const float onePlusEps = std::bit_cast<float>(0x3F800001u); // 1 + 2^-23

  const auto fPosZero = b.op(IrOpcode::PushF32, f32Bits(0.0f), {}, SsaType::F32);
  const auto fNegZero = b.op(IrOpcode::PushF32, 0x80000000u, {}, SsaType::F32);
  const auto fNan = b.op(IrOpcode::PushF32, nonCanonNan, {}, SsaType::F32);
  const auto fOne = b.op(IrOpcode::PushF32, f32Bits(1.0f), {}, SsaType::F32);
  const auto fHalf = b.op(IrOpcode::PushF32, f32Bits(2.5f), {}, SsaType::F32);
  const auto fThreeHalf = b.op(IrOpcode::PushF32, f32Bits(3.5f), {}, SsaType::F32);
  const auto fNegFrac = b.op(IrOpcode::PushF32, f32Bits(-1.5f), {}, SsaType::F32);
  const auto fEps = b.op(IrOpcode::PushF32, f32Bits(onePlusEps), {}, SsaType::F32);
  const auto fNegOne = b.op(IrOpcode::PushF32, f32Bits(-1.0f), {}, SsaType::F32);

  // Build vector A = [+0.0, -0.0, nonCanonNaN, 2.5]
  auto va = b.op(IrOpcode::SimdSplat,
                 primec::packSimdLaneTypeImm(SimdLaneType::F32x4),
                 {fPosZero},
                 SsaType::F32x4);
  va = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 1), {va, fNegZero}, SsaType::F32x4);
  va = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 2), {va, fNan}, SsaType::F32x4);
  va = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 3), {va, fHalf}, SsaType::F32x4);

  // Build vector B = [-0.0, +0.0, 1.0, 3.5]
  auto vb = b.op(IrOpcode::SimdSplat,
                 primec::packSimdLaneTypeImm(SimdLaneType::F32x4),
                 {fNegZero},
                 SsaType::F32x4);
  vb = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 1), {vb, fPosZero}, SsaType::F32x4);
  vb = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 2), {vb, fOne}, SsaType::F32x4);
  vb = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 3), {vb, fThreeHalf}, SsaType::F32x4);

  const auto vmin = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::F32x4, SimdBinaryOp::Min), {va, vb}, SsaType::F32x4);
  const auto vmax = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::F32x4, SimdBinaryOp::Max), {va, vb}, SsaType::F32x4);
  for (uint8_t lane = 0; lane < 4; ++lane) {
    b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, lane), {vmin}, SsaType::F32));
    b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, lane), {vmax}, SsaType::F32));
  }

  // Unary rounding & sqrt on [2.5, 3.5, -1.5, nonCanonNaN]
  auto vr = b.op(IrOpcode::SimdSplat,
                 primec::packSimdLaneTypeImm(SimdLaneType::F32x4),
                 {fHalf},
                 SsaType::F32x4);
  vr = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 1), {vr, fThreeHalf}, SsaType::F32x4);
  vr = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 2), {vr, fNegFrac}, SsaType::F32x4);
  vr = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::F32x4, 3), {vr, fNan}, SsaType::F32x4);
  for (const auto uop : {SimdUnaryOp::Neg, SimdUnaryOp::Abs, SimdUnaryOp::Sqrt,
                         SimdUnaryOp::Floor, SimdUnaryOp::Ceil, SimdUnaryOp::Trunc,
                         SimdUnaryOp::Nearest}) {
    const auto out = b.op(IrOpcode::SimdUnary, packUnary(SimdLaneType::F32x4, uop), {vr}, SsaType::F32x4);
    for (uint8_t lane = 0; lane < 4; ++lane) {
      b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, lane), {out}, SsaType::F32));
    }
  }

  // Single-rounded FMA & FNMA
  const auto veps = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {fEps}, SsaType::F32x4);
  const auto vc = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::F32x4), {fNegOne}, SsaType::F32x4);
  const auto vfma = b.op(IrOpcode::SimdTernary, packTernary(SimdLaneType::F32x4, SimdTernaryOp::Fma), {veps, veps, vc}, SsaType::F32x4);
  const auto vfnma = b.op(IrOpcode::SimdTernary, packTernary(SimdLaneType::F32x4, SimdTernaryOp::Fnma), {veps, veps, vc}, SsaType::F32x4);
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 0), {vfma}, SsaType::F32));
  b.printF32Bits(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::F32x4, 0), {vfnma}, SsaType::F32));

  b.finish(b.op(IrOpcode::PushI32, 0, {}, SsaType::I32));
  const auto res = runAllBackends("f32x4_parity", b.ssa, b.psir);
  REQUIRE_MESSAGE(res.vmOk, res.vmErr);
  CHECK(res.vmRet == 0);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  REQUIRE_MESSAGE(res.arm64Ran, res.arm64BuildError);
  CHECK(res.arm64Exit == 0);
  CHECK(res.arm64Out == res.vmOut);
#endif
  if (hasNode()) {
    REQUIRE_MESSAGE(res.wasmRan, res.wasmBuildError);
    CHECK(res.wasmExit == 0);
    CHECK(res.wasmOut == res.vmOut);
  }
}

TEST_CASE("simd backends int wrapping saturating shifts bitwise cmp select shuffle") {
  SsaBuilder b;
  const int32_t i32Min = std::numeric_limits<int32_t>::min();
  const int32_t i32Max = std::numeric_limits<int32_t>::max();
  const auto cMin32 = b.op(IrOpcode::PushI32, static_cast<uint64_t>(static_cast<int64_t>(i32Min)), {}, SsaType::I32);
  const auto cMax32 = b.op(IrOpcode::PushI32, static_cast<uint64_t>(i32Max), {}, SsaType::I32);
  const auto cOne32 = b.op(IrOpcode::PushI32, 1, {}, SsaType::I32);
  const auto cShift35 = b.op(IrOpcode::PushI32, 35, {}, SsaType::I32);

  auto va32 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {cMin32}, SsaType::I32x4);
  va32 = b.op(IrOpcode::SimdReplaceLane, packLane(SimdLaneType::I32x4, 1), {va32, cMax32}, SsaType::I32x4);
  const auto vb32 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {cOne32}, SsaType::I32x4);
  const auto vsh32 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {cShift35}, SsaType::I32x4);

  for (const auto uop : {SimdUnaryOp::Neg, SimdUnaryOp::Abs, SimdUnaryOp::SatNeg, SimdUnaryOp::SatAbs, SimdUnaryOp::Not}) {
    const auto out = b.op(IrOpcode::SimdUnary, packUnary(SimdLaneType::I32x4, uop), {va32}, SsaType::I32x4);
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {out}, SsaType::I32));
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 1), {out}, SsaType::I32));
  }
  for (const auto bop : {SimdBinaryOp::Add, SimdBinaryOp::Sub, SimdBinaryOp::Mul,
                         SimdBinaryOp::SatAdd, SimdBinaryOp::SatSub,
                         SimdBinaryOp::Min, SimdBinaryOp::Max,
                         SimdBinaryOp::And, SimdBinaryOp::Or, SimdBinaryOp::Xor, SimdBinaryOp::AndNot}) {
    const auto out = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::I32x4, bop), {va32, vb32}, SsaType::I32x4);
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {out}, SsaType::I32));
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 1), {out}, SsaType::I32));
  }
  for (const auto sop : {SimdBinaryOp::Shl, SimdBinaryOp::ShrS, SimdBinaryOp::ShrU}) {
    const auto out = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::I32x4, sop), {va32, vsh32}, SsaType::I32x4);
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {out}, SsaType::I32));
  }

  // Cmp + Select + Shuffle
  const auto mask = b.op(IrOpcode::SimdCmp, packCmp(SimdLaneType::I32x4, SimdCmpOp::Gt), {va32, vb32}, SsaType::I32x4);
  const auto sel = b.op(IrOpcode::SimdSelect, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {va32, vb32, mask}, SsaType::I32x4);
  uint64_t revMask = 0;
  REQUIRE(primec::packSimdShuffleImm({15, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0}, revMask));
  const auto shuf = b.op(IrOpcode::SimdShuffle, revMask, {sel}, SsaType::I32x4);
  for (uint8_t lane = 0; lane < 4; ++lane) {
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, lane), {shuf}, SsaType::I32));
  }

  // i16x8 saturating add/sub & u8x16 wrapping mul + saturating sub
  const auto cMax16 = b.op(IrOpcode::PushI32, 32767, {}, SsaType::I32);
  const auto cTwo = b.op(IrOpcode::PushI32, 2, {}, SsaType::I32);
  const auto va16 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I16x8), {cMax16}, SsaType::I16x8);
  const auto vb16 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I16x8), {cTwo}, SsaType::I16x8);
  const auto sat16 = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::I16x8, SimdBinaryOp::SatAdd), {va16, vb16}, SsaType::I16x8);
  b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I16x8, 0), {sat16}, SsaType::I32));

  const auto c200 = b.op(IrOpcode::PushI32, 200, {}, SsaType::I32);
  const auto c3u = b.op(IrOpcode::PushI32, 3, {}, SsaType::I32);
  const auto va8 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::U8x16), {b.cast(c200, SsaType::U8)}, SsaType::U8x16);
  const auto vb8 = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::U8x16), {b.cast(c3u, SsaType::U8)}, SsaType::U8x16);
  const auto mul8 = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::U8x16, SimdBinaryOp::Mul), {va8, vb8}, SsaType::U8x16);
  const auto sat8 = b.op(IrOpcode::SimdBinary, packBinary(SimdLaneType::U8x16, SimdBinaryOp::SatSub), {vb8, va8}, SsaType::U8x16);
  b.printI32(b.cast(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::U8x16, 0), {mul8}, SsaType::U8), SsaType::I32));
  b.printI32(b.cast(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::U8x16, 0), {sat8}, SsaType::U8), SsaType::I32));

  b.finish(b.op(IrOpcode::PushI32, 0, {}, SsaType::I32));
  const auto res = runAllBackends("int_parity", b.ssa, b.psir);
  REQUIRE_MESSAGE(res.vmOk, res.vmErr);
  CHECK(res.vmRet == 0);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  REQUIRE_MESSAGE(res.arm64Ran, res.arm64BuildError);
  CHECK(res.arm64Exit == 0);
  CHECK(res.arm64Out == res.vmOut);
#endif
  if (hasNode()) {
    REQUIRE_MESSAGE(res.wasmRan, res.wasmBuildError);
    CHECK(res.wasmExit == 0);
    CHECK(res.wasmOut == res.vmOut);
  }
}

TEST_CASE("simd backends load store aligned unaligned and fault parity") {
  // Valid aligned and unaligned store+load
  {
    SsaBuilder b;
    const auto sz = b.op(IrOpcode::PushI64, 32, {}, SsaType::I64);
    const auto ptr = b.op(IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
    const auto c42 = b.op(IrOpcode::PushI32, 42, {}, SsaType::I32);
    const auto v = b.op(IrOpcode::SimdSplat, primec::packSimdLaneTypeImm(SimdLaneType::I32x4), {c42}, SsaType::I32x4);
    b.op(IrOpcode::SimdStore, packMem(SimdLaneType::I32x4, 4), {ptr, v});
    const auto off1 = b.op(IrOpcode::PushI64, 1, {}, SsaType::I64);
    const auto ptrUnaligned = b.op(IrOpcode::AddI64, 0, {b.cast(ptr, SsaType::I64), off1}, SsaType::I64);
    b.op(IrOpcode::SimdStore, packMem(SimdLaneType::I32x4, 0), {b.cast(ptrUnaligned, SsaType::Ptr), v});
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 0), {b.cast(ptrUnaligned, SsaType::Ptr)}, SsaType::I32x4);
    b.printI32(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 2), {loaded}, SsaType::I32));
    b.finish(b.op(IrOpcode::PushI32, 0, {}, SsaType::I32));

    const auto res = runAllBackends("mem_valid", b.ssa, b.psir);
    REQUIRE_MESSAGE(res.vmOk, res.vmErr);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    REQUIRE_MESSAGE(res.arm64Ran, res.arm64BuildError);
    CHECK(res.arm64Exit == 0);
    CHECK(res.arm64Out == res.vmOut);
#endif
    if (hasNode()) {
      REQUIRE_MESSAGE(res.wasmRan, res.wasmBuildError);
      CHECK(res.wasmExit == 0);
      CHECK(res.wasmOut == res.vmOut);
    }
  }

  // NullPointer fault
  {
    SsaBuilder b;
    const auto zero = b.op(IrOpcode::PushI64, 0, {}, SsaType::I64);
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 4), {b.cast(zero, SsaType::Ptr)}, SsaType::I32x4);
    b.finish(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {loaded}, SsaType::I32));
    const auto res = runAllBackends("mem_fault_null", b.ssa, b.psir);
    CHECK_FALSE(res.vmOk);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    REQUIRE_MESSAGE(res.arm64Ran, res.arm64BuildError);
    CHECK(res.arm64Exit == 3);
#endif
    if (hasNode()) {
      REQUIRE_MESSAGE(res.wasmRan, res.wasmBuildError);
      CHECK(res.wasmExit == 3);
    }
  }

  // Misaligned fault
  {
    SsaBuilder b;
    const auto sz = b.op(IrOpcode::PushI64, 32, {}, SsaType::I64);
    const auto ptr = b.op(IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
    const auto off4 = b.op(IrOpcode::PushI64, 4, {}, SsaType::I64);
    const auto badPtr = b.op(IrOpcode::AddI64, 0, {b.cast(ptr, SsaType::I64), off4}, SsaType::I64);
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 4), {b.cast(badPtr, SsaType::Ptr)}, SsaType::I32x4);
    b.finish(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {loaded}, SsaType::I32));
    const auto res = runAllBackends("mem_fault_misaligned", b.ssa, b.psir);
    CHECK_FALSE(res.vmOk);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    REQUIRE_MESSAGE(res.arm64Ran, res.arm64BuildError);
    CHECK(res.arm64Exit == 3);
#endif
    if (hasNode()) {
      REQUIRE_MESSAGE(res.wasmRan, res.wasmBuildError);
      CHECK(res.wasmExit == 3);
    }
  }

  // OutOfBounds partial overhang fault
  {
    SsaBuilder b;
    const auto sz = b.op(IrOpcode::PushI64, 24, {}, SsaType::I64);
    const auto ptr = b.op(IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
    const auto off16 = b.op(IrOpcode::PushI64, 16, {}, SsaType::I64);
    const auto overhangPtr = b.op(IrOpcode::AddI64, 0, {b.cast(ptr, SsaType::I64), off16}, SsaType::I64);
    const auto loaded = b.op(IrOpcode::SimdLoad, packMem(SimdLaneType::I32x4, 4), {b.cast(overhangPtr, SsaType::Ptr)}, SsaType::I32x4);
    b.finish(b.op(IrOpcode::SimdExtractLane, packLane(SimdLaneType::I32x4, 0), {loaded}, SsaType::I32));
    const auto res = runAllBackends("mem_fault_overhang", b.ssa, b.psir);
    CHECK_FALSE(res.vmOk);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    REQUIRE_MESSAGE(res.arm64Ran, res.arm64BuildError);
    CHECK(res.arm64Exit == 3);
#endif
    if (hasNode()) {
      REQUIRE_MESSAGE(res.wasmRan, res.wasmBuildError);
      CHECK(res.wasmExit == 3);
    }
  }
}

TEST_CASE("simd backends reject simd abi and non-simd wasm unaffected") {
  // Reject SIMD parameter
  {
    SsaModule ssa;
    SsaFunction fn;
    fn.name = "/bad_param";
    fn.parameterTypes = {SsaType::F32x4};
    fn.returnType = SsaType::I32;
    SsaBlock entry;
    entry.params.push_back(fn.addValue(SsaType::F32x4, true, 0, 0));
    entry.terminator.kind = SsaTerminatorKind::Ret;
    entry.terminator.value = fn.addValue(SsaType::I32, false, 0, 0);
    fn.blocks.push_back(std::move(entry));
    ssa.functions.push_back(std::move(fn));
    ssa.entryIndex = 0;

    std::string error;
    std::vector<uint8_t> wasmBytes;
    CHECK_FALSE(primec::WasmEmitter().emitSsaModule(ssa, wasmBytes, error));

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    IrModule psir;
    IrFunction stub;
    stub.name = "/bad_param";
    stub.instructions.push_back({IrOpcode::ReturnVoid, 0});
    psir.functions.push_back(stub);
    psir.entryIndex = 0;
    primec::NativeEmitterOptions opts;
    opts.ssa = &ssa;
    CHECK_FALSE(primec::NativeEmitter().emitExecutable(
        psir, scratch("bad_param").string(), error, nullptr, opts));
#endif
  }

  // Non-SIMD Wasm module contains no SIMD prefix (0xfd) or v128 type (0x7b)
  {
    IrModule mod;
    IrFunction fn;
    fn.name = "/main";
    fn.instructions = {{IrOpcode::PushI32, 7}, {IrOpcode::ReturnI32, 0}};
    mod.functions.push_back(std::move(fn));
    mod.entryIndex = 0;

    std::vector<uint8_t> wasmBytes;
    std::string error;
    REQUIRE_MESSAGE(primec::WasmEmitter().emitModule(mod, wasmBytes, error), error);
    CHECK(std::find(wasmBytes.begin(), wasmBytes.end(), uint8_t{0xfd}) == wasmBytes.end());
    CHECK(std::find(wasmBytes.begin(), wasmBytes.end(), uint8_t{0x7b}) == wasmBytes.end());
  }
}

TEST_SUITE_END();
