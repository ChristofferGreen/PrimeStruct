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

TEST_SUITE_END();
