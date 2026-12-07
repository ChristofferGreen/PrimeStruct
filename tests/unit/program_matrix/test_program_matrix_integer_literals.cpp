#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.integer_literals");

// A plain integer literal takes the `i64`, `u64` or `u8` that a binding, return, argument or comparison expects
// (docs/spec/literals-and-composite-construction.md, Expected-type literals), on every execution config.
TEST_CASE("plain integer literals take the expected i64, u64 and u8 type") {
  program_matrix::ProgramCase program;
  program.name = "integer_literals_expected_type";
  program.source = R"(
[i64 effects(none)]
five() {
  return(5)
}

[i64 effects(none)]
twice([i64] value) {
  return(value + value)
}

[u64 effects(none)]
bump([u64] value) {
  return(value + 1)
}

[bool effects(none)]
is_n([u8] byte) {
  return(byte == 110)
}

[effects(io_out)]
main() {
  [i64 mut] x{7}
  assign(x, 9)
  print_line(convert<i32>(x + five() + twice(3)))
  [u64] n{4}
  print_line(convert<i32>(bump(n) + bump(10)))
  [u8] b{110}
  print_line(is_n(b) && b != 103 && n + 1 == 5)
  print_line(is_n(convert<u8>(111)))
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "20\n16\n1\n0\n";
  program_matrix::runProgramMatrix(program);
}

// A plain literal beyond the `i32` range takes the `i64` or `u64` that is expected where it stands.
TEST_CASE("plain integer literals beyond i32 take the expected i64 and u64 type") {
  program_matrix::ProgramCase program;
  program.name = "integer_literals_beyond_i32";
  program.source = R"(
[i64 effects(none)]
wide() {
  return(5000000000)
}

[u64 effects(none)]
add_wide([u64] value) {
  return(value + 3000000000)
}

[effects(io_out)]
main() {
  [i64] big{5000000000}
  [u64] top{18446744073709551615}
  print_line(convert<i32>(big / 1000000000 + wide() / 1000000000))
  print_line(convert<i32>(add_wide(1) / 1000000000))
  print_line(top == 18446744073709551615)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "10\n3\n1\n";
  program_matrix::runProgramMatrix(program);
}

// A plain float literal takes the `f64` that a binding, return, argument, assignment or operand expects, with the
// digits it was written with (docs/spec/literals-and-composite-construction.md, Expected-type float literals).
TEST_CASE("plain float literals take the expected f64 type") {
  program_matrix::ProgramCase program;
  program.name = "float_literals_expected_type";
  program.source = R"(
[f64 effects(none)]
half() {
  return(0.5)
}

[f64 effects(none)]
twice([f64] value) {
  return(value + value)
}

[int effects(none)]
main() {
  [f64] y{0.1}
  if(y != 0.1f64) { return(1) }
  [f64] r{2.5}
  if(r * 10.0 + 1.0 != 26.0f64) { return(2) }
  if(half() != 0.5f64 || twice(0.2) != 0.4f64) { return(3) }
  [f64 mut] m{1.0}
  assign(m, 0.3)
  if(m != 0.3f64) { return(4) }
  return(0)
}
)";
  program.exitCode = 0;
  program_matrix::runProgramMatrix(program);
}

// The one positional value of a brace constructor is parsed as a value block; a plain literal there still takes the
// field's type.
TEST_CASE("a plain literal as the only brace-constructor value takes the field type") {
  program_matrix::ProgramCase program;
  program.name = "brace_constructor_single_literal";
  program.source = R"(
[struct]
Counter() {
  [i64] value{0}
}

[struct]
Rate() {
  [f64] value{1.0}
}

[int effects(none)]
main() {
  [Counter] c{Counter{5}}
  [Rate] r{Rate{0.1}}
  if(r.value != 0.1f64) { return(1) }
  return(convert<i32>(c.value))
}
)";
  program.exitCode = 5;
  program_matrix::runProgramMatrix(program);
}

TEST_SUITE_END();
