#include "program_matrix.h"

TEST_SUITE_BEGIN("primestruct.program_matrix.foreign_regions");

// Foreign (borrowed) byte regions (docs/architecture/FfiPlan.md, Phase 4, TODO-7952): memory some other owner holds,
// registered in the byte heap and read through a `Pointer<u8>`, a `StringView` or a `ReadSlice<u8>` like a managed
// region. The programs reach the registration through two test-only host functions the runtimes answer
// (`__pstext_foreign_test_region(length, readOnly)`: a region of `length` bytes, byte i holding 'a' + i % 26, and
// `__pstext_foreign_test_release(address)`); no stdlib module declares them. An access past the end of a region, after
// its release, or a store into a read-only region is a fault by name on the VM, optexe and arm64 native (the other
// backends refuse the functions).

namespace {

const std::string Prelude = R"(
import /std/text/*
import /std/text/view/*
import /std/collections/slice/*

[host return<Pointer<u8>>]
__pstext_foreign_test_region([u64] length, [u64] readOnly) {
}

[host return<void>]
__pstext_foreign_test_release([Pointer<u8>] address) {
}

[host return<void>]
__pstext_move([Pointer<u8>] destination, [Pointer<u8>] source, [u64] count) {
}

[host return<void>]
__pstext_fill([Pointer<u8>] destination, [u64] value, [u64] count) {
}
)";

void runForeignProgram(program_matrix::ProgramCase program) {
  program.source = Prelude + program.source;
  program.onlyConfigs = {"vm-step-O0", "vm-O0", "vm-O2", "optexe-O2"};
#if defined(__APPLE__) && (defined(__arm64__) || defined(__aarch64__))
  program.onlyConfigs.push_back("native-O0");
  program.onlyConfigs.push_back("native-O2");
#endif
  program_matrix::runProgramMatrix(program);
}

} // namespace

TEST_CASE("a foreign region reads through a StringView and a ReadSlice<u8>") {
  program_matrix::ProgramCase program;
  program.name = "foreign_region_reads";
  program.source = R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8>] region{__pstext_foreign_test_region(26u64, 1u64)}
  [StringView] view{StringView{[data] region, [fieldLength] 26i32}}
  print_line(view.count())
  print_line(view.byteAt(0i32))
  print_line(view.byteAt(25i32))
  print_line(view.startsWith("abc"))
  print_line(view.slice(23i32, 26i32).equals("xyz"))
  print_line(view.indexOf("mno"))
  print_line(view.indexOfByte(122u8))
  [ReadSlice<u8>] bytes{view.bytes()}
  print_line(bytes.count())
  print_line(bytes[1i32])
  [String mut] copy{String{}}
  copy.appendBytes(view.data, view.fieldLength)
  print_line(copy.count())
  print_line(copy.view().equals(view))
  __pstext_foreign_test_release(region)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "26\n97\n122\n1\n1\n12\n25\n26\n98\n26\n1\n";
  runForeignProgram(program);
}

TEST_CASE("a writable foreign region takes stores and bulk fills") {
  program_matrix::ProgramCase program;
  program.name = "foreign_region_writes";
  program.source = R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8> mut] region{__pstext_foreign_test_region(8u64, 0u64)}
  *region = 90u8
  __pstext_fill(/std/intrinsics/memory/at_unsafe(region, 4i32), 88u64, 4u64)
  [StringView] view{StringView{[data] region, [fieldLength] 8i32}}
  print_line(view.byteAt(0i32))
  print_line(view.byteAt(3i32))
  print_line(view.byteAt(4i32))
  print_line(view.byteAt(7i32))
  [String mut] other{String{}}
  other.append("hij")
  __pstext_move(/std/intrinsics/memory/at_unsafe(region, 1i32), other.data, 3u64)
  print_line(view.slice(0i32, 4i32).equals("Zhij"))
  __pstext_foreign_test_release(region)
  return(0i32)
}
)";
  program.exitCode = 0;
  program.stdoutText = "90\n100\n88\n88\n1\n";
  runForeignProgram(program);
}

namespace {

void runForeignFault(const std::string &name, const std::string &main, const std::string &stdoutText,
                     const std::string &message) {
  program_matrix::ProgramCase program;
  program.name = name;
  program.source = main;
  program.exitCode = 3;
  program.stdoutText = stdoutText;
  program.vmStderr = "VM error: " + message + "\n";
  program.cppStderr = "VM error: " + message + "\n";
  program.nativeStderr = "VM error: " + message + "\n";
  runForeignProgram(program);
}

} // namespace

TEST_CASE("a load past the end of a foreign region faults by name") {
  runForeignFault("foreign_region_past_end", R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8>] region{__pstext_foreign_test_region(26u64, 1u64)}
  [StringView] view{StringView{[data] region, [fieldLength] 27i32}}
  print_line(view.byteAt(25i32))
  print_line(view.byteAt(26i32))
  return(0i32)
}
)",
                  "122\n", "access past the end of a foreign byte region: 1 bytes at offset 26 of 26");
}

TEST_CASE("a bulk move past the end of a foreign region faults by name") {
  runForeignFault("foreign_region_move_past_end", R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8> mut] region{__pstext_foreign_test_region(8u64, 0u64)}
  [String mut] other{String{}}
  other.append("0123456789")
  print_line(1i32)
  __pstext_move(region, other.data, 10u64)
  print_line(2i32)
  return(0i32)
}
)",
                  "1\n", "access past the end of a foreign byte region: 10 bytes at offset 0 of 8");
}

TEST_CASE("a load after the release of a foreign region faults by name") {
  runForeignFault("foreign_region_released", R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8>] region{__pstext_foreign_test_region(26u64, 1u64)}
  [StringView] view{StringView{[data] region, [fieldLength] 26i32}}
  print_line(view.byteAt(0i32))
  __pstext_foreign_test_release(region)
  print_line(view.byteAt(0i32))
  return(0i32)
}
)",
                  "97\n", "foreign byte region was released");
}

TEST_CASE("a store into a read-only foreign region faults by name") {
  runForeignFault("foreign_region_read_only_store", R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8> mut] region{__pstext_foreign_test_region(26u64, 1u64)}
  print_line(1i32)
  *region = 65u8
  print_line(2i32)
  return(0i32)
}
)",
                  "1\n", "store to a read-only foreign byte region");
}

TEST_CASE("a bulk fill of a read-only foreign region faults by name") {
  runForeignFault("foreign_region_read_only_fill", R"(
[unsafe return<int> effects(io_out, heap_alloc)]
main() {
  [Pointer<u8> mut] region{__pstext_foreign_test_region(26u64, 1u64)}
  print_line(1i32)
  __pstext_fill(region, 65u64, 4u64)
  print_line(2i32)
  return(0i32)
}
)",
                  "1\n", "store to a read-only foreign byte region");
}
