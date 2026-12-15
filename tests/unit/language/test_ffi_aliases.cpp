#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"

#include "third_party/doctest.h"

#include <string>

using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.language.ffi_aliases");

namespace {

// Compiles `source` and returns its diagnostics ("" when it compiles) and, through `exitCode`, the exit code of a run.
std::string compileAndRun(const std::string &source, int &exitCode) {
  ScriptEngine engine;
  const auto script = engine.compileSource("/ffi_aliases.prime", source);
  if (!script.valid()) {
    return script.diagnostics();
  }
  const auto result = script.run();
  REQUIRE(result.ok);
  exitCode = result.exitCode;
  return "";
}

} // namespace

TEST_CASE("the C type aliases of /std/ffi are the types they name") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
import /std/ffi/*

[c_int]
twice([c_int] value) {
  return(multiply(value, 2))
}

[return<int>]
main() {
  [c_uint] big{convert<c_uint>(-1)}
  [c_char] tiny{convert<c_char>(200)}
  [c_short] shorty{convert<c_short>(70000)}
  [c_long] wide{-7}
  [c_ssize] signed_size{wide}
  [c_size] size{5}
  [c_ulong] unsigned_long{convert<c_ulong>(size)}
  [i32] plain{twice(21)}
  [u32] same_width{big}
  [i64] same_long{signed_size}
  if(equal(convert<i32>(tiny), -56) && equal(convert<i32>(shorty), 4464) && equal(plain, 42) &&
         equal(convert<i64>(same_width), 4294967295) && equal(same_long, -7) && equal(unsigned_long, size),
     then() { return(1) },
     else() { return(0) })
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.empty(), diagnostics);
  CHECK(exitCode == 1);
}

TEST_CASE("c_void is an empty type and CppError carries a code") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
import /std/ffi/*

[return<int>]
main() {
  [CppError] error{CppError{[code] 7}}
  [c_void] nothing{c_void{}}
  return(error.code)
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.empty(), diagnostics);
  CHECK(exitCode == 7);
}

TEST_CASE("a C type alias needs the /std/ffi import") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
[return<int>]
main() {
  [c_int] value{1}
  return(value)
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.find("c_int") != std::string::npos, diagnostics);
  CHECK(exitCode == -1);
}

TEST_CASE("a C type alias does not mix with another width") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
import /std/ffi/*

[return<int>]
main() {
  [c_short] a{1}
  [c_int] b{2}
  [c_int] c{plus(a, b)}
  return(c)
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.find("cannot be mixed") != std::string::npos, diagnostics);
}

TEST_CASE("a RawPointer is a copyable, comparable address and null is 0") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
import /std/ffi/*

[RawPointer<c_void>]
make_raw([u64] address) {
  return(RawPointer<c_void>{[address] address})
}

[bool]
is_null([RawPointer<c_void>] pointer) {
  return(equal(pointer.address, 0))
}

[return<int>]
main() {
  [RawPointer<c_void>] none{make_raw(0)}
  [RawPointer<c_void>] some{make_raw(4096)}
  [RawPointer<c_void>] copy{some}
  [RawPointer<RawPointer<c_void>>] out{RawPointer<RawPointer<c_void>>{}}
  if(is_null(none) && !is_null(some) && equal(copy.address, some.address) && is_null(RawPointer<c_void>{}) &&
         equal(out.address, 0),
     then() { return(1) },
     else() { return(0) })
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.empty(), diagnostics);
  CHECK(exitCode == 1);
}

TEST_CASE("a RawPointer cannot be dereferenced or indexed in safe code") {
  const char *uses[] = {"dereference(raw)", "at(raw, 0)"};
  for (const char *use : uses) {
    int exitCode = -1;
    const std::string diagnostics =
        compileAndRun(std::string("import /std/ffi/*\n\n[return<int>]\nmain() {\n  "
                                  "[RawPointer<i32>] raw{RawPointer<i32>{}}\n  [i32] value{") +
                          use + "}\n  return(value)\n}\n",
                      exitCode);
    CHECK_MESSAGE(!diagnostics.empty(), use);
    CHECK(exitCode == -1);
  }
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(
      "import /std/ffi/*\n\n[return<int>]\nmain() {\n  [RawPointer<i32>] raw{RawPointer<i32>{}}\n  "
      "[i32] value{dereference(raw)}\n  return(value)\n}\n",
      exitCode);
  CHECK_MESSAGE(diagnostics.find("RawPointer<T> cannot be dereferenced in safe code") !=
                    std::string::npos,
                diagnostics);
}

TEST_CASE("checked turns the address 0 into none and any other address into some") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
import /std/ffi/*
import /std/maybe/*

[unsafe, effects(heap_alloc), return<int>]
main() {
  [Pointer<i32> mut] cell{/std/intrinsics/memory/alloc<i32>(1)}
  [RawPointer<i32>] null_raw{RawPointer<i32>{}}
  [RawPointer<i32>] raw{rawFrom<i32>(cell)}
  [RawPointer<i32>] made_up{RawPointer<i32>{[address] 4096}}
  if(checked(null_raw).isEmpty() && !checked(raw).isEmpty() && !checked(made_up).isEmpty(),
     then() { return(1) },
     else() { return(0) })
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.empty(), diagnostics);
  CHECK(exitCode == 1);
}

TEST_CASE("read and write go through a raw address in unsafe code") {
  int exitCode = -1;
  const std::string diagnostics = compileAndRun(R"(
import /std/ffi/*

[unsafe, effects(heap_alloc), return<int>]
main() {
  [Pointer<i32> mut] cell{/std/intrinsics/memory/alloc<i32>(1)}
  assign(dereference(cell), 42)
  [RawPointer<i32>] raw{rawFrom<i32>(cell)}
  [i32] before{read(raw)}
  write(raw, 7)
  if(equal(before, 42) && equal(dereference(cell), 7) && equal(read(raw), 7),
     then() { return(1) },
     else() { return(0) })
}
)",
                                                exitCode);
  CHECK_MESSAGE(diagnostics.empty(), diagnostics);
  CHECK(exitCode == 1);
}

TEST_CASE("the unsafe RawPointer operations are rejected in safe code") {
  const char *uses[] = {
      "[i32] value{read(raw)}", "write(raw, 1)", "[Maybe<Pointer<i32>>] checked_raw{checked(raw)}"};
  for (const char *use : uses) {
    int exitCode = -1;
    const std::string diagnostics = compileAndRun(
        std::string("import /std/ffi/*\nimport /std/maybe/*\n\n[return<int>]\nmain() {\n  "
                    "[RawPointer<i32>] raw{RawPointer<i32>{}}\n  ") +
            use + "\n  return(0)\n}\n",
        exitCode);
    CHECK_MESSAGE(!diagnostics.empty(), use);
    CHECK(exitCode == -1);
  }
}

TEST_CASE(
    "a pointer becomes a number only in unsafe code and only a u64 address becomes a pointer") {
  int exitCode = -1;
  std::string diagnostics = compileAndRun(R"(
[effects(heap_alloc), return<int>]
main() {
  [Pointer<i32>] cell{/std/intrinsics/memory/alloc<i32>(1)}
  [u64] address{convert<u64>(cell)}
  return(0)
}
)",
                                          exitCode);
  CHECK_MESSAGE(diagnostics.find("convert of a pointer requires an unsafe definition") !=
                    std::string::npos,
                diagnostics);
  diagnostics = compileAndRun(R"(
[unsafe, return<int>]
main() {
  [i32] address{5}
  [Pointer<i32>] cell{/std/intrinsics/memory/reinterpret<i32>(address)}
  return(0)
}
)",
                              exitCode);
  CHECK_MESSAGE(diagnostics.find("reinterpret requires pointer target") != std::string::npos,
                diagnostics);
}

TEST_SUITE_END();
