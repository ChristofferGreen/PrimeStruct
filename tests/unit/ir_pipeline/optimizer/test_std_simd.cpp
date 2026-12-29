#include "tests/support/TestScratch.h"
#include "third_party/doctest.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/wait.h>
#endif

TEST_SUITE_BEGIN("primestruct.std.simd");

namespace {

struct RunResult {
  int exitCode = -1;
  std::string out;
  std::string err;
};

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("std_simd/" + name);
  std::filesystem::create_directories(path.parent_path());
  return path;
}

void writeText(const std::filesystem::path &path, const std::string &content) {
  std::ofstream file(path, std::ios::binary | std::ios::trunc);
  REQUIRE(file.good());
  file << content;
}

std::string readText(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  std::stringstream buffer;
  buffer << file.rdbuf();
  return buffer.str();
}

int decodeExitCode(int rawStatus) {
#if defined(__unix__) || defined(__APPLE__)
  if (WIFEXITED(rawStatus)) {
    return WEXITSTATUS(rawStatus);
  }
  if (WIFSIGNALED(rawStatus)) {
    return 128 + WTERMSIG(rawStatus);
  }
#endif
  return rawStatus;
}

std::filesystem::path findPrimec() {
  const std::filesystem::path local = std::filesystem::current_path() / "primec";
  if (std::filesystem::exists(local)) {
    return local;
  }
  return std::filesystem::current_path() / "build-release" / "primec";
}

bool hasNode() {
  return std::filesystem::exists("/opt/homebrew/bin/node");
}

RunResult runProcess(const std::string &tag, const std::vector<std::string> &args) {
  static size_t seq = 0;
  const auto outPath = scratch(tag + "_" + std::to_string(seq) + ".stdout");
  const auto errPath = scratch(tag + "_" + std::to_string(seq) + ".stderr");
  ++seq;
  std::string cmd;
  for (size_t i = 0; i < args.size(); ++i) {
    if (i > 0) {
      cmd.push_back(' ');
    }
    cmd.push_back('\'');
    cmd += args[i];
    cmd.push_back('\'');
  }
  cmd += " >'" + outPath.string() + "' 2>'" + errPath.string() + "'";
  RunResult res;
  res.exitCode = decodeExitCode(std::system(cmd.c_str()));
  res.out = readText(outPath);
  res.err = readText(errPath);
  return res;
}

RunResult runNodeWasm(const std::string &name, const std::filesystem::path &wasmPath) {
  const auto runnerPath = scratch(name + ".mjs");
  const std::string runner =
      "import fs from 'node:fs';\n"
      "import { WASI } from 'node:wasi';\n"
      "const wasi = new WASI({ version: 'preview1', args: ['prog'], env: {}, returnOnExit: true "
      "});\n"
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
  RunResult res;
  res.exitCode = decodeExitCode(std::system(cmd.c_str()));
  res.out = readText(outPath);
  res.err = readText(errPath);
  return res;
}

void checkAllFourBackends(const std::string &name, const std::string &source, int expectedExit) {
  const auto primec = findPrimec();
  REQUIRE_MESSAGE(std::filesystem::exists(primec), "primec binary not found: " << primec.string());
  const auto srcPath = scratch(name + ".prime");
  writeText(srcPath, source);
  const std::string p = primec.string();
  const std::string s = srcPath.string();

  const auto vm = runProcess(name + "_vm", {p, "--emit=vm", s});
  INFO("vm stderr: " << vm.err);
  CHECK(vm.exitCode == expectedExit);

  const auto optPath = scratch(name + ".optexe");
  const auto optBuild =
      runProcess(name + "_opt_build", {p, "--emit=optexe", s, "-o", optPath.string()});
  REQUIRE_MESSAGE(optBuild.exitCode == 0, "optexe build failed: " << optBuild.err);
  const auto optRun = runProcess(name + "_opt_run", {optPath.string()});
  CHECK(optRun.exitCode == expectedExit);

  const auto nativePath = scratch(name + ".native");
  const auto nativeBuild =
      runProcess(name + "_nat_build", {p, "--emit=native", s, "-o", nativePath.string()});
  REQUIRE_MESSAGE(nativeBuild.exitCode == 0, "native build failed: " << nativeBuild.err);
  const auto nativeRun = runProcess(name + "_nat_run", {nativePath.string()});
  CHECK(nativeRun.exitCode == expectedExit);

  REQUIRE_MESSAGE(hasNode(), "/opt/homebrew/bin/node required for Wasm CLI parity test");
  const auto wasmPath = scratch(name + ".wasm");
  const auto wasmBuild =
      runProcess(name + "_wasm_build", {p, "--emit=wasm", s, "-o", wasmPath.string()});
  REQUIRE_MESSAGE(wasmBuild.exitCode == 0, "wasm build failed: " << wasmBuild.err);
  const auto wasmRun = runNodeWasm(name, wasmPath);
  INFO("wasm stderr: " << wasmRun.err);
  CHECK(wasmRun.exitCode == expectedExit);
}

} // namespace

TEST_CASE("std_simd_value_ops_four_backend_parity") {
  const std::string source = R"(
import /std/simd/*

[return<i32> effects(none)]
main() {
  [F32x4] a{F32x4{1.0, 2.0, 3.0, 4.0}}
  [F32x4] b{f32x4_splat(2.0)}
  [F32x4] c{F32x4{0.5, 1.5, 2.5, 3.5}}
  [F32x4] sum{a.add(b)}
  [F32x4] fmaVec{a.fma(b, c)}
  [F32x4] rooted{F32x4{4.0, 9.0, 16.0, 25.0}.sqrt()}
  [F32x4] negAbs{a.neg().abs()}
  [F32x4] updated{a.set(2, 10.0)}
  [f32] d{a.dot(b)}
  if(sum.get(0) != 3.0 || sum.get(3) != 6.0) {
    return(1)
  }
  if(fmaVec.get(1) != 5.5 || rooted.get(2) != 4.0) {
    return(2)
  }
  if(negAbs.get(3) != 4.0 || updated.get(2) != 10.0) {
    return(3)
  }
  if(d != 20.0) {
    return(4)
  }

  [I32x4] ia{I32x4{1, -4, 7, 10}}
  [I32x4] ib{i32x4_splat(3)}
  [I32x4] isum{ia.add(ib)}
  [I32x4] imul{ia.mul(ib)}
  [I32x4] iabs{ia.abs()}
  [I32x4] isat{I32x4{2147483640, 0, 0, 0}.satAdd(I32x4{100, 0, 0, 0})}
  [I32x4] ishl{I32x4{1, 2, 4, 8}.shl(I32x4{1, 2, 1, 0})}
  if(isum.get(0) != 4 || imul.get(2) != 21 || iabs.get(1) != 4) {
    return(5)
  }
  if(isat.get(0) != 2147483647 || ishl.get(1) != 8) {
    return(6)
  }

  [I16x8] h{i16x8_splat(5).set(6, 42)}
  [U8x16] u{u8x16_splat(9u8).set(14, 200u8)}
  if(h.get(6) != 42 || h.get(0) != 5) {
    return(7)
  }
  if(u.get(14) != 200u8 || u.get(0) != 9u8) {
    return(8)
  }
  return(42)
}
)";
  checkAllFourBackends("value_ops", source, 42);
}

TEST_CASE("std_simd_buffer_and_dsp_four_backend_parity") {
  const std::string source = R"(
import /std/simd/*

[unsafe return<i32> effects(heap_alloc)]
main() {
  [Pointer<u8>] src{/std/intrinsics/memory/alloc<u8>(32)}
  [Pointer<u8>] dst{/std/intrinsics/memory/alloc<u8>(32)}
  [Pointer<u8>] gain{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] offset{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] mask{/std/intrinsics/memory/alloc<u8>(16)}

  f32x4_buffer_store(src, F32x4{1.0, 2.0, 3.0, 4.0})
  f32x4_buffer_splat(/std/intrinsics/memory/at_unsafe(src, 16), 5.0)
  f32x4_buffer_splat(gain, 2.0)
  f32x4_buffer_splat(offset, 1.0)
  scale_audio_block_f32x4(dst, src, gain, offset, 2)

  [F32x4] block0{f32x4_buffer_load(dst)}
  [F32x4] block1{f32x4_buffer_load(/std/intrinsics/memory/at_unsafe(dst, 16))}
  if(block0.x != 3.0 || block0.w != 9.0 || block1.z != 11.0) {
    return(1)
  }

  f32x4_buffer_cmp_gt(mask, dst, src)
  f32x4_buffer_select(dst, gain, offset, mask)
  if(f32x4_buffer_get(dst, 0) != 2.0) {
    return(2)
  }

  i32x4_buffer_splat(src, 2147483640)
  i32x4_buffer_splat(gain, 100)
  i32x4_buffer_sat_add(dst, src, gain)
  if(/std/intrinsics/simd/simd_buf_extract_i32x4(dst, 0, 3) != 2147483647) {
    return(3)
  }

  i16x8_buffer_splat(src, 32760)
  i16x8_buffer_splat(gain, 100)
  i16x8_buffer_sat_add(dst, src, gain)
  if(i16x8_buffer_get(dst, 7) != 32767) {
    return(4)
  }

  u8x16_buffer_splat(src, 250u8)
  u8x16_buffer_splat(gain, 20u8)
  u8x16_buffer_sat_add(dst, src, gain)
  if(/std/intrinsics/simd/simd_buf_extract_u8x16(dst, 15, 3) != 255u8) {
    return(5)
  }
  u8x16_buffer_broadcast_lane0(dst, src)
  if(/std/intrinsics/simd/simd_buf_extract_u8x16(dst, 9, 3) != 250u8) {
    return(6)
  }
  return(55)
}
)";
  checkAllFourBackends("buffer_dsp", source, 55);
}

TEST_CASE("std_simd_emits_simd_ir_opcodes") {
  const std::string source = R"(
import /std/simd/*

[unsafe return<i32> effects(heap_alloc)]
main() {
  [F32x4] a{F32x4{1.0, 2.0, 3.0, 4.0}}
  [F32x4] b{f32x4_splat(2.0)}
  [f32] d{a.dot(b)}
  [Pointer<u8>] src{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] dst{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] gain{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] offset{/std/intrinsics/memory/alloc<u8>(16)}
  f32x4_buffer_splat(src, d)
  f32x4_buffer_splat(gain, 1.5)
  f32x4_buffer_splat(offset, 0.5)
  scale_audio_block_f32x4(dst, src, gain, offset, 1)
  if(f32x4_buffer_get(dst, 0) > 0.0) {
    return(0)
  }
  return(1)
}
)";
  const auto primec = findPrimec();
  const auto srcPath = scratch("ir_check.prime");
  writeText(srcPath, source);
  const auto dump =
      runProcess("ir_check", {primec.string(), "--dump-stage=ir-lowered", srcPath.string()});
  REQUIRE_MESSAGE(dump.exitCode == 0, "ir dump failed: " << dump.err);
  CHECK(dump.out.find("SimdBinary") != std::string::npos);
  CHECK(dump.out.find("SimdExtractLane") != std::string::npos);
  CHECK(dump.out.find("SimdTernary") != std::string::npos);
  CHECK(dump.out.find("SimdStore") != std::string::npos);
}

TEST_SUITE_END();
