#include "../test_compile_run_helpers.h"

TEST_SUITE_BEGIN("primestruct.compile.run.bindings");

TEST_CASE("reads back a local i32 binding value") {
  const std::string source = R"(
[return<int>]
main() {
  [i32] value{5i32}
  return(value)
}
)";
  const std::string srcPath = writeTemp("compile_binding.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 5);
}

TEST_CASE("a struct binding from a nested struct field copies it on every backend") {
  // `b` and `w.inner` must not share storage: 7 * 16 + 1 for a copy, 1 * 16 + 1 for an alias.
  const std::string source = R"(
[struct]
Sample {
  [i32] x{0}
  [i32] y{0}
}

[struct]
Wrapper {
  [Sample] inner{Sample{}}
  [i32] last{0}
}

[return<int>]
main() {
  [Wrapper mut] w{Wrapper{[inner] Sample{[x] 7}}}
  [Sample mut] b{w.inner}
  w.inner.x = 1
  [Sample mut] c{w.inner}
  c.x = 5
  return(b.x * 16 + w.inner.x + c.x * 0)
}
)";
  const std::string srcPath = writeTemp("compile_nested_field_copy.prime", source);
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main") == 113);
  for (const char *emit : {"native", "exe", "optexe"}) {
    CAPTURE(emit);
    const std::string binary =
        (testScratchPath("") / (std::string("primec_nested_field_copy_") + emit)).string();
    CHECK(runCommand(std::string("./primec --emit=") + emit + " " + srcPath + " -o " + binary +
                     " --entry /main") == 0);
    CHECK(runCommand(binary) == 113);
  }
}

TEST_CASE("bare zero-arg calls resolve as invocations") {
  const std::string source = R"(
[return<int>]
forty() {
  return(40i32)
}

[return<int>]
one() {
  return(1i32)
}

[return<int>]
main() {
  forty
  return(plus(forty, one))
}
)";
  const std::string srcPath = writeTemp("compile_bare_zero_arg_calls.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(vmCmd) == 41);
}

TEST_CASE("typeof-derived local field types resolve") {
  const std::string source = R"(
[struct]
Holder() {
  [i32] seed{2i32}
  [type] ValueT { typeof<seed> }
  [ValueT] copy{3i32}
}

[return<int>]
id([i32] value) {
  [type] ValueT { typeof<value> }
  [ValueT] copy{value}
  return(copy)
}

[return<int>]
main() {
  [i32] value{7i32}
  [type] LocalT { typeof<value> }
  [LocalT] copy{value}
  [Holder] holder{Holder{}}
  return(plus(id(copy), holder.copy))
}
)";
  const std::string srcPath = writeTemp("compile_typeof_type_locals.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(vmCmd) == 10);
}

TEST_CASE("local generated struct") {
  const std::string source = R"(
[return<int>]
sum_pair([i32] left, [i32] right) {
  [type] LeftT { typeof<left> }
  [type] RightT { typeof<right> }
  [struct] PairT {
    [LeftT] first{0i32}
    [RightT] second{0i32}
  }
  [PairT] pair{PairT{left, right}}
  return(plus(pair.first, pair.second))
}

[return<int>]
main() {
  return(sum_pair(4i32, 5i32))
}
)";
  const std::string srcPath = writeTemp("compile_local_generated_struct.prime", source);

  const std::string vmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(vmCmd) == 9);
}

TEST_CASE("emits stable IR names for specialized local generated struct") {
  const std::string source = R"(
[return<T>]
sum_pair<T>([T] left, [T] right) {
  [type] LeftT { typeof<left> }
  [type] RightT { typeof<right> }
  [struct] PairT {
    [LeftT] first{0i32}
    [RightT] second{0i32}
  }
  [PairT] pair{PairT{left, right}}
  return(plus(pair.first, pair.second))
}

[return<int>]
main() {
  return(sum_pair<i32>(4i32, 5i32))
}
)";
  const std::string srcPath =
      writeTemp("compile_local_generated_struct_identity.prime", source);
  const std::filesystem::path irPath =
      testScratchPath("primec_local_generated_struct_identity.psir");

  const std::string compileCmd =
      "./primec --emit=ir " + srcPath + " -o " + irPath.string() +
      " --entry /main";
  CHECK(runCommand(compileCmd) == 0);
  const std::string ir = readFile(irPath.string());
  CHECK(ir.find("/sum_pair__t") != std::string::npos);
  CHECK(ir.find("/PairT") != std::string::npos);
  CHECK(ir.find("LeftT") == std::string::npos);
  CHECK(ir.find("RightT") == std::string::npos);
}

TEST_CASE("compiles with struct definition") {
  const std::string source = R"(
[struct]
data() {
  [i32] value{1i32}
}

[return<int>]
main() {
  return(7i32)
}
)";
  const std::string srcPath = writeTemp("compile_struct.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 7);
}

TEST_CASE("assign to mutable binding") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  assign(value, 6i32)
  return(value)
}
)";
  const std::string srcPath = writeTemp("compile_assign.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 6);
}

TEST_CASE("assign() writes through a Reference<T>") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{1i32}
  [Reference<i32> mut] ref{location(value)}
  assign(ref, 9i32)
  return(value)
}
)";
  const std::string srcPath = writeTemp("compile_assign_ref.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 9);
}

TEST_CASE("location on reference") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{8i32}
  [Reference<i32> mut] ref{location(value)}
  [Pointer<i32>] ptr{location(ref)}
  return(dereference(ptr))
}
)";
  const std::string srcPath = writeTemp("compile_ref_location.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 8);
}

TEST_CASE("reference arithmetic") {
  const std::string source = R"(
[return<int>]
main() {
  [i32 mut] value{4i32}
  [Reference<i32> mut] ref{location(value)}
  assign(ref, plus(ref, 3i32))
  return(ref)
}
)";
  const std::string srcPath = writeTemp("compile_ref_arith.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 7);
}

TEST_CASE("array reference helpers") {
  const std::string source = R"(
[return<int>]
main() {
  [array<i32>] values{array<i32>(2i32, 7i32)}
  [Reference<array<i32>>] ref{location(values)}
  return(plus(count(ref), at(ref, 1i32)))
}
)";
  const std::string srcPath = writeTemp("compile_array_ref_helpers.prime", source);
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(compileCmd) == 9);
}

TEST_SUITE_END();
