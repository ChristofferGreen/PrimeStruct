#include "primec/embed/Script.h"
#include "primec/embed/ScriptEngine.h"

#include "third_party/doctest.h"

#include <string>

using primec::embed::ScriptEngine;

TEST_SUITE_BEGIN("primestruct.language.integer_literals");

namespace {

// Runs `prelude` plus a `main` with `body` and returns its exit code, or -1 when the program does not compile (the
// diagnostics land in `diagnosticsOut`).
int runMain(const std::string &body, std::string *diagnosticsOut = nullptr, const std::string &prelude = "") {
  ScriptEngine engine;
  const std::string source = prelude + "\n[i32]\nmain() {\n" + body + "\n}\n";
  const auto script = engine.compileSource("/integer_literals.prime", source);
  if (!script.valid()) {
    if (diagnosticsOut != nullptr) {
      *diagnosticsOut = script.diagnostics();
    }
    return -1;
  }
  const auto result = script.run();
  REQUIRE(result.ok);
  return result.exitCode;
}

std::string diagnosticsFor(const std::string &body, const std::string &prelude = "") {
  std::string diagnostics;
  CHECK(runMain(body, &diagnostics, prelude) == -1);
  return diagnostics;
}

} // namespace

TEST_CASE("a plain literal is an i64 binding initializer, return value and argument") {
  const std::string prelude = R"(
[i64 effects(none)]
five() {
  return(5)
}

[i64 effects(none)]
twice([i64] value) {
  return(value + value)
}
)";
  CHECK(runMain("  [i64 mut] x{7}\n  assign(x, 9)\n  return(convert<i32>(x + five() + twice(3)))", nullptr, prelude) ==
        20);
  CHECK(runMain("  return(convert<i32>(twice(-2)))", nullptr, prelude) == -4);
  // A negative literal initializes a mutable i64 binding, including one that is returned.
  CHECK(
      runMain("  return(convert<i32>(pick() - 1))",
              nullptr,
              prelude +
                  "\n[i64 effects(none)]\npick() {\n  [i64 mut] first{-1}\n  return(first)\n}\n") ==
      -2);
}

TEST_CASE("a plain literal is a u64 or f64 binding initializer and argument") {
  const std::string prelude = R"(
[u64 effects(none)]
bump([u64] value) {
  return(value + 1)
}

[f64 effects(none)]
double_it([f64] value) {
  return(value + value)
}
)";
  CHECK(runMain("  [u64] a{4}\n  return(convert<i32>(bump(a) + bump(10)))", nullptr, prelude) == 16);
  CHECK(runMain("  [f64] h{double_it(6)}\n  [f64] one{1}\n  return(convert<i32>(h + one))", nullptr, prelude) == 13);
}

TEST_CASE("a plain literal compared with a u8 takes the u8 type") {
  const std::string prelude = R"(
[bool effects(none)]
is_n([u8] byte) {
  return(byte == 110)
}

[u8 effects(none)]
newline() {
  return(10)
}
)";
  CHECK(runMain("  [u8] b{110}\n  if(is_n(b) && b != 103 && newline() == 10, then() { return(1) }, else() { return(0) })",
                nullptr, prelude) == 1);
  CHECK(runMain("  [u8] b{20}\n  if(b < 255 && 3 < b, then() { return(1) }, else() { return(0) })", nullptr, prelude) == 1);
  CHECK(runMain("  [u8] b{200}\n  return(convert<i32>(b + 100))", nullptr, prelude) == 44);
}

TEST_CASE("a plain literal that does not fit the expected type is diagnosed") {
  CHECK(diagnosticsFor("  [u8] b{1}\n  if(b == 300, then() { return(1) }, else() { return(0) })")
            .find("integer literal 300 does not fit u8") != std::string::npos);
  CHECK(diagnosticsFor("  [u8] b{300}\n  return(0)").find("integer literal 300 does not fit u8") != std::string::npos);
  CHECK(diagnosticsFor("  [u64] b{-1}\n  return(0)").find("integer literal -1 does not fit u64") != std::string::npos);
}

TEST_CASE("a plain literal still picks the i32 overload and mixed typed values stay rejected") {
  const std::string prelude = R"(
[i32 effects(none)]
pick([i32] value) {
  return(1)
}

[i32 effects(none)]
pick([i64] value) {
  return(2)
}
)";
  CHECK(runMain("  return(pick(5))", nullptr, prelude) == 1);
  CHECK(!diagnosticsFor("  [i32] a{1}\n  [i64] b{a}\n  return(0)").empty());
  CHECK(!diagnosticsFor("  [u8] a{1u8}\n  [i32] b{2}\n  if(a == b, then() { return(1) }, else() { return(0) })")
             .empty());
}

TEST_CASE("an explicit i32 suffix keeps its type where a wider type is expected") {
  CHECK(diagnosticsFor("  [i64] x{5i32}\n  return(0)").find("binding initializer type mismatch") !=
        std::string::npos);
  CHECK(diagnosticsFor("  [u64] x{5i32}\n  return(0)").find("binding initializer type mismatch") !=
        std::string::npos);
  CHECK(diagnosticsFor("  [f64] x{5i32}\n  return(0)").find("binding initializer type mismatch") !=
        std::string::npos);
  CHECK(runMain("  [i64] x{5}\n  return(convert<i32>(x))") == 5);
}

TEST_CASE("a plain literal beyond i32 takes an expected i64 or u64") {
  CHECK(runMain("  [i64] big{5000000000}\n  return(convert<i32>(big / 1000000000))") == 5);
  CHECK(runMain("  [i64] low{-5000000000}\n  return(convert<i32>(low / -1000000000))") == 5);
  CHECK(runMain("  [u64] n{3000000000}\n  return(convert<i32>(n / 1000000000))") == 3);
  CHECK(
      runMain(
          "  [u64] top{18446744073709551615}\n  return(convert<i32>(top / 6148914691236517205))") ==
      3);
  CHECK(runMain("  [u64] n{4}\n  return(convert<i32>((n + 5000000000) / 1000000000))") == 5);
  const std::string prelude = R"(
[i64 effects(none)]
wide() {
  return(6000000000)
}

[i64 effects(none)]
halve([i64] value) {
  return(value / 2)
}
)";
  CHECK(
      runMain("  return(convert<i32>(halve(wide()) / 1000000000 + halve(4000000000) / 2000000000))",
              nullptr,
              prelude) == 4);
}

TEST_CASE("a plain literal beyond i32 without an i64 or u64 type is out of range") {
  CHECK(diagnosticsFor("  return(5000000000)").find("integer literal out of range") !=
        std::string::npos);
  CHECK(diagnosticsFor("  [i32] x{5000000000}\n  return(0)").find("integer literal out of range") !=
        std::string::npos);
  CHECK(diagnosticsFor("  [u8] b{5000000000}\n  return(0)")
            .find("integer literal 5000000000 does not fit u8") != std::string::npos);
  CHECK(diagnosticsFor("  [i64] x{9223372036854775808}\n  return(0)")
            .find("integer literal 9223372036854775808 does not fit i64") != std::string::npos);
  CHECK(diagnosticsFor("  [u64] x{18446744073709551616}\n  return(0)")
            .find("integer literal out of range") != std::string::npos);
  CHECK(diagnosticsFor("  [i64] x{-9223372036854775809}\n  return(0)")
            .find("integer literal out of range") != std::string::npos);
}

TEST_CASE("an explicit i32 suffix beyond i32 stays out of range") {
  CHECK(diagnosticsFor("  [i64] x{5000000000i32}\n  return(0)")
            .find("integer literal out of range") != std::string::npos);
}

TEST_CASE(
    "a plain float literal is an f64 binding initializer, argument, return value and operand") {
  const std::string prelude = R"(
[f64 effects(none)]
half() {
  return(0.5)
}

[f64 effects(none)]
twice([f64] value) {
  return(value + value)
}
)";
  CHECK(runMain("  [f64] y{0.1}\n  if(y == 0.1f64, then() { return(1) }, else() { return(0) })") ==
        1);
  CHECK(runMain("  if(half() == 0.5f64, then() { return(1) }, else() { return(0) })",
                nullptr,
                prelude) == 1);
  CHECK(runMain("  if(twice(0.2) == 0.4f64, then() { return(1) }, else() { return(0) })",
                nullptr,
                prelude) == 1);
  CHECK(runMain("  [f64] r{2.5}\n  if(r * 10.0 + 1.0 == 26.0f64 && r != 0.1, then() { return(1) }, "
                "else() { return(0) })") == 1);
  CHECK(runMain("  [f64 mut] m{1.0}\n  assign(m, 0.3)\n  if(m == 0.3f64, then() { return(1) }, "
                "else() { return(0) })") == 1);
}

TEST_CASE("a plain float literal stays f32 without an f64 context and a suffix keeps its type") {
  const std::string prelude = R"(
[i32 effects(none)]
pick([f32] value) {
  return(1)
}

[i32 effects(none)]
pick([f64] value) {
  return(2)
}
)";
  CHECK(runMain("  [f32] s{0.1}\n  if(s == 0.1f32, then() { return(1) }, else() { return(0) })") ==
        1);
  CHECK(runMain("  return(pick(0.5))", nullptr, prelude) == 1);
  CHECK(runMain("  return(pick(0.5f64))", nullptr, prelude) == 2);
}

TEST_CASE("a plain float literal is an f64 method argument and keeps its digits in an f64 field") {
  const std::string prelude = R"(
[struct]
Box() {
  [f64 mut] v{0}

  [mut effects(none)]
  put([f64] x) {
    this.v = x
  }
}

[effects(none)]
take([f64] x) {
  [f64] ten{10.0}
  return(convert<i32>(x * ten))
}
)";
  CHECK(runMain("  [Box mut] b{Box{}}\n  b.put(2.5)\n  [f64] ten{10.0}\n"
                "  return(take(2.5) + convert<i32>(b.v * ten))",
                nullptr,
                prelude) == 50);
  CHECK(runMain("  [f64] a{2.5}\n  return(convert<i32>(a + a))") == 5);
}

TEST_CASE("a plain literal as the one positional brace-constructor value takes its field's type") {
  const std::string prelude = R"(
[struct]
Counter() {
  [i64] value{0}
}

[struct]
Rate() {
  [f64] value{1.0}
}
)";
  CHECK(runMain("  [Counter] c{Counter{5}}\n  return(convert<i32>(c.value))", nullptr, prelude) ==
        5);
  CHECK(runMain("  [Rate] r{Rate{0.1}}\n  if(r.value == 0.1f64, then() { return(1) }, else() { "
                "return(0) })",
                nullptr,
                prelude) == 1);
}

TEST_CASE(
    "a plain literal beside an i64 or f64 operand and in a typed if or result takes that type") {
  const std::string prelude = R"(
[f64 effects(none)]
factor() {
  [f64] value{19.0}
  return(value / 81.0)
}

[f64 effects(none)]
ratio() {
  return(19.0 / 81.0)
}

[i64 effects(none)]
pick([i64] v) {
  return(if(v < 10, then() { 1 }, else() { 0 }))
}
)";
  CHECK(runMain("  [i64] z{146097}\n  [i64] era{z / 146097}\n  return(convert<i32>(era + pick(z) + "
                "pick(3)))",
                nullptr,
                prelude) == 2);
  CHECK(runMain("  [i64] z{4}\n  if(z == 4, then() { return(1) }, else() { return(0) })",
                nullptr,
                prelude) == 1);
  CHECK(runMain(
            "  [f64] d{2.0}\n  [f64] a{1.0 + factor() * d / d}\n  return(convert<i32>(a * 1000.0))",
            nullptr,
            prelude) == 1234);
  CHECK(runMain("  [f64] h{19.0 / 81.0}\n  return(convert<i32>((h + ratio()) * 1000.0))",
                nullptr,
                prelude) == 469);
}

TEST_CASE("a plain literal beside an i64 operand that does not fit is diagnosed") {
  CHECK(diagnosticsFor("  [i64] z{1}\n  [i64] r{z + 18446744073709551615}\n  return(0)")
            .find("does not fit i64") != std::string::npos);
  CHECK(diagnosticsFor("  [i64] z{1}\n  [i32] r{z + 1}\n  return(0)").find("mismatch") !=
        std::string::npos);
}

TEST_CASE("a plain literal argument of a math builtin takes the type of the typed argument") {
  const std::string prelude = "import /std/math/*\n";
  CHECK(runMain("  [f64] x{16.0}\n  [f64] a{pow(x, 0.5)}\n  return(convert<i32>(a * 1000.0))",
                nullptr,
                prelude) == 4000);
  CHECK(runMain("  [f64] x{16.0}\n  [f64] a{pow(x, -0.5) * 1000.0}\n  return(convert<i32>(a))",
                nullptr,
                prelude) == 250);
  CHECK(
      runMain(
          "  [f64] x{16.0}\n  return(convert<i32>(max(0.5, x) + min(x, 1.5) + clamp(x, 0.0, 2.0)))",
          nullptr,
          prelude) == 19);
  CHECK(runMain("  [i64] x{16}\n  return(convert<i32>(max(x, 5) + min(3, x)))", nullptr, prelude) ==
        19);
}

TEST_CASE("a math builtin still rejects a literal that does not match the typed argument") {
  const std::string prelude = "import /std/math/*\n";
  CHECK(diagnosticsFor("  [i32] n{4}\n  [f64] a{pow(n, 0.5)}\n  return(0)", prelude).find("pow") !=
        std::string::npos);
  CHECK(diagnosticsFor("  [f64] x{4.0}\n  [f64] a{pow(x, 2)}\n  return(0)", prelude)
            .find("mixed int/float") != std::string::npos);
}

TEST_CASE("a plain literal beside a math builtin of a call takes the type of the call") {
  const std::string prelude = R"(
import /std/math/*

[f64 effects(none)]
w() {
  return(0.3)
}

[f64 effects(none)]
d() {
  return(2.0)
}

[i64 effects(none)]
n() {
  return(4i64)
}
)";
  CHECK(runMain("  [f64] a{exp(w()) - 1.0}\n  return(convert<i32>(a * 100.0))", nullptr, prelude) ==
        34);
  CHECK(runMain("  [f64] r{0.5}\n  [f64] a{exp(r * w()) - 1.0}\n  return(convert<i32>(a * 100.0))",
                nullptr,
                prelude) == 16);
  CHECK(runMain("  [f64] a{pow(0.9, 1.0 / d())}\n  return(convert<i32>(a * 100.0))",
                nullptr,
                prelude) == 94);
  CHECK(runMain("  [f64] a{sqrt(w()) + abs(w()) * 2.0 + max(w(), 1.0) - min(1.0, w())}\n  "
                "return(convert<i32>(a * 100.0))",
                nullptr,
                prelude) == 184);
  CHECK(
      runMain("  [i64] a{abs(n()) + 1}\n  [i64] b{max(n(), 3) - 1}\n  return(convert<i32>(a + b))",
              nullptr,
              prelude) == 8);
}

TEST_CASE("the branches of an if beside an i64 or f64 operand take that type") {
  const std::string prelude = R"(
[f64 effects(none)]
w() {
  return(0.5)
}
)";
  CHECK(runMain("  [i64] a{5}\n  [i64] b{a + if(a < 3, then() { 1 }, else() { 0 })}\n  "
                "[i64] c{a * if(a < 3, then() { 1 }, else() { 7 })}\n  return(convert<i32>(b + c))",
                nullptr,
                prelude) == 40);
  CHECK(runMain(
            "  [i64] a{5}\n  if(a == if(a < 3, then() { 1 }, else() { 5 }), then() { return(9) }, "
            "else() { return(1) })",
            nullptr,
            prelude) == 9);
  CHECK(runMain("  [i64] a{5}\n  [f64] x{w() + if(a < 3, then() { 1.5 }, else() { 2.5 })}\n  "
                "return(convert<i32>(x * 10.0))",
                nullptr,
                prelude) == 30);
}

TEST_CASE("an if operand beside an i64 operand rejects a branch that does not fit") {
  CHECK(diagnosticsFor("  [i64] a{5}\n  [i64] b{a + if(a < 3, then() { 18446744073709551615 }, "
                       "else() { 0 })}\n  return(0)")
            .find("does not fit i64") != std::string::npos);
}

TEST_CASE("a math builtin of a call still rejects an operand that is not a number") {
  const std::string prelude = R"(
import /std/math/*

[bool effects(none)]
flag() {
  return(true)
}
)";
  CHECK(diagnosticsFor("  [f64] a{exp(flag()) - 1.0}\n  return(0)", prelude)
            .find("exp requires float operands") != std::string::npos);
}

TEST_CASE("math builtins on i8, i16 and u16 are rejected by lowering for now") {
  for (const char *typeName : {"i8", "i16", "u16"}) {
    const std::string diagnostics = diagnosticsFor(std::string("  [") + typeName + "] a{5}\n  [" +
                                                       typeName + "] b{min(a, a)}\n  return(0)",
                                                   "import /std/math/*");
    CHECK_MESSAGE(diagnostics.find(std::string("unsupported scalar type ") + typeName) !=
                      std::string::npos,
                  diagnostics);
  }
}

namespace {

// Runs `return(1)` when `expr` equals `expected` (both written in source), so the exit code is 1 on a match.
int runEquals(const std::string &expr,
              const std::string &expected,
              const std::string &prelude = "") {
  return runMain("  return(if(equal(" + expr + ", " + expected + "), then() { 1 }, else() { 0 }))",
                 nullptr,
                 prelude);
}

} // namespace

TEST_CASE("struct fields of i8, i16, u16 and u32 hold the width boundaries and wrap on store") {
  const std::string prelude = R"([struct]
Narrow {
  [i8] a{0}
  [i16] b{0}
  [u16] c{0}
  [u32] d{0}
}
)";
  const std::string body =
      R"(  [Narrow mut] n{Narrow{[a] -128i8, [b] -32768i16, [c] 65535u16, [d] 4294967295u32}}
  if(n.a != -128i8) {
    return(1)
  }
  if(n.b != -32768i16) {
    return(2)
  }
  if(n.c != 65535u16) {
    return(3)
  }
  if(n.d != 4294967295u32) {
    return(4)
  }
  assign(n.a, 127i8)
  assign(n.b, 32767i16)
  assign(n.c, 0u16)
  assign(n.d, 0u32)
  assign(n.a, n.a + 1i8)
  assign(n.b, n.b + 1i16)
  assign(n.c, n.c - 1u16)
  assign(n.d, n.d - 1u32)
  if(n.a != -128i8) {
    return(5)
  }
  if(n.b != -32768i16) {
    return(6)
  }
  if(n.c != 65535u16) {
    return(7)
  }
  if(n.d != 4294967295u32) {
    return(8)
  }
  return(100)
)";
  CHECK(runMain(body, nullptr, prelude) == 100);
}

TEST_CASE("array<i16> elements and Pointer<u32> targets read and write at the width boundaries") {
  const std::string body = R"(  [array<i16>] values{array<i16>(-32768i16, 32767i16, 5i16)}
  if(values[0] != -32768i16) {
    return(1)
  }
  if(values[1] != 32767i16) {
    return(2)
  }
  if(count(values) != 3) {
    return(3)
  }
  [u32 mut] counter{4294967295u32}
  [Pointer<u32> mut] p{location(counter)}
  if(dereference(p) != 4294967295u32) {
    return(4)
  }
  assign(dereference(p), dereference(p) + 1u32)
  if(counter != 0u32) {
    return(5)
  }
  [i8 mut] small{-128i8}
  [Pointer<i8>] q{location(small)}
  if(dereference(q) != -128i8) {
    return(6)
  }
  return(100)
)";
  CHECK(runMain(body) == 100);
}

TEST_CASE("convert of a float to i8 and i16 saturates at the range") {
  CHECK(runEquals("convert<i32>(convert<i8>(300.0f))", "127") == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(-300.0f))", "-128") == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(-7.9f))", "-7") == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(5e9f64))", "127") == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(70000.0f))", "32767") == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(-70000.5f64))", "-32768") == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(1234.9f))", "1234") == 1);
}

TEST_CASE(
    "convert of a float to u16 and u32 saturates at the range and maps a negative float to 0") {
  CHECK(runEquals("convert<i32>(convert<u16>(-1.0f))", "0") == 1);
  CHECK(runEquals("convert<i32>(convert<u16>(70000.0f))", "65535") == 1);
  CHECK(runEquals("convert<i32>(convert<u16>(65535.5f64))", "65535") == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(5e9f64))", "4294967295u64") == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(-5.0f64))", "0u64") == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(3e9f32))", "3000000000u64") == 1);
}

TEST_CASE("convert of a NaN or an infinity to a narrow integer never wraps") {
  const std::string prelude =
      "[f64]\nnan_value() {\n  return(divide(0.0f64, 0.0f64))\n}\n[f64]\ninf_value() {\n  "
      "return(divide(1.0f64, 0.0f64))\n}\n";
  CHECK(runEquals("convert<i32>(convert<i8>(nan_value()))", "0", prelude) == 1);
  CHECK(runEquals("convert<i32>(convert<u16>(nan_value()))", "0", prelude) == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(nan_value()))", "0u64", prelude) == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(inf_value()))", "127", prelude) == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(negate(inf_value())))", "-32768", prelude) == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(inf_value()))", "4294967295u64", prelude) == 1);
}

TEST_CASE("convert<i8> and convert<i16> wrap to the width and keep the sign") {
  CHECK(runEquals("convert<i32>(convert<i8>(200))", "-56") == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(-129))", "127") == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(127))", "127") == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(70000))", "4464") == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(32768))", "-32768") == 1);
  CHECK(runEquals("convert<i32>(convert<i16>(-32769i64))", "32767") == 1);
}

TEST_CASE("convert<u16> and convert<u32> wrap to the width") {
  CHECK(runEquals("convert<i32>(convert<u16>(-1))", "65535") == 1);
  CHECK(runEquals("convert<i32>(convert<u16>(65536))", "0") == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(-1))", "4294967295u64") == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(4294967296i64))", "0u64") == 1);
  CHECK(runEquals("convert<u64>(convert<u32>(4294967295u64))", "4294967295u64") == 1);
}

TEST_CASE("widening from i8, i16, u16 and u32 keeps the value") {
  CHECK(runEquals("convert<i64>(convert<i8>(-5))", "-5i64") == 1);
  CHECK(runEquals("convert<u64>(convert<i8>(-1))", "18446744073709551615u64") == 1);
  CHECK(runEquals("convert<i64>(convert<u16>(65535))", "65535i64") == 1);
  CHECK(runEquals("convert<i64>(convert<u32>(4294967295u64))", "4294967295i64") == 1);
  CHECK(runEquals("convert<i32>(convert<u8>(200u8))", "200") == 1);
  CHECK(runEquals("convert<i32>(convert<i8>(convert<u8>(200u8)))", "-56") == 1);
}

TEST_CASE("i8, i16, u16 and u32 bindings, parameters and returns carry the value") {
  const std::string prelude = R"(
[i16]
pass([i16] value) {
  return(value)
}

[u32]
pass_u32([u32] value) {
  return(value)
}
)";
  CHECK(runMain("  [i16] a{convert<i16>(40000)}\n  return(if(equal(convert<i32>(pass(a)), -25536), "
                "then() { 1 }, else() { 0 }))",
                nullptr,
                prelude) == 1);
  CHECK(runMain("  [u32] a{4000000000u32}\n  return(if(equal(convert<u64>(pass_u32(a)), "
                "4000000000u64), then() { 1 }, else() { 0 }))",
                nullptr,
                prelude) == 1);
  CHECK(runMain("  [u16] a{65535}\n  [i8] b{-128}\n  return(if(equal(convert<i32>(a) + "
                "convert<i32>(b), 65407), then() { 1 }, else() { 0 }))") == 1);
}

TEST_CASE("i8 and i16 arithmetic wraps at the width") {
  CHECK(runEquals("convert<i32>(plus(convert<i8>(127), convert<i8>(1)))", "-128") == 1);
  CHECK(runEquals("convert<i32>(minus(convert<i8>(-128), convert<i8>(1)))", "127") == 1);
  CHECK(runEquals("convert<i32>(multiply(convert<i8>(100), convert<i8>(3)))", "44") == 1);
  CHECK(runEquals("convert<i32>(divide(convert<i8>(-128), convert<i8>(-1)))", "-128") == 1);
  CHECK(runEquals("convert<i32>(divide(convert<i8>(-7), convert<i8>(2)))", "-3") == 1);
  CHECK(runEquals("convert<i32>(negate(convert<i8>(-128)))", "-128") == 1);
  CHECK(runEquals("convert<i32>(plus(convert<i16>(32767), convert<i16>(1)))", "-32768") == 1);
  CHECK(runEquals("convert<i32>(multiply(convert<i16>(300), convert<i16>(300)))", "24464") == 1);
  CHECK(runEquals("convert<i32>(divide(convert<i16>(-32768), convert<i16>(-1)))", "-32768") == 1);
  CHECK(runEquals("convert<i32>(negate(convert<i16>(-32768)))", "-32768") == 1);
}

TEST_CASE("u16 and u32 arithmetic wraps at the width") {
  CHECK(runEquals("convert<i32>(minus(convert<u16>(0), convert<u16>(1)))", "65535") == 1);
  CHECK(runEquals("convert<i32>(plus(convert<u16>(65535), convert<u16>(1)))", "0") == 1);
  CHECK(runEquals("convert<i32>(multiply(convert<u16>(256), convert<u16>(256)))", "0") == 1);
  CHECK(runEquals("convert<i32>(divide(convert<u16>(65535), convert<u16>(2)))", "32767") == 1);
  CHECK(runEquals("convert<u64>(multiply(4294967295u32, convert<u32>(2)))", "4294967294u64") == 1);
  CHECK(runEquals("convert<u64>(plus(4294967295u32, convert<u32>(1)))", "0u64") == 1);
  CHECK(runEquals("convert<u64>(minus(convert<u32>(0), convert<u32>(1)))", "4294967295u64") == 1);
  CHECK(runEquals("convert<u64>(divide(4294967295u32, convert<u32>(2)))", "2147483647u64") == 1);
}

TEST_CASE("bitwise operators of i8, i16, u16 and u32 keep the value in the width") {
  CHECK(runEquals("convert<i32>(bit_not(convert<u16>(0)))", "65535") == 1);
  CHECK(runEquals("convert<i32>(bit_not(convert<i8>(5)))", "-6") == 1);
  CHECK(runEquals("convert<u64>(bit_not(convert<u32>(0)))", "4294967295u64") == 1);
  CHECK(runEquals("convert<i32>(bit_and(convert<i8>(-1), convert<i8>(15)))", "15") == 1);
  CHECK(runEquals("convert<i32>(bit_or(convert<i16>(-32768), convert<i16>(1)))", "-32767") == 1);
  CHECK(runEquals("convert<i32>(bit_xor(convert<u16>(65535), convert<u16>(255)))", "65280") == 1);
  CHECK(runEquals("convert<u64>(bit_xor(4294967295u32, convert<u32>(1)))", "4294967294u64") == 1);
}

TEST_CASE("shifts of i8, i16, u16 and u32 take the count modulo the width and wrap") {
  CHECK(runEquals("convert<i32>(shl(convert<i8>(1), convert<i8>(7)))", "-128") == 1);
  CHECK(runEquals("convert<i32>(shl(convert<i8>(1), convert<i8>(9)))", "2") == 1);
  CHECK(runEquals("convert<i32>(shr(convert<i8>(-128), convert<i8>(7)))", "-1") == 1);
  CHECK(runEquals("convert<i32>(shl(convert<i16>(1), convert<i16>(15)))", "-32768") == 1);
  CHECK(runEquals("convert<i32>(shl(convert<u16>(65535), convert<u16>(4)))", "65520") == 1);
  CHECK(runEquals("convert<i32>(shr(convert<u16>(65535), convert<u16>(4)))", "4095") == 1);
  CHECK(runEquals("convert<u64>(shl(convert<u32>(1), convert<u32>(33)))", "2u64") == 1);
  CHECK(runEquals("convert<u64>(shl(4294967295u32, convert<u32>(4)))", "4294967280u64") == 1);
  CHECK(runEquals("convert<u64>(shr(4294967295u32, convert<u32>(31)))", "1u64") == 1);
}

TEST_CASE("increment and decrement of i8, u16 and u32 wrap at the width") {
  CHECK(runMain("  [i8 mut] a{convert<i8>(127)}\n  increment(a)\n  "
                "return(if(equal(convert<i32>(a), -128), then() { 1 }, "
                "else() { 0 }))") == 1);
  CHECK(runMain("  [u16 mut] a{convert<u16>(0)}\n  decrement(a)\n  "
                "return(if(equal(convert<i32>(a), 65535), then() { 1 }, "
                "else() { 0 }))") == 1);
  CHECK(runMain("  [u32 mut] a{4294967295u32}\n  increment(a)\n  return(if(equal(convert<i32>(a), "
                "0), then() { 1 }, "
                "else() { 0 }))") == 1);
}

TEST_CASE("a mixed-width operand of i8, i16, u16 and u32 is rejected") {
  CHECK(diagnosticsFor("  [i8] a{1}\n  [i16] b{2}\n  [i16] c{plus(a, b)}\n  return(0)")
            .find("cannot be mixed") != std::string::npos);
  CHECK(diagnosticsFor("  [u16] a{1}\n  [u32] b{2}\n  [u32] c{bit_and(a, b)}\n  return(0)")
            .find("operands of one integer type") != std::string::npos);
  CHECK(diagnosticsFor("  [u32] a{1}\n  [i32] b{2}\n  [u32] c{multiply(a, b)}\n  return(0)")
            .find("cannot be mixed") != std::string::npos);
}

TEST_CASE("negation of u16 and u32 is rejected") {
  for (const char *typeName : {"u16", "u32"}) {
    CHECK(diagnosticsFor(std::string("  [") + typeName + "] a{1}\n  [" + typeName +
                         "] b{negate(a)}\n  return(0)")
              .find("negate does not support unsigned operands") != std::string::npos);
  }
}

TEST_CASE("i8, i16, u16 and u32 compare within one width") {
  CHECK(
      runMain(
          "  [i8] a{-3}\n  [i8] b{4}\n  return(if(less_than(a, b), then() { 1 }, else() { 0 }))") ==
      1);
  CHECK(runMain("  [i16] a{-3}\n  [i16] b{-4}\n  return(if(greater_than(a, b), then() { 1 }, "
                "else() { 0 }))") == 1);
  CHECK(runMain("  [u16] a{65535}\n  [u16] b{1}\n  return(if(greater_than(a, b), then() { 1 }, "
                "else() { 0 }))") == 1);
  CHECK(runMain("  [u32] a{4000000000}\n  [u32] b{1}\n  return(if(greater_than(a, b), then() { 1 "
                "}, else() { 0 }))") == 1);
  CHECK(runMain("  [u32] a{4000000000}\n  return(if(equal(a, 4000000000u32), then() { 1 }, else() "
                "{ 0 }))") == 1);
  CHECK(runMain("  [u16] a{7}\n  return(if(not_equal(a, 7u16), then() { 1 }, else() { 0 }))") == 0);
}

TEST_CASE("a contract literal with an i8 or i16 suffix compares with an i32 operand") {
  for (const char *suffix : {"i8", "i16"}) {
    const std::string source = std::string(R"(
import /std/collections/vector

[return<int> require(count(values) > 1)") +
                               suffix + R"() effects(heap_alloc)]
first([vector<int>] values) {
  return(at(values, 0))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<int> mut] values{}
  push(values, 41)
  push(values, 2)
  return(first(values))
}
)";
    ScriptEngine engine;
    const auto script = engine.compileSource("/contract_literal.prime", source);
    REQUIRE_MESSAGE(script.valid(), script.diagnostics());
    const auto result = script.run();
    REQUIRE(result.ok);
    CHECK(result.exitCode == 41);
  }
}

TEST_CASE("u32 and u8 work with math min, max, clamp, lerp and pow") {
  const std::string body = R"(
  [u32] zero{0u32}
  [u32] mid{2147483648u32}
  [u32] hi{4294967295u32}
  if(min(hi, mid) != mid) { return(1) }
  if(max(zero, hi) != hi) { return(2) }
  if(clamp(mid, 10u32, 4000000000u32) != mid) { return(3) }
  if(clamp(zero, 10u32, hi) != 10u32) { return(4) }
  if(clamp(hi, 10u32, mid) != mid) { return(5) }
  if(lerp(10u32, 20u32, 3u32) != 40u32) { return(6) }
  if(lerp(10u32, 5u32, 3u32) != 4294967291u32) { return(7) }
  if(pow(2u32, 31u32) != 2147483648u32) { return(8) }
  if(pow(2u32, 32u32) != 0u32) { return(9) }
  if(min(255u8, 128u8) != 128u8) { return(10) }
  if(max(0u8, 255u8) != 255u8) { return(11) }
  if(clamp(200u8, 10u8, 150u8) != 150u8) { return(12) }
  return(0)
)";
  CHECK(runMain(body, nullptr, "import /std/math/*") == 0);
}

TEST_CASE("u32 and u8 work in struct methods, layout(c) fields and Maybe pick") {
  const std::string prelude = R"(
import /std/math/*
import /std/maybe/*

[struct]
Pair32 {
  [u32] a{0}
  [u32] b{0}

  [u32 effects(none)]
  hi() {
    return(max(this.a, this.b))
  }

  [u32 effects(none)]
  lo() {
    return(min(this.a, this.b))
  }
}

[u32 effects(none)]
/Pair32/clamped([Pair32] self, [u32] v) {
  return(clamp(v, self.lo(), self.hi()))
}

[struct layout(c)]
CPair {
  [u32] tag{0}
  [u8] flag{0}
  [u32] value{0}
}

[u32 effects(none)]
unwrap_maybe([Maybe<u32>] m, [u32] fallback) {
  return(pick(m) {
    none {
      return(fallback)
    }
    some(v) {
      return(v)
    }
  })
}
)";
  const std::string body = R"(
  [u32] mid{2147483648u32}
  [u32] hi{4294967295u32}
  [Pair32] p{Pair32{[a] hi, [b] 100u32}}
  if(p.hi() != hi) { return(1) }
  if(p.lo() != 100u32) { return(2) }
  if(p.clamped(mid) != mid) { return(3) }
  if(p.clamped(50u32) != 100u32) { return(4) }
  [CPair mut] cp{CPair{[tag] 4000000000u32, [flag] 250u8, [value] hi}}
  if(cp.tag != 4000000000u32) { return(5) }
  if(cp.flag != 250u8) { return(6) }
  assign(cp.value, cp.value + 2u32)
  if(cp.value != 1u32) { return(7) }
  if(unwrap_maybe(some<u32>(4000000000u32), 7u32) != 4000000000u32) { return(8) }
  if(unwrap_maybe(none<u32>(), 7u32) != 7u32) { return(9) }
  return(0)
)";
  CHECK(runMain(body, nullptr, prelude) == 0);
}

TEST_CASE("vector, ReadSlice, WriteSlice and Result work with u32 and u8") {
  const std::string prelude = R"(
import /std/collections/*
import /std/collections/vector
import /std/result/*

[return<Result<u32, ContainerError>> effects(none)]
checked_u32([u32] v) {
  if(v == 0u32) {
    return(/std/collections/containerErrorResult<u32>(/ContainerError/empty()))
  }
  return(Result.ok(v))
}
)";
  const std::string body = R"(
  [u32] mid{2147483648u32}
  [u32] hi{4294967295u32}
  [vector<u32> mut] vs{}
  push(vs, 0u32)
  push(vs, mid)
  push(vs, hi)
  [ReadSlice<u32>] r32{vs.view()}
  if(r32.count() != 3) { return(1) }
  if(at(r32, 2) != hi) { return(2) }
  [WriteSlice<u32> mut] w32{vs.sliceMut(0, 3)}
  assign(w32[1], 4000000000u32)
  if(at(vs, 1) != 4000000000u32) { return(3) }
  pop(vs)
  if(count(vs) != 2) { return(4) }
  [vector<u8> mut] bs{}
  push(bs, 0u8)
  push(bs, 255u8)
  [ReadSlice<u8>] r8{bs.view()}
  if(r8.count() != 2) { return(5) }
  if(at(r8, 1) != 255u8) { return(6) }
  [WriteSlice<u8> mut] w8{bs.sliceMut(0, 2)}
  assign(w8[0], 250u8)
  if(at(bs, 0) != 250u8) { return(7) }
  if(Result.error(checked_u32(hi))) { return(8) }
  if(not(Result.error(checked_u32(0u32)))) { return(9) }
  return(0)
)";
  ScriptEngine engine;
  const std::string source = prelude + "\n[i32 effects(heap_alloc)]\nmain() {\n" + body + "\n}\n";
  const auto script = engine.compileSource("/u32_containers.prime", source);
  REQUIRE_MESSAGE(script.valid(), script.diagnostics());
  const auto result = script.run();
  REQUIRE(result.ok);
  CHECK(result.exitCode == 0);
}

TEST_SUITE_END();
