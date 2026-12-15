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

TEST_SUITE_END();
