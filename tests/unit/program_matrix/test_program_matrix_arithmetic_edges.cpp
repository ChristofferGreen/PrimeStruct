#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.arithmetic_edges");

// The edges of the pure numeric opcodes (primec/ir/IrPureSemantics.h), run on every execution config: integer
// overflow wraps at the width of the type, unsigned operations treat the top bit as a value, a shift count is taken
// modulo the width, an ordered float comparison with a NaN is false and `!=` is true, and the integer to float and
// float to float conversions round to nearest even. The operands are `mut` locals so no pass folds an operation away
// before the backend sees it. A program prints one line per check; a comparison check prints 1 when it holds.

namespace {

void runEdgeProgram(const std::string &name,
                    const std::string &body,
                    const std::string &expected,
                    const std::vector<std::string> &skipConfigs = {}) {
  program_matrix::ProgramCase program;
  program.name = name;
  program.source = "[effects(io_out), return<int>]\nmain() {\n" + body + "  return(0i32)\n}\n";
  program.exitCode = 0;
  program.stdoutText = expected;
  program.skipConfigs = skipConfigs;
  program.extraConfigs = {"wasm-wasi"};
  program_matrix::runProgramMatrix(program);
}

} // namespace

TEST_CASE("i32 add, subtract, multiply and negate wrap at 32 bits") {
  runEdgeProgram(
      "edge_i32_wrap",
      R"(
  [i32 mut] hi{2147483647}
  [i32 mut] lo{-2147483647i32 - 1i32}
  [i32 mut] big{65536}
  [i32 mut] one{1}
  print_line(hi + one)
  print_line(lo - one)
  print_line(big * big)
  print_line(hi * hi)
  print_line(hi * 2)
  print_line(hi + hi)
  print_line(lo + lo)
  print_line(-lo)
  print_line(-hi)
  print_line(lo / 2)
)",
      "-2147483648\n2147483647\n0\n1\n-2\n-2\n0\n-2147483648\n-2147483647\n-1073741824\n");
}

TEST_CASE("i64 add, subtract, multiply and negate wrap at 64 bits") {
  runEdgeProgram("edge_i64_wrap",
                 R"(
  [i64 mut] hi{9223372036854775807i64}
  [i64 mut] lo{-9223372036854775807i64 - 1i64}
  [i64 mut] one{1i64}
  print_line(hi + one)
  print_line(lo - one)
  print_line(hi * hi)
  print_line(hi * 2i64)
  print_line(lo * lo)
  print_line(-lo)
  print_line(-hi)
  print_line(lo / 2i64)
  print_line(lo + lo)
)",
                 "-9223372036854775808\n9223372036854775807\n1\n-2\n0\n-9223372036854775808\n"
                 "-9223372036854775807\n-4611686018427387904\n0\n");
}

// The examples of docs/spec/type-system.md, "Integer overflow is defined wrapping": the same program on the VM, native
// arm64, `optexe`, `exe` and Wasm (skipped with a message when Node is missing) prints one expected output.
TEST_CASE("integer overflow is defined wrapping on every backend") {
  runEdgeProgram("edge_defined_wrapping",
                 R"(
  [i32 mut] a{2147483647}
  [i32 mut] lowest{-2147483647i32 - 1i32}
  [i32 mut] minusOne{-1}
  [i64 mut] bigI64{9223372036854775807i64}
  [i64 mut] lowestI64{-9223372036854775807i64 - 1i64}
  [i64 mut] minusOneI64{-1i64}
  print_line(a + 1)
  print_line(a * 2)
  print_line(lowest / minusOne)
  print_line(-lowest)
  print_line(bigI64 + 1i64)
  print_line(bigI64 * 2i64)
  print_line(lowestI64 / minusOneI64)
  print_line(-lowestI64)
)",
                 "-2147483648\n-2\n-2147483648\n-2147483648\n"
                 "-9223372036854775808\n-2\n-9223372036854775808\n-9223372036854775808\n");
}

TEST_CASE("signed division truncates toward zero") {
  runEdgeProgram("edge_signed_division",
                 R"(
  [i32 mut] a{-7}
  [i32 mut] b{2}
  [i32 mut] c{-2}
  print_line(a / b)
  print_line(a / c)
  print_line(7i32 / c)
  [i64 mut] x{-7i64}
  [i64 mut] y{2i64}
  print_line(x / y)
  print_line(x / -y)
)",
                 "-3\n3\n-3\n-3\n3\n");
}

TEST_CASE("u64 arithmetic wraps and compares above the sign bit") {
  runEdgeProgram("edge_u64_wrap",
                 R"(
  [u64 mut] zero{0u64}
  [u64 mut] one{1u64}
  [u64 mut] max{18446744073709551615u64}
  [u64 mut] half{9223372036854775808u64}
  print_line(zero - one)
  print_line(max + one)
  print_line(max * max)
  print_line(half * 2u64)
  print_line(max / 3u64)
  print_line(max / half)
  print_line(half / max)
  print_line(max / 10u64)
  print_line(half > one)
  print_line(max < zero)
  print_line(half >= half)
  print_line(zero < half)
  print_line(max <= half)
  print_line(max > half)
)",
                 "18446744073709551615\n0\n1\n0\n6148914691236517205\n1\n0\n1844674407370955161\n"
                 "1\n0\n1\n1\n0\n1\n");
}

TEST_CASE("signed comparisons see the sign of a value") {
  runEdgeProgram("edge_signed_compare",
                 R"(
  [i32 mut] neg{-1}
  [i32 mut] pos{1}
  print_line(neg < pos)
  print_line(neg > pos)
  print_line(neg <= neg)
  print_line(pos >= neg)
  print_line(neg == pos)
  print_line(neg != pos)
  [i64 mut] lo{-9223372036854775807i64 - 1i64}
  [i64 mut] hi{9223372036854775807i64}
  print_line(lo < hi)
  print_line(lo > hi)
  print_line(hi >= lo)
  print_line(lo <= lo)
)",
                 "1\n0\n1\n1\n0\n1\n1\n0\n1\n1\n");
}

TEST_CASE("u8 arithmetic wraps modulo 256") {
  std::vector<std::string> skip;
#if defined(__x86_64__)
  skip = {"native-O0", "native-O2"};
#endif
  runEdgeProgram("edge_u8_wrap",
                 R"(
  [u8 mut] a{200}
  [u8 mut] b{100}
  [u8 mut] c{5}
  [u8 mut] d{16}
  print_line(convert<i32>(a + b))
  print_line(convert<i32>(c - b))
  print_line(convert<i32>(d * d))
  print_line(convert<i32>(a * b))
  print_line(convert<i32>(a / c))
  print_line(a > b)
  print_line(c < b)
)",
                 "44\n161\n0\n32\n40\n1\n1\n",
                 skip);
}

TEST_CASE("a shift count is taken modulo the width, a negative count too") {
  runEdgeProgram(
      "edge_shift_counts",
      R"(
  [i32 mut] one{1}
  [i32 mut] c32{32}
  [i32 mut] neg{-1}
  [i32 mut] m16{-16}
  print_line(one << c32)
  print_line(one << neg)
  print_line(m16 >> c32)
  print_line(m16 >> neg)
  [i64 mut] one64{1i64}
  [i64 mut] c64{64}
  [i64 mut] neg64{-1i64}
  [i64 mut] m16l{-16i64}
  print_line(one64 << c64)
  print_line(one64 << neg64)
  print_line(m16l >> c64)
  print_line(m16l >> neg64)
  [u64 mut] max{18446744073709551615u64}
  [u64 mut] c63{63u64}
  [u64 mut] c64u{64u64}
  print_line(max >> c63)
  print_line(max >> c64u)
)",
      "1\n-2147483648\n-16\n-1\n1\n-9223372036854775808\n-16\n-1\n1\n18446744073709551615\n");
}

TEST_CASE("f64 comparisons with a NaN are false except not-equal") {
  runEdgeProgram("edge_f64_nan_compare",
                 R"(
  [f64 mut] zero{0.0f64}
  [f64 mut] one{1.0f64}
  [f64 mut] nan{zero / zero}
  [f64 mut] negzero{-0.0f64}
  print_line(nan == nan)
  print_line(nan != nan)
  print_line(nan < one)
  print_line(nan <= one)
  print_line(nan > one)
  print_line(nan >= one)
  print_line(one < nan)
  print_line(one <= nan)
  print_line(one > nan)
  print_line(one >= nan)
  print_line(one == nan)
  print_line(one != nan)
  print_line(zero == negzero)
  print_line(zero < negzero)
  print_line(negzero <= zero)
  print_line(one / negzero < zero)
  print_line(one / zero > one)
)",
                 "0\n1\n0\n0\n0\n0\n0\n0\n0\n0\n0\n1\n1\n0\n1\n1\n1\n");
}

TEST_CASE("f32 comparisons with a NaN are false except not-equal") {
  runEdgeProgram("edge_f32_nan_compare",
                 R"(
  [f32 mut] zero{0.0f32}
  [f32 mut] one{1.0f32}
  [f32 mut] nan{zero / zero}
  [f32 mut] negzero{-0.0f32}
  print_line(nan == nan)
  print_line(nan != nan)
  print_line(nan < one)
  print_line(nan <= one)
  print_line(nan > one)
  print_line(nan >= one)
  print_line(one < nan)
  print_line(one <= nan)
  print_line(one > nan)
  print_line(one >= nan)
  print_line(one == nan)
  print_line(one != nan)
  print_line(zero == negzero)
  print_line(zero < negzero)
  print_line(negzero <= zero)
  print_line(one / negzero < zero)
  print_line(one / zero > one)
)",
                 "0\n1\n0\n0\n0\n0\n0\n0\n0\n0\n0\n1\n1\n0\n1\n1\n1\n");
}

TEST_CASE("float arithmetic rounds in its own width and overflows to infinity") {
  runEdgeProgram("edge_float_arithmetic",
                 R"(
  [f32 mut] big32{16777216.0f32}
  [f32 mut] one32{1.0f32}
  print_line(big32 + one32 == big32)
  [f32 mut] huge32{3.0e38f32}
  print_line(huge32 * huge32 > huge32)
  print_line(huge32 * huge32 - huge32 * huge32 != 0.0f32)
  [f64 mut] big64{9007199254740992.0f64}
  [f64 mut] one64{1.0f64}
  print_line(big64 + one64 == big64)
  [f64 mut] huge64{1.0e308f64}
  print_line(huge64 * 10.0f64 > huge64)
  [f64 mut] inf{huge64 * 10.0f64}
  print_line(inf - inf != inf - inf)
  [f64 mut] zero{0.0f64}
  print_line(zero * inf != zero * inf)
  print_line(one64 / -zero < zero)
  print_line(-inf < zero)
  print_line(-(-inf) > zero)
)",
                 "1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n");
}

TEST_CASE("an integer converts to a float rounding to nearest even") {
  runEdgeProgram("edge_int_to_float",
                 R"(
  [i32 mut] odd{16777217}
  [i32 mut] near{16777219}
  [i32 mut] imax{2147483647}
  print_line(convert<f32>(odd) == 16777216.0f32)
  print_line(convert<f32>(near) == 16777220.0f32)
  print_line(convert<f32>(imax) == 2147483648.0f32)
  print_line(convert<f64>(imax) == 2147483647.0f64)
  [i64 mut] lo{-9223372036854775807i64 - 1i64}
  [i64 mut] hi{9223372036854775807i64}
  [i64 mut] fiftythree{9007199254740993i64}
  print_line(convert<f64>(lo) == -9223372036854775808.0f64)
  print_line(convert<f64>(hi) == 9223372036854775808.0f64)
  print_line(convert<f64>(fiftythree) == 9007199254740992.0f64)
  print_line(convert<f32>(hi) == 9223372036854775808.0f32)
  print_line(convert<f32>(lo) == -9223372036854775808.0f32)
  [u64 mut] max{18446744073709551615u64}
  [u64 mut] half{9223372036854775808u64}
  [u64 mut] odd64{9007199254740993u64}
  print_line(convert<f64>(max) == 18446744073709551616.0f64)
  print_line(convert<f32>(max) == 18446744073709551616.0f32)
  print_line(convert<f64>(half) == 9223372036854775808.0f64)
  print_line(convert<f64>(odd64) == 9007199254740992.0f64)
)",
                 "1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n");
}

TEST_CASE("f32 and f64 convert into each other with rounding, overflow and NaN") {
  runEdgeProgram("edge_float_to_float",
                 R"(
  [f64 mut] huge{1.0e300f64}
  [f64 mut] tiny{1.0e-50f64}
  [f64 mut] sub{1.0e-40f64}
  [f64 mut] nan{0.0f64 / 0.0f64}
  [f64 mut] tenth{0.1f64}
  print_line(convert<f32>(huge) > 3.0e38f32)
  print_line(convert<f32>(-huge) < -3.0e38f32)
  print_line(convert<f32>(tiny) == 0.0f32)
  print_line(convert<f32>(sub) > 0.0f32)
  print_line(convert<f32>(nan) != convert<f32>(nan))
  print_line(convert<f32>(tenth) == 0.1f32)
  [f32 mut] inf{1.0f32 / 0.0f32}
  [f32 mut] nan32{0.0f32 / 0.0f32}
  [f32 mut] tenth32{0.1f32}
  print_line(convert<f64>(inf) > 1.0e300f64)
  print_line(convert<f64>(-inf) < -1.0e300f64)
  print_line(convert<f64>(nan32) != convert<f64>(nan32))
  print_line(convert<f64>(tenth32) == 0.10000000149011612f64)
  print_line(convert<f64>(tenth32) != tenth)
)",
                 "1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n1\n");
}

TEST_SUITE_END();
