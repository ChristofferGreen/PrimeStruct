#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.narrow_integers");

namespace {

// Calls the module's exported `main` under Node's built-in WASI and exits with its result modulo 256.
constexpr const char *WasmRunner = R"(
"use strict";
const fs = require("node:fs");
process.removeAllListeners("warning");
process.on("warning", () => {});
const { WASI } = require("node:wasi");
const wasi = new WASI({ version: "preview1", args: [process.argv[2]], returnOnExit: true });
const instance = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(process.argv[2])), wasi.getImportObject());
if (instance.exports.memory) {
  wasi.initialize(instance);
}
process.exitCode = Number(BigInt.asUintN(8, BigInt(instance.exports.main())));
)";

// Runs `body` as `main` on the VM, as an optexe binary, as a native arm64 executable (macOS arm64 only) and as Wasm
// under Node (when Node is installed), and checks that all print `expected`: every backend takes the lowered IR, so
// the cut after each operation of `i8`, `i16`, `u16` and `u32` is the VM's.
void checkNarrowIntegerOutput(const std::string &name, const std::string &body, const std::string &expected) {
  const std::string source = "[return<int>]\nmain() {\n" + body + "\n  return(0)\n}\n";
  const std::string srcPath = writeTemp("narrow_integers_" + name + ".prime", source);
  const std::string vmOut = (testScratchPath("") / ("narrow_integers_" + name + ".vm.txt")).string();
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main > " + quoteShellArg(vmOut)) == 0);
  CHECK(readFile(vmOut) == expected);
  const std::string exePath = (testScratchPath("") / ("primec_narrow_integers_" + name)).string();
  const std::string exeOut = exePath + ".txt";
  CHECK(runCommand("./primec --emit=optexe " + quoteShellArg(srcPath) + " -o " + quoteShellArg(exePath) +
                   " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(exePath) + " > " + quoteShellArg(exeOut)) == 0);
  CHECK(readFile(exeOut) == expected);
#if defined(__APPLE__) && (defined(__arm64__) || defined(__aarch64__))
  const std::string nativePath = (testScratchPath("") / ("primec_narrow_integers_native_" + name)).string();
  const std::string nativeOut = nativePath + ".txt";
  CHECK(runCommand("./primec --emit=native " + quoteShellArg(srcPath) + " -o " + quoteShellArg(nativePath) +
                   " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(nativePath) + " > " + quoteShellArg(nativeOut)) == 0);
  CHECK(readFile(nativeOut) == expected);
#endif
  if (!hasNode()) {
    MESSAGE("SKIP: node is unavailable; the Wasm output was not run");
    return;
  }
  const std::string wasmPath = exePath + ".wasm";
  const std::string wasmOut = exePath + ".wasm.txt";
  const std::string runnerPath = writeTemp("narrow_integers_runner.cjs", WasmRunner);
  CHECK(runCommand("./primec --emit=wasm --wasm-profile wasi " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(wasmPath) + " --entry /main") == 0);
  CHECK(runCommand("node " + quoteShellArg(runnerPath) + " " + quoteShellArg(wasmPath) + " > " +
                   quoteShellArg(wasmOut)) == 0);
  CHECK(readFile(wasmOut) == expected);
}

} // namespace

TEST_CASE("i8 and i16 operators wrap the same on the VM, optexe, native and Wasm") {
  checkNarrowIntegerOutput("signed",
                           R"(  [i8] a{127}
  print_line(plus(a, convert<i8>(1)))
  print_line(multiply(convert<i8>(100), convert<i8>(3)))
  print_line(negate(convert<i8>(-128)))
  print_line(bit_not(convert<i8>(5)))
  print_line(shl(convert<i8>(1), convert<i8>(7)))
  print_line(shr(convert<i8>(-128), convert<i8>(7)))
  [i16] b{-32768}
  print_line(divide(b, convert<i16>(-1)))
  print_line(minus(b, convert<i16>(1)))
  print_line(shl(convert<i16>(1), convert<i16>(17)))
  [i8 mut] p{convert<i8>(127)}
  increment(p)
  print_line(p))",
                           "-128\n44\n-128\n-6\n-128\n-1\n-32768\n32767\n2\n-128\n");
}

TEST_CASE("u16 and u32 operators wrap the same on the VM, optexe, native and Wasm") {
  checkNarrowIntegerOutput("unsigned",
                           R"(  [u16] c{0}
  print_line(minus(c, convert<u16>(1)))
  print_line(bit_not(c))
  print_line(shl(convert<u16>(65535), convert<u16>(4)))
  print_line(shr(convert<u16>(65535), convert<u16>(4)))
  [u32] d{4294967295}
  print_line(multiply(d, convert<u32>(2)))
  print_line(plus(d, convert<u32>(1)))
  print_line(shl(convert<u32>(1), convert<u32>(33)))
  print_line(divide(d, convert<u32>(2)))
  [u16 mut] q{convert<u16>(0)}
  decrement(q)
  print_line(q))",
                           "65535\n65535\n65520\n4095\n4294967294\n0\n2\n2147483647\n65535\n");
}

TEST_CASE("comparisons and convert of narrow integers agree on the VM, optexe, native and Wasm") {
  checkNarrowIntegerOutput("convert",
                           R"(  print_line(convert<i8>(200))
  print_line(convert<u16>(-1))
  print_line(convert<u32>(-1))
  print_line(convert<i64>(convert<i8>(-1)))
  print_line(less_than(convert<i8>(-1), convert<i8>(1)))
  print_line(less_than(convert<u32>(-1), convert<u32>(1))))",
                           "-56\n65535\n4294967295\n-1\n1\n0\n");
}

TEST_CASE("convert of a float to a narrow integer saturates the same on the VM, optexe, native and "
          "Wasm") {
  checkNarrowIntegerOutput("float_convert",
                           R"(  print_line(convert<i8>(300.0f))
  print_line(convert<i8>(-300.0f))
  print_line(convert<i16>(70000.0f))
  print_line(convert<u16>(-1.0f))
  print_line(convert<u16>(70000.0f))
  print_line(convert<u32>(5e9f64))
  print_line(convert<u32>(-5.0f64))
  print_line(convert<i16>(-7.9f)))",
                           "127\n-128\n32767\n0\n65535\n4294967295\n0\n-7\n");
}

TEST_CASE("RawPointer values and the C type aliases give the same output on the VM and optexe") {
  const std::string source = R"(
import /std/ffi/*

[RawPointer<c_void>]
make_raw([u64] address) {
  return(RawPointer<c_void>{[address] address})
}

[return<int>]
main() {
  [RawPointer<c_void>] some{make_raw(4096)}
  [RawPointer<c_void>] copy{some}
  [c_uint] all_bits{convert<c_uint>(-1)}
  [c_char] byte{convert<c_char>(200)}
  print_line(copy.address)
  print_line(all_bits)
  print_line(byte)
  return(0)
}
)";
  const std::string expected = "4096\n4294967295\n-56\n";
  const std::string srcPath = writeTemp("narrow_integers_raw_pointer.prime", source);
  const std::string vmOut = (testScratchPath("") / "narrow_integers_raw_pointer.vm.txt").string();
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main > " +
                   quoteShellArg(vmOut)) == 0);
  CHECK(readFile(vmOut) == expected);
  const std::string exePath = (testScratchPath("") / "primec_narrow_integers_raw_pointer").string();
  const std::string exeOut = exePath + ".txt";
  CHECK(runCommand("./primec --emit=optexe " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(exePath) + " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(exePath) + " > " + quoteShellArg(exeOut)) == 0);
  CHECK(readFile(exeOut) == expected);
}

TEST_CASE("checked, read and write of a RawPointer give the same output on the VM and optexe") {
  const std::string source = R"(
import /std/ffi/*
import /std/maybe/*

[unsafe, effects(heap_alloc, io_out), return<int>]
main() {
  [Pointer<i32> mut] cell{/std/intrinsics/memory/alloc<i32>(1)}
  assign(dereference(cell), 42)
  [RawPointer<i32>] raw{rawFrom<i32>(cell)}
  [RawPointer<i32>] null_raw{RawPointer<i32>{}}
  print_line(read(raw))
  write(raw, 7)
  print_line(dereference(cell))
  print_line(checked(null_raw).isEmpty())
  print_line(checked(raw).isEmpty())
  return(0)
}
)";
  const std::string expected = "42\n7\n1\n0\n";
  const std::string srcPath = writeTemp("narrow_integers_raw_access.prime", source);
  const std::string vmOut = (testScratchPath("") / "narrow_integers_raw_access.vm.txt").string();
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main > " +
                   quoteShellArg(vmOut)) == 0);
  CHECK(readFile(vmOut) == expected);
  const std::string exePath = (testScratchPath("") / "primec_narrow_integers_raw_access").string();
  const std::string exeOut = exePath + ".txt";
  CHECK(runCommand("./primec --emit=optexe " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(exePath) + " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(exePath) + " > " + quoteShellArg(exeOut)) == 0);
  CHECK(readFile(exeOut) == expected);
}

TEST_CASE("checked answers some for a freed address on the VM, optexe and native alike") {
  // `some` means non-null and nothing more: a freed heap address is still `some` on every backend, so one program
  // gives one answer (docs/spec/pointers-and-references.md). A foreign address is an opaque number the VM never
  // reads, so it cannot be told from a stale one by value.
  const std::string source = R"(
import /std/ffi/*
import /std/maybe/*

[unsafe, effects(heap_alloc, io_out), return<int>]
main() {
  [Pointer<i32> mut] cell{/std/intrinsics/memory/alloc<i32>(1)}
  assign(dereference(cell), 42)
  [RawPointer<i32>] raw{rawFrom<i32>(cell)}
  /std/intrinsics/memory/free(cell)
  print_line(checked(raw).isEmpty())
  return(0)
}
)";
  const std::string expected = "0\n";
  const std::string srcPath = writeTemp("narrow_integers_raw_stale.prime", source);
  const std::string vmOut = (testScratchPath("") / "narrow_integers_raw_stale.vm.txt").string();
  CHECK(runCommand("./primec --emit=vm " + quoteShellArg(srcPath) + " --entry /main > " +
                   quoteShellArg(vmOut)) == 0);
  CHECK(readFile(vmOut) == expected);
  const std::string exePath = (testScratchPath("") / "primec_narrow_integers_raw_stale").string();
  const std::string exeOut = exePath + ".txt";
  CHECK(runCommand("./primec --emit=optexe " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(exePath) + " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(exePath) + " > " + quoteShellArg(exeOut)) == 0);
  CHECK(readFile(exeOut) == expected);
#if defined(__APPLE__) && (defined(__aarch64__) || defined(__arm64__))
  const std::string nativePath =
      (testScratchPath("") / "primec_narrow_integers_raw_stale_native").string();
  const std::string nativeOut = nativePath + ".txt";
  CHECK(runCommand("./primec --emit=native " + quoteShellArg(srcPath) + " -o " +
                   quoteShellArg(nativePath) + " --entry /main") == 0);
  CHECK(runCommand(quoteShellArg(nativePath) + " > " + quoteShellArg(nativeOut)) == 0);
  CHECK(readFile(nativeOut) == expected);
#endif
}
