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
