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

TEST_SUITE_BEGIN("primestruct.ir.simd_cli_parity");

namespace {

struct RunResult {
  bool ok = false;
  int exitCode = -1;
  std::string out;
  std::string err;
};

std::filesystem::path scratch(const std::string &name) {
  const std::filesystem::path path = primec::testing::testScratchPath("simd_cli_parity/" + name);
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
  res.ok = true;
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
  RunResult res;
  res.ok = true;
  res.exitCode = decodeExitCode(raw);
  res.out = readText(outPath);
  res.err = readText(errPath);
  return res;
}

struct ParityRuns {
  RunResult vm;
  RunResult optexe;
  RunResult native;
  RunResult wasm;
};

ParityRuns compileAndRunAllFour(const std::string &name, const std::string &source) {
  const auto primec = findPrimec();
  REQUIRE_MESSAGE(std::filesystem::exists(primec),
                  "primec binary not found: " << primec.string());
  const auto srcPath = scratch(name + ".prime");
  writeText(srcPath, source);

  ParityRuns runs;
  const std::string p = primec.string();
  const std::string s = srcPath.string();

  // 1. VM (executes directly)
  runs.vm = runProcess(name + "_vm_run", {p, "--emit=vm", s});

  // 2. optexe
  {
    const auto optPath = scratch(name + ".optexe");
    const auto build =
        runProcess(name + "_opt_build", {p, "--emit=optexe", s, "-o", optPath.string()});
    REQUIRE_MESSAGE(build.exitCode == 0, "optexe build failed: " << build.err);
    runs.optexe = runProcess(name + "_opt_run", {optPath.string()});
  }

  // 3. native (ARM64)
  {
    const auto nativePath = scratch(name + ".native");
    const auto build =
        runProcess(name + "_nat_build", {p, "--emit=native", s, "-o", nativePath.string()});
    REQUIRE_MESSAGE(build.exitCode == 0, "native build failed: " << build.err);
    runs.native = runProcess(name + "_nat_run", {nativePath.string()});
  }

  // 4. wasm (node)
  {
    REQUIRE_MESSAGE(hasNode(), "/opt/homebrew/bin/node required for Wasm CLI parity test");
    const auto wasmPath = scratch(name + ".wasm");
    const auto build =
        runProcess(name + "_wasm_build", {p, "--emit=wasm", s, "-o", wasmPath.string()});
    REQUIRE_MESSAGE(build.exitCode == 0, "wasm build failed: " << build.err);
    runs.wasm = runNodeWasm(name, wasmPath);
  }
  return runs;
}

void checkExactParity(const ParityRuns &runs, int expectedExit, const std::string &expectedOut) {
  CHECK(runs.vm.exitCode == expectedExit);
  CHECK(runs.optexe.exitCode == expectedExit);
  CHECK(runs.native.exitCode == expectedExit);
  CHECK(runs.wasm.exitCode == expectedExit);
  CHECK(runs.vm.out == expectedOut);
  CHECK(runs.optexe.out == expectedOut);
  CHECK(runs.native.out == expectedOut);
  CHECK(runs.wasm.out == expectedOut);
}

void checkFaultParity(const ParityRuns &runs) {
  CHECK(runs.vm.exitCode != 0);
  CHECK(runs.optexe.exitCode != 0);
  CHECK(runs.native.exitCode != 0);
  CHECK(runs.wasm.exitCode != 0);
}

} // namespace

TEST_CASE("cli parity pure register simd intrinsics across all four backends") {
  const std::string source = R"(
[return<f32> effects(none)]
compute_f32([f32] s) {
  [f32] d{simd_f32x4_dot(1.0f32, 2.0f32, 3.0f32, 4.0f32, s, 2.0f32, 1.0f32, 0.5f32)}
  [f32] b{simd_f32x4_binary_lane("add", 1.0f32, 2.0f32, 3.0f32, 4.0f32,
                                 5.0f32, 6.0f32, 7.0f32, 8.0f32, 2)}
  [f32] t{simd_f32x4_ternary_lane("fma", 2.0f32, 3.0f32, 4.0f32, 5.0f32,
                                  3.0f32, 4.0f32, 5.0f32, 6.0f32,
                                  1.0f32, 1.0f32, 1.0f32, 1.0f32, 1)}
  return(plus(plus(d, b), t))
}

[return<i32> effects(none)]
compute_i32([i32] x) {
  [i32] u{simd_i32x4_unary_lane("abs", x, -4, 5, -6, 0)}
  [i32] m{simd_i32x4_binary_lane("mul", 2, 3, 4, 5, 10, 10, 10, 10, 3)}
  return(plus(u, m))
}

[return<int>]
main() {
  [i32 mut] acc{0}
  for([i32 mut] i{0}, less_than(i, 4), assign(i, plus(i, 1))) {
    [f32] fv{compute_f32(convert<f32>(plus(i, 1)))}
    [i32] iv{compute_i32(minus(0, plus(i, 2)))}
    assign(acc, plus(acc, plus(convert<i32>(fv), iv)))
  }
  print_line(acc)
  return(minus(acc, multiply(divide(acc, 100), 100)))
}
)";
  const auto runs = compileAndRunAllFour("reg_mixed", source);
  checkExactParity(runs, 52, "352\n");
}

TEST_CASE("cli parity contiguous buffer simd cross-function across all four backends") {
  const std::string source = R"(
[return<i32> unsafe effects(heap_alloc)]
run_buf_ops([Pointer<u8>] a, [Pointer<u8>] b, [Pointer<u8>] c, [Pointer<u8>] dst, [Pointer<u8>] mask) {
  simd_buf_splat_store("f32x4", a, 2.0f32, 3)
  simd_buf_replace_lane("f32x4", a, a, 1, 5.0f32, 3)
  simd_buf_splat_store("f32x4", b, 3.0f32, 3)
  simd_buf_splat_store("f32x4", c, 1.0f32, 3)

  simd_buf_unary("f32x4", "neg", dst, a, 3)
  simd_buf_binary("f32x4", "add", dst, a, b, 3)
  simd_buf_ternary("f32x4", "fma", dst, a, b, c, 3)
  [f32] f1{simd_buf_extract_f32x4(dst, 1, 3)}

  simd_buf_cmp("f32x4", "gt", mask, a, b, 3)
  simd_buf_select("f32x4", dst, a, b, mask, 3)
  [f32] sel1{simd_buf_extract_f32x4(dst, 1, 3)}

  simd_buf_shuffle(dst, a, 0, 3)
  [f32] shuf0{simd_buf_extract_f32x4(dst, 0, 3)}

  simd_buf_splat_store("i32x4", a, 7, 3)
  [i32] iv{simd_buf_extract_i32x4(a, 2, 3)}

  simd_buf_splat_store("i16x8", a, 9, 3)
  [i32] i16v{simd_buf_extract_i16x8(a, 7, 3)}

  simd_buf_splat_store("u8x16", a, 11u8, 3)
  [u8] u8v{simd_buf_extract_u8x16(a, 15, 3)}

  return(plus(plus(convert<i32>(f1), convert<i32>(sel1)),
              plus(plus(convert<i32>(shuf0), iv), plus(i16v, convert<i32>(u8v)))))
}

[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] a{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] c{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] dst{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] mask{/std/intrinsics/memory/alloc<u8>(16)}

  [i32] total{run_buf_ops(a, b, c, dst, mask)}
  print_line(total)
  /std/intrinsics/memory/free(a)
  /std/intrinsics/memory/free(b)
  /std/intrinsics/memory/free(c)
  /std/intrinsics/memory/free(dst)
  /std/intrinsics/memory/free(mask)
  return(total)
}
)";
  const auto runs = compileAndRunAllFour("buf_cross_fn", source);
  checkExactParity(runs, 48, "48\n");
}

TEST_CASE("cli parity simd buffer faults match across all four backends") {
  // 1. OutOfBounds partial overhang: 12-byte allocation read as 16 bytes
  const std::string oobSource = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] p{/std/intrinsics/memory/alloc<u8>(12)}
  [i32] v{simd_buf_extract_i32x4(p, 0, 0)}
  print_line(v)
  return(v)
}
)";
  checkFaultParity(compileAndRunAllFour("fault_oob_overhang", oobSource));

  // 2. Misaligned: 32-byte buffer offset by 1 byte with alignExp=2 (4-byte alignment)
  const std::string misalignSource = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] p{/std/intrinsics/memory/alloc<u8>(32)}
  [Pointer<u8>] unaligned{/std/intrinsics/memory/at_unsafe(p, 1)}
  [i32] v{simd_buf_extract_i32x4(unaligned, 0, 2)}
  print_line(v)
  return(v)
}
)";
  checkFaultParity(compileAndRunAllFour("fault_misaligned", misalignSource));

  // 3. NullPointer: zero-length allocation returns null
  const std::string nullSource = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] p{/std/intrinsics/memory/alloc<u8>(0)}
  [i32] v{simd_buf_extract_i32x4(p, 0, 0)}
  print_line(v)
  return(v)
}
)";
  checkFaultParity(compileAndRunAllFour("fault_null", nullSource));
}

TEST_CASE("cli parity simd table slot reuse across >5000 alloc free cycles") {
  const std::string source = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [f32 mut] acc{0.0f32}
  [i32 mut] i{0}
  while(less_than(i, 5200)) {
    [Pointer<u8>] p{/std/intrinsics/memory/alloc<u8>(16)}
    [f32] val{convert<f32>(plus(minus(i, multiply(divide(i, 7), 7)), 1))}
    simd_buf_splat_store("f32x4", p, val, 3)
    [f32] got{simd_buf_extract_f32x4(p, 2, 3)}
    assign(acc, plus(acc, got))
    /std/intrinsics/memory/free(p)
    assign(i, plus(i, 1))
  }
  [i32] total{convert<i32>(acc)}
  print_line(total)
  return(minus(total, multiply(divide(total, 100), 100)))
}
)";
  // Sum of (i % 7 + 1) for i in 0..5199: 742 full cycles * 28 + (1+2+3+4+5+6) = 20776 + 21 = 20797
  const auto runs = compileAndRunAllFour("slot_reuse_5200", source);
  checkExactParity(runs, 97, "20797\n");
}

TEST_CASE("cli parity simd 4-slot mru cache and eviction rotation") {
  const std::string source = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] b0{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b1{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b2{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b3{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b4{/std/intrinsics/memory/alloc<u8>(16)}
  [Pointer<u8>] b5{/std/intrinsics/memory/alloc<u8>(16)}

  simd_buf_splat_store("f32x4", b0, 1.0f32, 3)
  simd_buf_splat_store("f32x4", b1, 2.0f32, 3)
  simd_buf_splat_store("f32x4", b2, 3.0f32, 3)
  simd_buf_splat_store("f32x4", b3, 4.0f32, 3)
  simd_buf_splat_store("f32x4", b4, 5.0f32, 3)
  simd_buf_splat_store("f32x4", b5, 6.0f32, 3)

  [f32 mut] hotSum{0.0f32}
  [i32 mut] i{0}
  while(less_than(i, 16)) {
    // Hot 4-buffer working set fits in the 4-slot MRU cache.
    [f32] s0{simd_buf_extract_f32x4(b0, 0, 3)}
    [f32] s1{simd_buf_extract_f32x4(b1, 1, 3)}
    [f32] s2{simd_buf_extract_f32x4(b2, 2, 3)}
    [f32] s3{simd_buf_extract_f32x4(b3, 3, 3)}
    assign(hotSum, plus(hotSum, plus(plus(s0, s1), plus(s2, s3))))
    assign(i, plus(i, 1))
  }

  // Access 5th and 6th buffers to evict and rotate MRU entries, then re-read b0/b1.
  [f32] e4{simd_buf_extract_f32x4(b4, 0, 3)}
  [f32] e5{simd_buf_extract_f32x4(b5, 0, 3)}
  [f32] r0{simd_buf_extract_f32x4(b0, 0, 3)}
  [f32] r1{simd_buf_extract_f32x4(b1, 0, 3)}
  [i32] total{convert<i32>(plus(hotSum, plus(plus(e4, e5), plus(r0, r1))))}
  print_line(total)

  /std/intrinsics/memory/free(b0)
  /std/intrinsics/memory/free(b1)
  /std/intrinsics/memory/free(b2)
  /std/intrinsics/memory/free(b3)
  /std/intrinsics/memory/free(b4)
  /std/intrinsics/memory/free(b5)
  return(minus(total, multiply(divide(total, 100), 100)))
}
)";
  // hotSum = 16 * (1+2+3+4) = 160; e4+e5+r0+r1 = 5+6+1+2 = 14; total = 174
  const auto runs = compileAndRunAllFour("mru_eviction", source);
  checkExactParity(runs, 74, "174\n");
}

TEST_CASE("cli parity simd post-free access faults across all four backends") {
  const std::string source = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] p{/std/intrinsics/memory/alloc<u8>(32)}
  simd_buf_splat_store("i32x4", p, 42, 3)
  /std/intrinsics/memory/free(p)
  [i32] v{simd_buf_extract_i32x4(p, 0, 3)}
  print_line(v)
  return(v)
}
)";
  checkFaultParity(compileAndRunAllFour("fault_post_free", source));
}

TEST_CASE("cli parity simd realloc growth and shrink bounds") {
  const std::string growSource = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] p0{/std/intrinsics/memory/alloc<u8>(16)}
  simd_buf_splat_store("i32x4", p0, 11, 3)
  [Pointer<u8>] p1{/std/intrinsics/memory/realloc(p0, 32)}
  [Pointer<u8>] hi{/std/intrinsics/memory/at_unsafe(p1, 16)}
  simd_buf_splat_store("i32x4", hi, 22, 3)
  [i32] v0{simd_buf_extract_i32x4(p1, 0, 3)}
  [i32] v1{simd_buf_extract_i32x4(hi, 0, 3)}
  /std/intrinsics/memory/free(p1)
  [i32] total{plus(v0, v1)}
  print_line(total)
  return(total)
}
)";
  const auto growRuns = compileAndRunAllFour("realloc_grow", growSource);
  checkExactParity(growRuns, 33, "33\n");

  // Shrink from 32 bytes to 12 bytes: subsequent 16-byte SIMD load must fault even though
  // the 32-byte allocation may still be in the MRU cache prior to invalidation.
  const std::string shrinkFaultSource = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] p0{/std/intrinsics/memory/alloc<u8>(32)}
  simd_buf_splat_store("i32x4", p0, 7, 3)
  [Pointer<u8>] p1{/std/intrinsics/memory/realloc(p0, 12)}
  [i32] v{simd_buf_extract_i32x4(p1, 0, 3)}
  print_line(v)
  return(v)
}
)";
  checkFaultParity(compileAndRunAllFour("fault_realloc_shrink", shrinkFaultSource));
}

TEST_CASE("cli parity regalloc simd loop with live scalars and multiple temporaries") {
  const std::string source = R"(
[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [i32] blocks{16i32}
  [i32] bytes{blocks * 16i32}
  [Pointer<u8>] src{/std/intrinsics/memory/alloc<u8>(bytes)}
  [Pointer<u8>] dst{/std/intrinsics/memory/alloc<u8>(bytes)}
  [Pointer<u8>] gain{/std/intrinsics/memory/alloc<u8>(16i32)}
  [Pointer<u8>] offset{/std/intrinsics/memory/alloc<u8>(16i32)}
  simd_buf_splat_store("f32x4", gain, 2.5f32, 3i32)
  simd_buf_splat_store("f32x4", offset, 1.25f32, 3i32)

  [i32 mut] i{0i32}
  while(less_than(i, blocks)) {
    [Pointer<u8>] p{/std/intrinsics/memory/at_unsafe(src, multiply(i, 16i32))}
    simd_buf_splat_store("f32x4", p, 2.0f32, 3i32)
    assign(i, plus(i, 1i32))
  }

  [i32 mut] rep{0i32}
  [i32 mut] acc{0i32}
  while(less_than(rep, 4i32)) {
    [i32 mut] j{0i32}
    while(less_than(j, blocks)) {
      [i32] byteOff{multiply(j, 16i32)}
      [Pointer<u8>] srcBlock{/std/intrinsics/memory/at_unsafe(src, byteOff)}
      [Pointer<u8>] dstBlock{/std/intrinsics/memory/at_unsafe(dst, byteOff)}
      simd_buf_ternary("f32x4", "fma", dstBlock, srcBlock, gain, offset, 3i32)
      assign(j, plus(j, 1i32))
    }
    [f32] sample{simd_buf_extract_f32x4(dst, 0i32, 3i32)}
    assign(acc, plus(acc, convert<i32>(sample)))
    assign(rep, plus(rep, 1i32))
  }

  /std/intrinsics/memory/free(src)
  /std/intrinsics/memory/free(dst)
  /std/intrinsics/memory/free(gain)
  /std/intrinsics/memory/free(offset)
  print_line(acc)
  return(acc)
}
)";
  // Each rep computes 2.0 * 2.5 + 1.25 = 6.25 -> convert<i32> = 6; 4 reps = 24.
  const auto runs = compileAndRunAllFour("regalloc_simd_loop", source);
  checkExactParity(runs, 24, "24\n");

  // Confirm ARM64 native emits this function through SSA register allocation (no template fallback).
  const auto primec = findPrimec();
  const auto srcPath = scratch("regalloc_simd_loop.prime");
  const auto natPath = scratch("regalloc_simd_loop_optrep.native");
  const auto report = runProcess(
      "regalloc_simd_loop_optrep",
      {primec.string(), "--emit=native", "--opt-report", srcPath.string(), "-o", natPath.string()});
  CHECK(report.exitCode == 0);
  const std::string combined = report.out + report.err;
  CHECK(combined.find("register_allocated=1") != std::string::npos);
}

TEST_CASE("cli parity live simd values survive function call clobbers") {
  const std::string source = R"(
[return<i32> unsafe effects(heap_alloc)]
clobber_neon([Pointer<u8>] scratchBuf, [i32] seed) {
  [i32 mut] k{0i32}
  while(less_than(k, 4i32)) {
    simd_buf_splat_store("i32x4", scratchBuf, plus(seed, k), 3i32)
    simd_buf_unary("i32x4", "neg", scratchBuf, scratchBuf, 3i32)
    assign(k, plus(k, 1i32))
  }
  return(simd_buf_extract_i32x4(scratchBuf, 3i32, 3i32))
}

[return<int> unsafe effects(heap_alloc, io_out)]
main() {
  [Pointer<u8>] a{/std/intrinsics/memory/alloc<u8>(16i32)}
  [Pointer<u8>] b{/std/intrinsics/memory/alloc<u8>(16i32)}
  [Pointer<u8>] c{/std/intrinsics/memory/alloc<u8>(16i32)}
  [Pointer<u8>] tmp{/std/intrinsics/memory/alloc<u8>(16i32)}

  simd_buf_splat_store("i32x4", a, 10i32, 3i32)
  simd_buf_replace_lane("i32x4", a, a, 2i32, 20i32, 3i32)
  simd_buf_replace_lane("i32x4", a, a, 3i32, 30i32, 3i32)
  simd_buf_splat_store("i32x4", b, 3i32, 3i32)

  // Keep `a` and `b` live across a call that performs SIMD writes into `tmp`.
  [i32] clob{clobber_neon(tmp, 100i32)}
  simd_buf_binary("i32x4", "add", c, a, b, 3i32)
  // Upper lanes (2, 3) verify full 128-bit q-register preservation, not just low 64 bits.
  [i32] v0{simd_buf_extract_i32x4(c, 0i32, 3i32)}
  [i32] v2{simd_buf_extract_i32x4(c, 2i32, 3i32)}
  [i32] v3{simd_buf_extract_i32x4(c, 3i32, 3i32)}

  /std/intrinsics/memory/free(a)
  /std/intrinsics/memory/free(b)
  /std/intrinsics/memory/free(c)
  /std/intrinsics/memory/free(tmp)

  // v0=13, v2=23, v3=33, clob=-103 -> 13 + 23 + 33 + 103 = 172 (avoid negative exit code)
  [i32] total{plus(plus(v0, v2), minus(v3, clob))}
  print_line(total)
  return(minus(total, multiply(divide(total, 100i32), 100i32)))
}
)";
  const auto runs = compileAndRunAllFour("live_simd_across_call", source);
  checkExactParity(runs, 72, "172\n");
}
