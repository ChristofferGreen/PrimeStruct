#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.vm.c_struct_layout");

namespace {

const char *Main0 = "\n[return<int>]\nmain() {\n  return(0)\n}\n";

// Dumps the semantic product of `source`; returns the compiler's exit code and fills the dump and the diagnostics.
int dumpProduct(const std::string &name,
                const std::string &source,
                std::string &out,
                std::string &errors) {
  const std::string srcPath = writeTemp("c_struct_layout_" + name + ".prime", source);
  const std::string outPath =
      (testScratchPath("") / ("c_struct_layout_" + name + ".out.txt")).string();
  const std::string errPath =
      (testScratchPath("") / ("c_struct_layout_" + name + ".err.txt")).string();
  const int code =
      runCommand("./primec --dump-stage semantic-product " + quoteShellArg(srcPath) +
                 " --entry /main > " + quoteShellArg(outPath) + " 2> " + quoteShellArg(errPath));
  out = readFile(outPath);
  errors = readFile(errPath);
  return code;
}

void checkRejected(const std::string &name,
                   const std::string &declarations,
                   const std::string &message) {
  std::string out;
  std::string errors;
  CHECK(dumpProduct(name, declarations + Main0, out, errors) != 0);
  CHECK(errors.find(message) != std::string::npos);
}

} // namespace

TEST_CASE("layout(c) structs publish their C-ABI size, alignment and offsets") {
  const std::string source = R"([struct layout(c)]
Inner {
  [i32] x{0}
  [u8] y{0}
}

[struct layout(c) packed]
Wire {
  [u8] tag{0}
  [i32] value{0}
}

[struct layout(c) align(16)]
Wide {
  [i32] a{0}
}

[struct layout(c)]
Outer {
  [u8] flag{0}
  [Inner] in{Inner{}}
  [f64] d{0.0}
}

[struct layout(c)]
Cell {
  [bool] used{false}
  [u64] id{0}
  [f32] weight{0.0}
}
)";
  std::string out;
  std::string errors;
  CHECK(dumpProduct("published", source + Main0, out, errors) == 0);
  CHECK(out.find("layout_c size=8 align=4 fields=[x@0,y@4]") != std::string::npos);
  CHECK(out.find("layout_c size=5 align=1 fields=[tag@0,value@1]") != std::string::npos);
  CHECK(out.find("layout_c size=16 align=16 fields=[a@0]") != std::string::npos);
  CHECK(out.find("layout_c size=24 align=8 fields=[flag@0,in@4,d@16]") != std::string::npos);
  CHECK(out.find("layout_c size=24 align=8 fields=[used@0,id@8,weight@16]") != std::string::npos);
  // The dump is deterministic.
  std::string again;
  CHECK(dumpProduct("published_again", source + Main0, again, errors) == 0);
  CHECK(out.find("layout_c") != std::string::npos);
  CHECK(again.substr(again.find("definitions[0]")) == out.substr(out.find("definitions[0]")));
}

TEST_CASE("a layout(c) struct publishes the real widths of its narrow integer fields") {
  std::string out;
  std::string errors;
  CHECK(dumpProduct("narrow",
                    "[struct layout(c)]\nNarrow {\n  [i8] a{0}\n  [i16] b{0}\n  [u16] c{0}\n  "
                    "[u32] d{0}\n}\n" +
                        std::string(Main0),
                    out,
                    errors) == 0);
  CHECK(out.find("layout_c size=12 align=4 fields=[a@0,b@2,c@4,d@8]") != std::string::npos);
}

TEST_CASE("a struct without layout(c) publishes no C layout") {
  std::string out;
  std::string errors;
  CHECK(dumpProduct(
            "plain", "[struct]\nPlain {\n  [i32] x{0}\n}\n" + std::string(Main0), out, errors) ==
        0);
  CHECK(out.find("layout_c") == std::string::npos);
}

TEST_CASE("layout(c) fields must be C-ABI types") {
  checkRejected("string_field",
                "[struct layout(c)]\nBad {\n  [string] s{\"\"}\n}\n",
                "layout(c) struct field of type string is not a C-ABI type (s): /Bad");
  checkRejected("array_field",
                "[struct layout(c)]\nBad {\n  [array<i32>] a{array<i32>{}}\n}\n",
                "layout(c) struct field of type array<i32> is not a C-ABI type (a): /Bad");
  checkRejected(
      "plain_struct_field",
      "[struct]\nPlain {\n  [i32] x{0}\n}\n\n[struct layout(c)]\nBad {\n  [Plain] p{Plain{}}\n}\n",
      "layout(c) struct field of type Plain is not a C-ABI type (p): /Bad");
  checkRejected("untyped_field",
                "[struct layout(c)]\nBad {\n  [mut] n{1}\n}\n",
                "layout(c) field n needs an explicit C-ABI type: /Bad");
}

TEST_CASE("the layout transforms are checked by name") {
  checkRejected("packed_alone",
                "[struct packed]\nBad {\n  [i32] x{0}\n}\n",
                "packed requires layout(c): /Bad");
  checkRejected("align_alone",
                "[struct align(8)]\nBad {\n  [i32] x{0}\n}\n",
                "align requires layout(c): /Bad");
  checkRejected("align_three",
                "[struct layout(c) align(3)]\nBad {\n  [i32] x{0}\n}\n",
                "align(3) must be a power of two: /Bad");
  checkRejected("layout_other",
                "[struct layout(rust)]\nBad {\n  [i32] x{0}\n}\n",
                "layout takes c, as in layout(c): /Bad");
  checkRejected("layout_twice",
                "[struct layout(c) layout(c)]\nBad {\n  [i32] x{0}\n}\n",
                "duplicate layout transform: /Bad");
  checkRejected("layout_template",
                "[struct layout(c)]\nBad<T> {\n  [i32] x{0}\n}\n",
                "layout(c) struct cannot be generic");
  checkRejected("layout_function",
                "[layout(c) return<int>]\nbad() {\n  return(1)\n}\n",
                "layout(c) must mark a struct: /bad");
}

namespace {

const char *PointSource = R"([namespace extern(abi="c", header="c_struct_layout_point.h")]
geometry {
  [struct layout(c)]
  Point {
    [u8] tag{0}
    [i32] x{0}
    [f64] w{0.0}
  }
}

[return<int>]
main() {
  return(42)
}
)";

// Builds PointSource as an optexe binary against a header with `fields` in the struct; returns the compiler's exit code
// and the compiler's diagnostics, and runs the executable (when it was built) into `runExit`.
int buildAgainstHeader(const std::string &name,
                       const std::string &fields,
                       std::string &errors,
                       int &runExit) {
  writeTemp("c_struct_layout_point.h",
            "#pragma once\n#include <stdint.h>\nstruct Point {\n" + fields + "};\n");
  const std::string srcPath = writeTemp("c_struct_layout_" + name + ".prime", PointSource);
  const std::string exePath = (testScratchPath("") / ("c_struct_layout_" + name + ".exe")).string();
  const std::string errPath =
      (testScratchPath("") / ("c_struct_layout_" + name + ".err.txt")).string();
  const int code =
      runCommand("./primec --emit=optexe " + quoteShellArg(srcPath) + " -o " +
                 quoteShellArg(exePath) + " --entry /main 2> " + quoteShellArg(errPath));
  errors = readFile(errPath);
  runExit = code == 0 ? runCommand(quoteShellArg(exePath)) : -1;
  return code;
}

} // namespace

TEST_CASE("optexe builds a layout(c) struct against a matching C header") {
  std::string errors;
  int runExit = 0;
  CHECK(buildAgainstHeader(
            "header_match", "  uint8_t tag;\n  int32_t x;\n  double w;\n", errors, runExit) == 0);
  CHECK(runExit == 42);
}

TEST_CASE("optexe rejects a C header whose field order differs") {
  std::string errors;
  int runExit = 0;
  CHECK(buildAgainstHeader(
            "header_order", "  int32_t x;\n  uint8_t tag;\n  double w;\n", errors, runExit) != 0);
  CHECK(
      errors.find(
          "layout(c) struct Point differs from c_struct_layout_point.h: offset of tag must be 0") !=
      std::string::npos);
}

TEST_CASE("optexe rejects a C header whose struct has another size") {
  std::string errors;
  int runExit = 0;
  CHECK(buildAgainstHeader(
            "header_size", "  uint8_t tag;\n  int32_t x;\n  float w;\n", errors, runExit) != 0);
  CHECK(errors.find(
            "layout(c) struct Point differs from c_struct_layout_point.h: sizeof must be 16") !=
        std::string::npos);
}

TEST_SUITE_END();
