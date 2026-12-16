#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.foreign_call");

namespace {

// Lowers `source` for the optimized C++ emitters and dumps the lowered IR; returns the compiler's exit code and fills
// the dump and the diagnostics.
int lowerToIr(const std::string &name,
              const std::string &source,
              std::string &out,
              std::string &errors) {
  const std::string srcPath = writeTemp("foreign_call_" + name + ".prime", source);
  const std::string outPath =
      (testScratchPath("") / ("foreign_call_" + name + ".out.txt")).string();
  const std::string errPath =
      (testScratchPath("") / ("foreign_call_" + name + ".err.txt")).string();
  const int code =
      runCommand("./primec --emit=optcpp --dump-stage ir_lowered " + quoteShellArg(srcPath) +
                 " --entry /main -o " + quoteShellArg(outPath + ".cpp") + " > " +
                 quoteShellArg(outPath) + " 2> " + quoteShellArg(errPath));
  out = readFile(outPath);
  errors = readFile(errPath);
  return code;
}

void checkRejected(const std::string &name,
                   const std::string &declarations,
                   const std::string &call,
                   const std::string &message) {
  const std::string source = declarations + "\n[unsafe, effects(ffi), return<int>]\nmain() {\n  " +
                             call + "\n  return(0)\n}\n";
  std::string out;
  std::string errors;
  CHECK(lowerToIr(name, source, out, errors) != 0);
  CHECK_MESSAGE(errors.find(message) != std::string::npos, errors);
}

} // namespace

TEST_CASE("calls of every scalar kind lower to CallForeign with an import of the declaration") {
  const std::string source = R"([namespace extern(abi="c", lib="m", header="mylib.h")]
mylib {
  [return<i32>]
  c_add([i32] a, [i32] b) {}

  [return<u8>]
  c_low([u32] value) {}

  [return<f64>]
  c_scale([f64] x, [f32] y, [bool] flag) {}

  [return<void>]
  c_tick([i64] n, [u16] w, [i8] c) {}
}

[extern(symbol="renamed_fn", abi="c"), return<i16>]
local_name([u64] big) {}

[unsafe, effects(ffi), return<int>]
main() {
  /mylib/c_tick(1, 2, 3)
  local_name(7)
  /mylib/c_low(300)
  /mylib/c_scale(1.5, 2.5f, true)
  return(/mylib/c_add(4, 5))
}
)";
  std::string out;
  std::string errors;
  REQUIRE_MESSAGE(lowerToIr("scalars", source, out, errors) == 0, errors);
  CHECK(out.find("foreign_imports: 5\n") != std::string::npos);
  CHECK(out.find("  0: c c_tick(i64, u16, i8) -> void lib=m header=mylib.h\n") !=
        std::string::npos);
  CHECK(out.find("  1: c renamed_fn(u64) -> i16\n") != std::string::npos);
  CHECK(out.find("  2: c c_low(u32) -> u8 lib=m header=mylib.h\n") != std::string::npos);
  CHECK(out.find("  3: c c_scale(f64, f32, bool) -> f64 lib=m header=mylib.h\n") !=
        std::string::npos);
  CHECK(out.find("  4: c c_add(i32, i32) -> i32 lib=m header=mylib.h\n") != std::string::npos);
  CHECK(out.find("CallForeign 0 c_tick") != std::string::npos);
  CHECK(out.find("CallForeign 1 renamed_fn") != std::string::npos);
  CHECK(out.find("CallForeign 4 c_add") != std::string::npos);
  // The i16 result is cut to its width: a shift left and a signed shift right by 16 follow the call.
  CHECK(out.find("CallForeign 1 renamed_fn\n  0006  PushI32 16\n  0007  ShlI32\n  0008  PushI32 "
                 "16\n  0009  ShrI32") != std::string::npos);
}

TEST_CASE("two calls of one foreign function share one import") {
  const std::string source = R"([extern(abi="c"), return<i32>]
c_twice([i32] x) {}

[unsafe, effects(ffi), return<int>]
main() {
  c_twice(1)
  return(c_twice(2))
}
)";
  std::string out;
  std::string errors;
  REQUIRE_MESSAGE(lowerToIr("shared_import", source, out, errors) == 0, errors);
  CHECK(out.find("foreign_imports: 1\n") != std::string::npos);
  CHECK(out.find("  0: c c_twice(i32) -> i32\n") != std::string::npos);
}

TEST_CASE("a foreign call of abi cpp is rejected with a named diagnostic") {
  checkRejected("abi_cpp",
                "[extern(abi=\"cpp\"), return<i32>]\ncxx_fn([i32] x) {}\n",
                "cxx_fn(1)",
                "foreign call of abi cpp is not supported yet: /cxx_fn");
}

TEST_CASE("a string parameter of a foreign call is rejected with a named diagnostic") {
  checkRejected("string_param",
                "[extern(abi=\"c\"), return<i32>]\nc_len([string] text) {}\n",
                "c_len(\"abc\")",
                "foreign parameter of type string is not a C-ABI value: /c_len");
}

TEST_CASE("a struct parameter of a foreign call is rejected as passed by value") {
  checkRejected(
      "struct_param",
      "[struct layout(c)]\nPair {\n  [i32] a{0}\n  [i32] b{0}\n}\n\n[extern(abi=\"c\"), "
      "return<i32>]\nc_take([Pair] pair) {}\n",
      "c_take(Pair{[a] 1, [b] 2})",
      "foreign parameter of type Pair is a struct passed by value, which is not supported yet "
      "(pass RawPointer<Pair>): /c_take");
}

TEST_CASE("a struct result of a foreign call is rejected with a named diagnostic") {
  checkRejected("struct_result",
                "[struct]\nPair {\n  [i32] a{0}\n  [i32] b{0}\n}\n\n[extern(abi=\"c\"), "
                "return<Pair>]\nc_pair() {}\n",
                "c_pair()",
                "foreign result of type Pair is not a C-ABI value: /c_pair");
}

TEST_CASE("one symbol declared with two signatures in a program is rejected") {
  checkRejected("two_signatures",
                "[extern(symbol=\"c_dup\", abi=\"c\"), return<i32>]\nfirst([i32] x) {}\n\n"
                "[extern(symbol=\"c_dup\", abi=\"c\"), return<i64>]\nsecond([i32] x) {}\n",
                "first(1)\n  second(2)",
                "foreign symbol c_dup is declared with two signatures: /second");
}
