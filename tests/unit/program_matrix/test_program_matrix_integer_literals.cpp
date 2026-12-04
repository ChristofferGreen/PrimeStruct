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

TEST_SUITE_END();
