#include "primec/backend/ExternalTooling.h"
#include "primec/backend/IrToOptCppEmitter.h"
#include "primec/backend/NativeEmitter.h"
#include "primec/backend/WasmEmitter.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrOptimizer.h"
#include "primec/ir/IrSimd.h"
#include "primec/ir/IrSimdSemantics.h"
#include "primec/ir/ssa/SsaModule.h"
#include "primec/ir/ssa/SsaToPsir.h"
#include "primec/ir/ssa/SsaVerifier.h"
#include "primec/runtime/Vm.h"
#include "primec/support/ProcessRunner.h"
#include "tests/support/TestScratch.h"

#include "third_party/doctest.h"

#include <bit>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/stat.h>
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.ir.simd_vectorize");

namespace {

using primec::IrForeignValueKind;
using primec::IrFunction;
using primec::IrModule;
using primec::IrOpcode;
using primec::IrOptimizationPass;
using primec::IrOptimizationReport;
using primec::IrValidationTarget;
using primec::OptimizationOptions;
using primec::SsaBlock;
using primec::SsaBlockId;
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

size_t countOpcode(const SsaFunction &fn, IrOpcode target) {
  size_t count = 0;
  for (const SsaBlock &b : fn.blocks) {
    for (const SsaInstruction &inst : b.instructions) {
      if (inst.kind == SsaInstructionKind::Op && inst.op == target) {
        ++count;
      }
    }
  }
  return count;
}

size_t countSimdOpcodes(const SsaFunction &fn) {
  size_t count = 0;
  for (const SsaBlock &b : fn.blocks) {
    for (const SsaInstruction &inst : b.instructions) {
      if (inst.kind == SsaInstructionKind::Op && primec::isSimdOpcode(inst.op)) {
        ++count;
      }
    }
  }
  return count;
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

void writeBytes(const std::filesystem::path &path, const std::vector<uint8_t> &bytes) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  REQUIRE(file.good());
  file.write(reinterpret_cast<const char *>(bytes.data()),
             static_cast<std::streamsize>(bytes.size()));
  REQUIRE(file.good());
}

void writeText(const std::filesystem::path &path, const std::string &text) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  REQUIRE(file.good());
  file.write(text.data(), static_cast<std::streamsize>(text.size()));
  REQUIRE(file.good());
}

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("simd_vectorize/" + name);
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

bool hasNode() {
  return std::filesystem::exists("/opt/homebrew/bin/node");
}

IrModule makeStubPsir(const std::string &entryName = "/main") {
  IrModule psir;
  IrFunction fn;
  fn.name = entryName;
  fn.instructions.push_back({IrOpcode::ReturnVoid, 0});
  psir.functions.push_back(std::move(fn));
  psir.entryIndex = 0;
  return psir;
}

struct BackendResult {
  bool vmOk = false;
  uint64_t vmRet = 0;
  std::string vmOut;
  std::string vmErr;

  bool optCppRan = false;
  int optCppExit = -1;
  std::string optCppOut;
  std::string optCppError;

  bool arm64Ran = false;
  int arm64Exit = -1;
  std::string arm64Out;
  std::string arm64Error;

  bool wasmRan = false;
  int wasmExit = -1;
  std::string wasmOut;
  std::string wasmError;
};

BackendResult runBackends(const std::string &name,
                          const SsaModule &ssa,
                          bool runNativeAndWasm) {
  BackendResult res;
  std::string error;
  REQUIRE_MESSAGE(primec::verifySsaModule(ssa, error), error);

  const IrModule psir = makeStubPsir(ssa.functions[0].name);

  // 1. VM
  primec::Vm vm;
  CapturedOutput vmCap;
  vm.setOutputSink({&collectOutput, &vmCap});
  res.vmOk = vm.executeSsa(ssa, psir, res.vmRet, res.vmErr, {}, {});
  res.vmOut = std::move(vmCap.out);

  // 2. optcpp
  {
    std::string source;
    if (primec::IrToOptCppEmitter().emitSsaSource(ssa, source, res.optCppError)) {
      const auto cppPath = scratch(name + ".cpp");
      const auto binPath = scratch(name + ".optcpp");
      writeText(cppPath, source);
      if (primec::compileCppExecutableOptimized(
              primec::systemProcessRunner(), cppPath, binPath, 1)) {
        const auto outPath = scratch(name + ".optcpp.out");
        const auto errPath = scratch(name + ".optcpp.err");
        const std::string cmd = "'" + binPath.string() + "' >'" + outPath.string() + "' 2>'" +
                                errPath.string() + "'";
        res.optCppExit = decodeExitCode(std::system(cmd.c_str()));
        res.optCppOut = readText(outPath);
        res.optCppRan = true;
      } else {
        res.optCppError = "host compiler failed on " + cppPath.string();
      }
    }
  }

  if (!runNativeAndWasm) {
    return res;
  }

  // 3. ARM64 NEON native Mach-O
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  {
    const auto exePath = scratch(name + ".arm64");
    primec::NativeEmitter emitter;
    primec::NativeEmitterOptions opts;
    opts.ssa = &ssa;
    if (emitter.emitExecutable(psir, exePath.string(), res.arm64Error, nullptr, opts)) {
      ::chmod(exePath.c_str(), 0755);
      const auto outPath = scratch(name + ".arm64.out");
      const auto errPath = scratch(name + ".arm64.err");
      const std::string cmd = "'" + exePath.string() + "' >'" + outPath.string() + "' 2>'" +
                              errPath.string() + "'";
      res.arm64Exit = decodeExitCode(std::system(cmd.c_str()));
      res.arm64Out = readText(outPath);
      res.arm64Ran = true;
    }
  }
#endif

  // 4. Wasm SIMD128 via node
  if (hasNode()) {
    primec::WasmEmitter wasmEmitter;
    wasmEmitter.browserProfile = false;
    std::vector<uint8_t> wasmBytes;
    if (wasmEmitter.emitSsaModule(ssa, wasmBytes, res.wasmError)) {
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
      const auto outPath = scratch(name + ".wasm.out");
      const auto errPath = scratch(name + ".wasm.err");
      const std::string cmd = "'/opt/homebrew/bin/node' '" + runnerPath.string() + "' '" +
                              wasmPath.string() + "' >'" + outPath.string() + "' 2>'" +
                              errPath.string() + "'";
      res.wasmExit = decodeExitCode(std::system(cmd.c_str()));
      res.wasmOut = readText(outPath);
      res.wasmRan = true;
    }
  }
  return res;
}

SsaValueId addOp(SsaFunction &fn,
                 SsaBlock &block,
                 IrOpcode op,
                 uint64_t imm,
                 std::vector<SsaValueId> operands,
                 SsaType resultType = SsaType::Void) {
  SsaValueId id = primec::SsaNoValue;
  if (resultType != SsaType::Void) {
    id = fn.addValue(resultType, false, 0, static_cast<uint32_t>(block.instructions.size()));
  }
  block.instructions.push_back(
      SsaInstruction{SsaInstructionKind::Op, op, imm, 0, false, std::move(operands), id});
  return id;
}

SsaValueId addCast(SsaFunction &fn, SsaBlock &block, SsaValueId operand, SsaType toType) {
  const SsaValueId id =
      fn.addValue(toType, false, 0, static_cast<uint32_t>(block.instructions.size()));
  block.instructions.push_back(
      SsaInstruction{SsaInstructionKind::Cast, IrOpcode::PushI32, 0, 0, false, {operand}, id});
  return id;
}

void rebuildValueTable(SsaFunction &fn) {
  for (size_t b = 0; b < fn.blocks.size(); ++b) {
    auto &block = fn.blocks[b];
    for (size_t p = 0; p < block.params.size(); ++p) {
      auto &v = fn.values[block.params[p]];
      v.isBlockParam = true;
      v.block = static_cast<SsaBlockId>(b);
      v.index = static_cast<uint32_t>(p);
    }
    for (size_t i = 0; i < block.instructions.size(); ++i) {
      const SsaValueId id = block.instructions[i].result;
      if (id != primec::SsaNoValue) {
        auto &v = fn.values[id];
        v.isBlockParam = false;
        v.block = static_cast<SsaBlockId>(b);
        v.index = static_cast<uint32_t>(i);
      }
    }
  }
}

SsaModule makeSlpI32Module() {
  SsaModule mod;
  SsaFunction fn;
  fn.name = "/main";
  fn.returnType = SsaType::I32;
  SsaBlock b;
  const auto a0 = addOp(fn, b, IrOpcode::PushI32, 10, {}, SsaType::I32);
  const auto a1 = addOp(fn, b, IrOpcode::PushI32, 20, {}, SsaType::I32);
  const auto a2 = addOp(fn, b, IrOpcode::PushI32, 30, {}, SsaType::I32);
  const auto a3 = addOp(fn, b, IrOpcode::PushI32, 40, {}, SsaType::I32);
  const auto c0 = addOp(fn, b, IrOpcode::PushI32, 1, {}, SsaType::I32);
  const auto c1 = addOp(fn, b, IrOpcode::PushI32, 2, {}, SsaType::I32);
  const auto c2 = addOp(fn, b, IrOpcode::PushI32, 3, {}, SsaType::I32);
  const auto c3 = addOp(fn, b, IrOpcode::PushI32, 4, {}, SsaType::I32);
  const auto r0 = addOp(fn, b, IrOpcode::AddI32, 0, {a0, c0}, SsaType::I32);
  const auto r1 = addOp(fn, b, IrOpcode::AddI32, 0, {a1, c1}, SsaType::I32);
  const auto r2 = addOp(fn, b, IrOpcode::AddI32, 0, {a2, c2}, SsaType::I32);
  const auto r3 = addOp(fn, b, IrOpcode::AddI32, 0, {a3, c3}, SsaType::I32);
  addOp(fn, b, IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {r0});
  addOp(fn, b, IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {r1});
  addOp(fn, b, IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {r2});
  addOp(fn, b, IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {r3});
  const auto ret = addOp(fn, b, IrOpcode::PushI32, 0, {}, SsaType::I32);
  b.terminator.kind = SsaTerminatorKind::Ret;
  b.terminator.value = ret;
  fn.blocks.push_back(std::move(b));
  rebuildValueTable(fn);
  mod.functions.push_back(std::move(fn));
  mod.entryIndex = 0;
  return mod;
}

SsaModule makeSlpF32Module() {
  SsaModule mod;
  SsaFunction fn;
  fn.name = "/main";
  fn.returnType = SsaType::I32;
  SsaBlock b;
  const auto a0 = addOp(fn, b, IrOpcode::PushF32, f32Bits(1.5f), {}, SsaType::F32);
  const auto a1 = addOp(fn, b, IrOpcode::PushF32, f32Bits(2.5f), {}, SsaType::F32);
  const auto a2 = addOp(fn, b, IrOpcode::PushF32, f32Bits(-0.0f), {}, SsaType::F32);
  const auto a3 = addOp(fn, b, IrOpcode::PushF32, 0x7FC00000u, {}, SsaType::F32);
  const auto c0 = addOp(fn, b, IrOpcode::PushF32, f32Bits(0.5f), {}, SsaType::F32);
  const auto c1 = addOp(fn, b, IrOpcode::PushF32, f32Bits(3.5f), {}, SsaType::F32);
  const auto c2 = addOp(fn, b, IrOpcode::PushF32, f32Bits(0.0f), {}, SsaType::F32);
  const auto c3 = addOp(fn, b, IrOpcode::PushF32, f32Bits(1.0f), {}, SsaType::F32);
  const auto r0 = addOp(fn, b, IrOpcode::AddF32, 0, {a0, c0}, SsaType::F32);
  const auto r1 = addOp(fn, b, IrOpcode::AddF32, 0, {a1, c1}, SsaType::F32);
  const auto r2 = addOp(fn, b, IrOpcode::AddF32, 0, {a2, c2}, SsaType::F32);
  const auto r3 = addOp(fn, b, IrOpcode::AddF32, 0, {a3, c3}, SsaType::F32);
  for (const SsaValueId r : {r0, r1, r2, r3}) {
    const auto bits = addCast(fn, b, r, SsaType::I32);
    addOp(fn, b, IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {bits});
  }
  const auto ret = addOp(fn, b, IrOpcode::PushI32, 0, {}, SsaType::I32);
  b.terminator.kind = SsaTerminatorKind::Ret;
  b.terminator.value = ret;
  fn.blocks.push_back(std::move(b));
  rebuildValueTable(fn);
  mod.functions.push_back(std::move(fn));
  mod.entryIndex = 0;
  return mod;
}

// Unit-stride loop over HeapAllocBytes i32 buffers of length `len` (e.g. 10 -> 2 vec + 2 scalar).
SsaModule makeElementwiseLoopModule(uint64_t len, bool aliasDstWithParam) {
  SsaModule mod;
  SsaFunction fn;
  fn.name = "/main";
  fn.returnType = SsaType::I32;
  if (aliasDstWithParam) {
    fn.parameterTypes = {SsaType::Ptr};
  }
  fn.blocks.resize(5);

  const uint64_t i32Kind = static_cast<uint64_t>(IrForeignValueKind::I32);
  const uint64_t bytes = len * 4;
  auto &entry = fn.blocks[0];
  SsaValueId paramDst = primec::SsaNoValue;
  if (aliasDstWithParam) {
    paramDst = fn.addValue(SsaType::Ptr, true, 0, 0);
    entry.params.push_back(paramDst);
  }
  const auto sz = addOp(fn, entry, IrOpcode::PushI64, bytes, {}, SsaType::I64);
  const auto baseDst =
      aliasDstWithParam ? paramDst : addOp(fn, entry, IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
  const auto baseA = addOp(fn, entry, IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
  const auto baseB = addOp(fn, entry, IrOpcode::HeapAllocBytes, 0, {sz}, SsaType::Ptr);
  const auto four = addOp(fn, entry, IrOpcode::PushI64, 4, {}, SsaType::I64);

  // Initialize buffers A and B directly.
  for (uint64_t i = 0; i < len; ++i) {
    const auto idx = addOp(fn, entry, IrOpcode::PushI64, i, {}, SsaType::I64);
    const auto off = addOp(fn, entry, IrOpcode::MulI64, 0, {idx, four}, SsaType::I64);
    const auto aI = addCast(fn, entry, baseA, SsaType::I64);
    const auto aAddr = addCast(fn, entry, addOp(fn, entry, IrOpcode::AddI64, 0, {aI, off}, SsaType::I64), SsaType::Ptr);
    const auto valA = addOp(fn, entry, IrOpcode::PushI32, i + 1, {}, SsaType::I32);
    addOp(fn, entry, IrOpcode::StoreWidth, i32Kind, {aAddr, valA}, SsaType::I32);

    const auto bI = addCast(fn, entry, baseB, SsaType::I64);
    const auto bAddr = addCast(fn, entry, addOp(fn, entry, IrOpcode::AddI64, 0, {bI, off}, SsaType::I64), SsaType::Ptr);
    const auto valB = addOp(fn, entry, IrOpcode::PushI32, (i + 1) * 10, {}, SsaType::I32);
    addOp(fn, entry, IrOpcode::StoreWidth, i32Kind, {bAddr, valB}, SsaType::I32);
  }
  const auto lenVal = addOp(fn, entry, IrOpcode::PushI64, len, {}, SsaType::I64);
  const auto zero = addOp(fn, entry, IrOpcode::PushI64, 0, {}, SsaType::I64);
  entry.terminator.kind = SsaTerminatorKind::Br;
  entry.terminator.onTrue = {1, {zero}};

  // Header b1(i): i < len -> b2 else b3
  auto &header = fn.blocks[1];
  const auto iv = fn.addValue(SsaType::I64, true, 1, 0);
  header.params.push_back(iv);
  const auto cond = addOp(fn, header, IrOpcode::CmpLtI64, 0, {iv, lenVal}, SsaType::Bool);
  header.terminator.kind = SsaTerminatorKind::CondBr;
  header.terminator.value = cond;
  header.terminator.onTrue = {2, {}};
  header.terminator.onFalse = {3, {}};

  // Body b2: dst[i] = a[i] + b[i]; i = i + 1; br b1(i)
  auto &body = fn.blocks[2];
  const auto c4 = addOp(fn, body, IrOpcode::PushI64, 4, {}, SsaType::I64);
  const auto off = addOp(fn, body, IrOpcode::MulI64, 0, {iv, c4}, SsaType::I64);
  const auto pA = addCast(fn, body, addOp(fn, body, IrOpcode::AddI64, 0, {addCast(fn, body, baseA, SsaType::I64), off}, SsaType::I64), SsaType::Ptr);
  const auto pB = addCast(fn, body, addOp(fn, body, IrOpcode::AddI64, 0, {addCast(fn, body, baseB, SsaType::I64), off}, SsaType::I64), SsaType::Ptr);
  const auto pD = addCast(fn, body, addOp(fn, body, IrOpcode::AddI64, 0, {addCast(fn, body, baseDst, SsaType::I64), off}, SsaType::I64), SsaType::Ptr);
  const auto va = addOp(fn, body, IrOpcode::LoadWidth, i32Kind, {pA}, SsaType::I32);
  const auto vb = addOp(fn, body, IrOpcode::LoadWidth, i32Kind, {pB}, SsaType::I32);
  const auto sum = addOp(fn, body, IrOpcode::AddI32, 0, {va, vb}, SsaType::I32);
  addOp(fn, body, IrOpcode::StoreWidth, i32Kind, {pD, sum}, SsaType::I32);
  const auto one = addOp(fn, body, IrOpcode::PushI64, 1, {}, SsaType::I64);
  const auto ivNext = addOp(fn, body, IrOpcode::AddI64, 0, {iv, one}, SsaType::I64);
  body.terminator.kind = SsaTerminatorKind::Br;
  body.terminator.onTrue = {1, {ivNext}};

  // Exit b3: print all dst[i] and free buffers
  auto &exit = fn.blocks[3];
  for (uint64_t i = 0; i < len; ++i) {
    const auto idx = addOp(fn, exit, IrOpcode::PushI64, i, {}, SsaType::I64);
    const auto pOff = addOp(fn, exit, IrOpcode::MulI64, 0, {idx, four}, SsaType::I64);
    const auto pD = addCast(fn, exit, addOp(fn, exit, IrOpcode::AddI64, 0, {addCast(fn, exit, baseDst, SsaType::I64), pOff}, SsaType::I64), SsaType::Ptr);
    const auto v = addOp(fn, exit, IrOpcode::LoadWidth, i32Kind, {pD}, SsaType::I32);
    addOp(fn, exit, IrOpcode::PrintI32, primec::encodePrintFlags(true, false), {v});
  }
  if (!aliasDstWithParam) {
    addOp(fn, exit, IrOpcode::HeapFree, 0, {baseDst});
  }
  addOp(fn, exit, IrOpcode::HeapFree, 0, {baseA});
  addOp(fn, exit, IrOpcode::HeapFree, 0, {baseB});
  const auto ret = addOp(fn, exit, IrOpcode::PushI32, 0, {}, SsaType::I32);
  exit.terminator.kind = SsaTerminatorKind::Ret;
  exit.terminator.value = ret;

  // Remove unused placeholder b4.
  fn.blocks.resize(4);
  rebuildValueTable(fn);
  mod.functions.push_back(std::move(fn));
  mod.entryIndex = 0;
  return mod;
}

} // namespace

TEST_CASE("simd-vectorize manifest registration is -O3 native only") {
  const auto &registry = primec::irOptimizationPasses();
  bool found = false;
  for (const IrOptimizationPass &pass : registry) {
    if (pass.info.name == "simd-vectorize") {
      found = true;
      CHECK(pass.info.defaultFromLevel == 3);
      CHECK(pass.info.targets == primec::irValidationTargetBit(IrValidationTarget::Native));
      CHECK(pass.runSsa != nullptr);
    }
  }
  REQUIRE(found);

  std::vector<size_t> selected;
  std::string error;
  const auto isSelected = [&]() {
    for (const size_t idx : selected) {
      if (registry[idx].info.name == "simd-vectorize") {
        return true;
      }
    }
    return false;
  };

  OptimizationOptions opts;
  opts.level = 2;
  REQUIRE(primec::selectIrOptimizationPasses(registry, opts, IrValidationTarget::Native, selected, error));
  CHECK_FALSE(isSelected());

  opts.level = 3;
  REQUIRE(primec::selectIrOptimizationPasses(registry, opts, IrValidationTarget::Wasm, selected, error));
  CHECK_FALSE(isSelected());
  REQUIRE(primec::selectIrOptimizationPasses(registry, opts, IrValidationTarget::Vm, selected, error));
  CHECK_FALSE(isSelected());
  REQUIRE(primec::selectIrOptimizationPasses(registry, opts, IrValidationTarget::Native, selected, error));
  CHECK(isSelected());

  // Explicit opt-in via --opt-pass simd-vectorize works on Native even at -O0.
  opts = {};
  opts.level = 0;
  opts.enabledPasses = {"simd-vectorize"};
  REQUIRE(primec::selectIrOptimizationPasses(registry, opts, IrValidationTarget::Native, selected, error));
  CHECK(isSelected());
}

TEST_CASE("simd-vectorize Pattern A i32 and f32 SLP emit SimdBinary with 4-backend parity") {
  for (const bool isFloat : {false, true}) {
    const std::string tag = isFloat ? "slp_f32" : "slp_i32";
    SsaModule baseline = isFloat ? makeSlpF32Module() : makeSlpI32Module();
    SsaModule opt = baseline;

    OptimizationOptions opts;
    opts.level = 0;
    opts.enabledPasses = {"simd-vectorize"};
    opts.verifyEachPass = true;
    IrOptimizationReport report;
    std::string error;
    REQUIRE_MESSAGE(primec::optimizeSsaModule(opt, opts, IrValidationTarget::Native, report, error),
                    error);
    CHECK(countOpcode(opt.functions[0], IrOpcode::SimdBinary) >= 1);
    CHECK(countOpcode(opt.functions[0], IrOpcode::SimdExtractLane) == 4);
    REQUIRE_MESSAGE(primec::verifySsaModule(opt, error), error);

    const BackendResult baseRes = runBackends(tag + "_base", baseline, false);
    const BackendResult optRes = runBackends(tag + "_opt", opt, true);
    REQUIRE(baseRes.vmOk);
    REQUIRE(optRes.vmOk);
    CHECK(optRes.vmRet == baseRes.vmRet);
    CHECK(optRes.vmOut == baseRes.vmOut);

    REQUIRE_MESSAGE(optRes.optCppRan, optRes.optCppError);
    CHECK(optRes.optCppExit == static_cast<int>(baseRes.vmRet));
    CHECK(optRes.optCppOut == baseRes.vmOut);

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    REQUIRE_MESSAGE(optRes.arm64Ran, optRes.arm64Error);
    CHECK(optRes.arm64Exit == static_cast<int>(baseRes.vmRet));
    CHECK(optRes.arm64Out == baseRes.vmOut);
#endif
    if (hasNode()) {
      REQUIRE_MESSAGE(optRes.wasmRan, optRes.wasmError);
      CHECK(optRes.wasmExit == static_cast<int>(baseRes.vmRet));
      CHECK(optRes.wasmOut == baseRes.vmOut);
    }
  }
}

bool runSimdVectorizePass(SsaModule &mod,
                          IrValidationTarget target,
                          bool &changed,
                          std::string &error) {
  for (const IrOptimizationPass &pass : primec::irOptimizationPasses()) {
    if (pass.info.name == "simd-vectorize" && pass.runSsa != nullptr) {
      return pass.runSsa(mod.functions[0], mod, primec::IrPassContext{target}, changed, error);
    }
  }
  error = "simd-vectorize pass not found in registry";
  return false;
}

TEST_CASE(
    "simd-vectorize Pattern B unit-stride loop vectorizes on Native at -O3 with live parity") {
  for (const uint64_t len : {uint64_t{10}, uint64_t{16}, uint64_t{3}}) {
    const std::string tag = "pattern_b_len" + std::to_string(len);
    SsaModule baseline = makeElementwiseLoopModule(len, false);
    const size_t baseBlocks = baseline.functions[0].blocks.size();

    // -O0 and -O2 must leave Pattern B untouched on Native.
    SsaModule optO2 = baseline;
    OptimizationOptions o2Opts;
    o2Opts.level = 2;
    o2Opts.verifyEachPass = true;
    IrOptimizationReport o2Report;
    std::string error;
    REQUIRE_MESSAGE(
        primec::optimizeSsaModule(optO2, o2Opts, IrValidationTarget::Native, o2Report, error),
        error);
    CHECK(countSimdOpcodes(optO2.functions[0]) == 0);

    // -O3 on Native must vectorize Pattern B with SimdLoad/SimdBinary/SimdStore + scalar epilogue.
    SsaModule optO3 = baseline;
    OptimizationOptions o3Opts;
    o3Opts.level = 3;
    o3Opts.verifyEachPass = true;
    IrOptimizationReport o3Report;
    REQUIRE_MESSAGE(
        primec::optimizeSsaModule(optO3, o3Opts, IrValidationTarget::Native, o3Report, error),
        error);
    if (len >= 4) {
      CHECK(optO3.functions[0].blocks.size() >= baseBlocks + 2);
      CHECK(countOpcode(optO3.functions[0], IrOpcode::SimdLoad) == 2);
      CHECK(countOpcode(optO3.functions[0], IrOpcode::SimdBinary) == 1);
      CHECK(countOpcode(optO3.functions[0], IrOpcode::SimdStore) == 1);
    } else {
      // len < 4: (len & ~3) folds to 0, so -O3 eliminates the dead vector loop.
      CHECK(countOpcode(optO3.functions[0], IrOpcode::SimdLoad) == 0);
    }
    REQUIRE_MESSAGE(primec::verifySsaModule(optO3, error), error);

    // Check explicit pass call on Native preserves the exact CFG shape (including AndI64 mask).
    SsaModule direct = baseline;
    bool directChanged = false;
    REQUIRE_MESSAGE(runSimdVectorizePass(direct, IrValidationTarget::Native, directChanged, error),
                    error);
    CHECK(directChanged);
    CHECK(direct.functions[0].blocks.size() == baseBlocks + 2);
    CHECK(countOpcode(direct.functions[0], IrOpcode::SimdLoad) == 2);
    CHECK(countOpcode(direct.functions[0], IrOpcode::SimdBinary) == 1);
    CHECK(countOpcode(direct.functions[0], IrOpcode::SimdStore) == 1);
    CHECK(countOpcode(direct.functions[0], IrOpcode::AndI64) >= 1);
    CHECK(direct.functions[0].blocks[0].terminator.onTrue.block == baseBlocks);
    CHECK(direct.functions[0].blocks[baseBlocks].terminator.onFalse.block == 1);
    CHECK(direct.functions[0].blocks[baseBlocks].terminator.onFalse.args.size() == 1);
    REQUIRE_MESSAGE(primec::verifySsaModule(direct, error), error);

    // Expected output: dst[i] = (i + 1) + (i + 1) * 10 = (i + 1) * 11 for i in 0..len-1.
    // Note: LoadWidth/StoreWidth operate on raw machine addresses, so only ARM64 native executes
    // this HeapAllocBytes + LoadWidth/StoreWidth test directly (VM fast kernel and Wasm do not
    // lower LoadWidth/StoreWidth, and optcpp uses virtual handles for HeapAllocBytes).
    std::string expectedOut;
    for (uint64_t i = 0; i < len; ++i) {
      expectedOut += std::to_string((i + 1) * 11) + "\n";
    }

#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
    const auto runArm64Only = [&](const std::string &name, const SsaModule &ssa) {
      std::string emitErr;
      IrModule psir;
      REQUIRE_MESSAGE(primec::convertSsaToPsir(ssa, psir, emitErr),
                      name << " convertSsaToPsir failed: " << emitErr);
      const auto exePath = scratch(name + ".arm64");
      primec::NativeEmitter emitter;
      primec::NativeEmitterOptions opts;
      opts.ssa = &ssa;
      REQUIRE_MESSAGE(emitter.emitExecutable(psir, exePath.string(), emitErr, nullptr, opts),
                      name << " emit failed: " << emitErr);
      ::chmod(exePath.c_str(), 0755);
      const auto outPath = scratch(name + ".arm64.out");
      const auto errPath = scratch(name + ".arm64.err");
      const std::string cmd =
          "'" + exePath.string() + "' >'" + outPath.string() + "' 2>'" + errPath.string() + "'";
      const int exitCode = decodeExitCode(std::system(cmd.c_str()));
      const std::string out = readText(outPath);
      const std::string err = readText(errPath);
      CHECK_MESSAGE(exitCode == 0, name << " exit=" << exitCode << " err=" << err);
      CHECK(out == expectedOut);
    };

    runArm64Only(tag + "_o0", baseline);
    runArm64Only(tag + "_o2", optO2);
    runArm64Only(tag + "_o3", optO3);
    runArm64Only(tag + "_direct", direct);
#endif
  }
}

TEST_CASE("simd-vectorize safely bails out on aliasing, dependency, trap, reduction, and unsupported native opcode") {
  const auto runPass = [](SsaModule &mod, IrValidationTarget target) {
    bool changed = false;
    std::string error;
    REQUIRE_MESSAGE(runSimdVectorizePass(mod, target, changed, error), error);
    return countSimdOpcodes(mod.functions[0]);
  };

  // (a) Possible buffer aliasing (dst comes from function parameter).
  {
    SsaModule mod = makeElementwiseLoopModule(10, true);
    CHECK(runPass(mod, IrValidationTarget::Any) == 0);
  }

  // (b) Cross-iteration dependency (2 loop-carried block params).
  {
    SsaModule mod = makeElementwiseLoopModule(10, false);
    auto &fn = mod.functions[0];
    const auto extraParam = fn.addValue(SsaType::I64, true, 1, 0);
    fn.blocks[1].params.push_back(extraParam);
    const auto init = addOp(fn, fn.blocks[0], IrOpcode::PushI64, 0, {}, SsaType::I64);
    fn.blocks[0].terminator.onTrue.args.push_back(init);
    fn.blocks[2].terminator.onTrue.args.push_back(extraParam);
    rebuildValueTable(fn);
    CHECK(runPass(mod, IrValidationTarget::Any) == 0);
  }

  // (c) Potentially trapping body (DivI32 inside loop body).
  {
    SsaModule mod = makeElementwiseLoopModule(10, false);
    auto &fn = mod.functions[0];
    const auto d = addOp(fn, fn.blocks[2], IrOpcode::PushI32, 2, {}, SsaType::I32);
    addOp(fn, fn.blocks[2], IrOpcode::DivI32, 0, {d, d}, SsaType::I32);
    rebuildValueTable(fn);
    CHECK(runPass(mod, IrValidationTarget::Any) == 0);
  }

  // (d) Float reduction requiring reassociation (loop-carried F32 accumulator).
  {
    SsaModule mod;
    SsaFunction fn;
    fn.name = "/main";
    fn.returnType = SsaType::I32;
    fn.blocks.resize(4);
    const auto z = addOp(fn, fn.blocks[0], IrOpcode::PushI64, 0, {}, SsaType::I64);
    const auto fz = addOp(fn, fn.blocks[0], IrOpcode::PushF32, f32Bits(0.0f), {}, SsaType::F32);
    const auto n = addOp(fn, fn.blocks[0], IrOpcode::PushI64, 8, {}, SsaType::I64);
    fn.blocks[0].terminator.kind = SsaTerminatorKind::Br;
    fn.blocks[0].terminator.onTrue = {1, {z, fz}};

    const auto iv = fn.addValue(SsaType::I64, true, 1, 0);
    const auto acc = fn.addValue(SsaType::F32, true, 1, 1);
    fn.blocks[1].params = {iv, acc};
    const auto cond = addOp(fn, fn.blocks[1], IrOpcode::CmpLtI64, 0, {iv, n}, SsaType::Bool);
    fn.blocks[1].terminator.kind = SsaTerminatorKind::CondBr;
    fn.blocks[1].terminator.value = cond;
    fn.blocks[1].terminator.onTrue = {2, {}};
    fn.blocks[1].terminator.onFalse = {3, {}};

    const auto f1 = addOp(fn, fn.blocks[2], IrOpcode::PushF32, f32Bits(1.0f), {}, SsaType::F32);
    const auto accNext = addOp(fn, fn.blocks[2], IrOpcode::AddF32, 0, {acc, f1}, SsaType::F32);
    const auto one = addOp(fn, fn.blocks[2], IrOpcode::PushI64, 1, {}, SsaType::I64);
    const auto ivNext = addOp(fn, fn.blocks[2], IrOpcode::AddI64, 0, {iv, one}, SsaType::I64);
    fn.blocks[2].terminator.kind = SsaTerminatorKind::Br;
    fn.blocks[2].terminator.onTrue = {1, {ivNext, accNext}};

    const auto ret = addOp(fn, fn.blocks[3], IrOpcode::PushI32, 0, {}, SsaType::I32);
    fn.blocks[3].terminator.kind = SsaTerminatorKind::Ret;
    fn.blocks[3].terminator.value = ret;
    rebuildValueTable(fn);
    mod.functions.push_back(std::move(fn));
    mod.entryIndex = 0;
    CHECK(runPass(mod, IrValidationTarget::Any) == 0);
  }

  // (e) Function containing an opcode unsupported by NativeEmitterArm64Simd (DivI32 or 5th AddF32).
  {
    SsaModule mod = makeSlpI32Module();
    auto &fn = mod.functions[0];
    auto &b = fn.blocks[0];
    const auto k = addOp(fn, b, IrOpcode::PushI32, 2, {}, SsaType::I32);
    addOp(fn, b, IrOpcode::DivI32, 0, {k, k}, SsaType::I32);
    rebuildValueTable(fn);
    CHECK(runPass(mod, IrValidationTarget::Native) == 0);
  }
  {
    SsaModule mod = makeSlpF32Module();
    auto &fn = mod.functions[0];
    auto &b = fn.blocks[0];
    const auto extra = addOp(fn, b, IrOpcode::PushF32, f32Bits(2.0f), {}, SsaType::F32);
    addOp(fn, b, IrOpcode::AddF32, 0, {extra, extra}, SsaType::F32);
    rebuildValueTable(fn);
    CHECK(runPass(mod, IrValidationTarget::Native) == 0);
  }
}
