#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.bitwise");

// The bitwise operators on i32 (docs/spec/host-and-core-library.md, `bit_and`): masks, C++ precedence, the arithmetic
// right shift and the shift count taken modulo 32, on every execution config.
TEST_CASE("bitwise operators on i32 follow C++ precedence and mask the shift count") {
  program_matrix::ProgramCase program;
  program.name = "bitwise_i32";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[i32 effects(none)]
mask_has([i32] mask, [i32] bit) {
  return(mask & bit)
}

[effects(io_out)]
main() {
  [i32] flags{5}
  print_line((flags & 4) != 0)
  print_line((flags & 2) != 0)
  print_line(flags | 2)
  print_line(flags ^ 1)
  print_line(~flags)
  print_line(1 << 4)
  print_line(-16 >> 2)
  [i32] far{33}
  print_line(1 << far)
  print_line(1 << 31)
  print_line(3 + 4 << 1)
  print_line(1 | 2 ^ 3 & 5)
  print_line(mask_has(flags, 4))
  [i32 mut] bits{0}
  bits = bits | 1 << 3
  bits = bits ^ 9
  print_line(bits)
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "1\n0\n7\n4\n-6\n16\n-4\n2\n-2147483648\n14\n3\n4\n1\n";
  program_matrix::runProgramMatrix(program);
}

// i64, u64 and u8: the logical right shift of the unsigned types, the count modulo the width and `~` within the width.
TEST_CASE("bitwise operators on i64, u64 and u8 keep their width") {
  program_matrix::ProgramCase program;
  program.name = "bitwise_wide_and_byte";
  program.extraConfigs = {"wasm-wasi"};
  program.source = R"(
[effects(io_out)]
main() {
  [i64] one{1}
  print_line((one << 40) >> 38)
  print_line(~one)
  print_line((one << 64) == 1)
  print_line(-one >> 70)
  [u64] top{18446744073709551615}
  print_line(top >> 60)
  print_line((top ^ 1) & 3)
  print_line(~top == 0)
  [u8] b{200}
  print_line(convert<i32>(b << 1))
  print_line(convert<i32>(~b))
  print_line(convert<i32>(b >> 9))
  print_line(convert<i32>(b | 1))
  print_line(convert<i32>(b & 15))
  return(0)
}
)";
  program.exitCode = 0;
  program.stdoutText = "4\n-2\n1\n-1\n15\n2\n1\n144\n55\n100\n201\n8\n";
  program_matrix::runProgramMatrix(program);
}

TEST_SUITE_END();
