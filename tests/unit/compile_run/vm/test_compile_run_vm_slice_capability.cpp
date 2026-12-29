#include "../test_compile_run_helpers.h"

// Slice<T, Capability> is a borrowed view of the stdlib's slice module: Read is a ReadSlice<T> with no
// write operations, Write (or ReadWrite) a WriteSlice<T>. Views of a vector come from
// /std/collections/vector/view, slice and sliceMut (docs/spec/strings-and-views.md, Slices).

TEST_SUITE_BEGIN("primestruct.compile.run.vm.slice_capability");

namespace {

int compileErrorOf(const std::string &name, const std::string &source, std::string &errText) {
  const std::string srcPath = writeTemp(name + ".prime", source);
  const std::string errPath = (testScratchPath("") / ("primec_" + name + "_err.txt")).string();
  const std::string compileCmd = "./primec --emit=vm " + srcPath + " --entry /main > /dev/null 2> " + errPath;
  const int code = runCommand(compileCmd);
  errText = readFile(errPath);
  return code;
}

} // namespace

TEST_CASE("runs vm with Read-capability slice parameter") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(none)]
sum_window([Slice<i32, Read>] window) {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  while(i < window.count()) {
    total = total + window.at(i)
    i = i + 1i32
  }
  return(total)
}

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32, 11i32)}
  [Slice<i32, Read>] window{/std/collections/vector/slice<i32>(values, 1i32, 3i32)}
  return(sum_window(window))
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_read.prime", source);
  const std::string runCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runCmd) == 16);
}

TEST_CASE("runs vm with ReadWrite-capability mut slice parameter") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(none)]
overwrite_first([Slice<i32, ReadWrite> mut] window) {
  window.set(0i32, 99i32)
  return(window.at(0i32))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32)}
  [Slice<i32, ReadWrite> mut] window{/std/collections/vector/sliceMut<i32>(values, 0i32, 2i32)}
  [i32] first{overwrite_first(window)}
  return(first + values.at(0i32))
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_readwrite.prime", source);
  const std::string runVmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  // The write went through the view into the vector itself.
  CHECK(runCommand(runVmCmd) == 198);
}

TEST_CASE("rejects mutation attempted through a Read-capability slice parameter") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(none)]
f([Slice<i32, Read>] window) {
  window.set(0i32, 99i32)
  return(window.at(0i32))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32)}
  [Slice<i32, Read>] window{/std/collections/vector/view<i32>(values)}
  return(f(window))
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_capability_read_assign_rejected", source, err) == 2);
  CHECK(err.find("unknown call target: set") != std::string::npos);
}

TEST_CASE("rejects a Write slice where a Read slice is expected") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(none)]
f([Slice<i32, Read>] window) {
  return(window.at(0i32))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32)}
  [Slice<i32, Write> mut] window{/std/collections/vector/sliceMut<i32>(values, 0i32, 2i32)}
  return(f(window))
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_capability_write_for_read_rejected", source, err) == 2);
  CHECK(err.find("argument type mismatch") != std::string::npos);
}

TEST_CASE("readOnly turns a Write slice into a Read slice") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(none)]
f([Slice<i32, Read>] window) {
  return(window.at(1i32))
}

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32)}
  [Slice<i32, Write> mut] window{/std/collections/vector/sliceMut<i32>(values, 0i32, 2i32)}
  [Slice<i32, Read>] frozen{window.readOnly()}
  return(f(frozen))
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_read_only.prime", source);
  const std::string runCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runCmd) == 7);
}

TEST_CASE("a Write slice compares and copies from a Read slice") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32)}
  [vector<i32> mut] other{vector<i32>(1i32, 2i32, 3i32)}
  [Slice<i32, Write> mut] target{/std/collections/vector/sliceMut<i32>(values, 0i32, 3i32)}
  [Slice<i32, Read>] source{/std/collections/vector/slice<i32>(other, 0i32, 3i32)}
  [i32 mut] total{values.at(2i32)}
  if(target.equals(source)) {
    total = total + 100i32
  }
  target.copyFrom(source)
  if(target.equals(source)) {
    total = total + 10i32
  }
  return(total + values.at(2i32))
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_write_from_read.prime", source);
  const std::string runCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runCmd) == 22);
}

TEST_CASE("rejects unknown capability name on a slice parameter") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32)}
  [Slice<i32, Bogus>] window{/std/collections/vector/view<i32>(values)}
  return(window.count())
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_capability_unknown_name_rejected", source, err) == 2);
  CHECK_FALSE(err.empty());
}

TEST_CASE("rejects Slice with only one template argument") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32)}
  [Slice<i32>] window{/std/collections/vector/view<i32>(values)}
  return(window.count())
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_capability_single_arg_rejected", source, err) == 2);
  CHECK_FALSE(err.empty());
}

TEST_CASE("runs vm with Read-capability slice local binding") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32, 11i32)}
  [Slice<i32, Read>] window{/std/collections/vector/slice<i32>(values, 1i32, 3i32)}
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  while(i < window.count()) {
    total = total + window.at(i)
    i = i + 1i32
  }
  return(total)
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_local_binding_read.prime", source);
  const std::string runVmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runVmCmd) == 16);
}

TEST_CASE("runs vm with ReadWrite-capability mut slice local binding") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32, 9i32)}
  [Slice<i32, ReadWrite> mut] window{/std/collections/vector/sliceMut<i32>(values, 0i32, 2i32)}
  window.set(0i32, 99i32)
  return(window.at(0i32))
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_local_binding_readwrite.prime", source);
  const std::string runVmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runVmCmd) == 99);
}

TEST_CASE("rejects mutation through a Read-capability slice local binding") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] values{vector<i32>(4i32, 7i32)}
  [Slice<i32, Read>] window{/std/collections/vector/view<i32>(values)}
  window.set(0i32, 99i32)
  return(window.at(0i32))
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_capability_local_binding_read_assign_rejected", source, err) == 2);
  CHECK(err.find("unknown call target: set") != std::string::npos);
}

TEST_CASE("rejects slice on a non-vector field of a struct") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[struct]
Holder() {
  [i32 mut] total{4i32}
}

[return<int> effects(heap_alloc)]
main() {
  [Holder mut] holder{Holder{}}
  [Slice<i32, Read>] window{holder.total.slice(0i32, 1i32)}
  return(window.count())
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_capability_non_vector_field_rejected", source, err) == 2);
  CHECK(err.find("unknown method: /i32/slice") != std::string::npos);
}

TEST_CASE("plain array parameters and locals are unaffected by Slice recognition") {
  const std::string source = R"(
[return<int>]
sum_all([array<i32>] values) {
  [i32 mut] total{0i32}
  [i32 mut] i{0i32}
  while(i < count(values)) {
    total = total + values[i]
    i = i + 1i32
  }
  return(total)
}

[return<int>]
main() {
  [array<i32>] values{array<i32>(1i32, 2i32, 3i32, 4i32)}
  return(sum_all(values))
}
)";
  const std::string srcPath = writeTemp("vm_slice_capability_plain_array_unaffected.prime", source);
  const std::string runCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runCmd) == 10);
}

TEST_CASE("0-arg slice() and sliceMut() work alongside 2-arg slice on vectors") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*

[return<int> effects(heap_alloc)]
main() {
  [vector<i32> mut] ints{vector<i32>(10i32, 20i32, 30i32)}
  [Slice<i32, Read>] intsRead{ints.slice()}
  if(intsRead.count() != 3i32 || intsRead[1i32] != 20i32) {
    return(1)
  }
  [Slice<i32, Write> mut] intsWrite{ints.sliceMut()}
  intsWrite.set(1i32, 99i32)
  if(ints[1i32] != 99i32) {
    return(2)
  }
  [Slice<i32, Read>] intsMid{ints.slice(1i32, 3i32)}
  if(intsMid.count() != 2i32 || intsMid[0i32] != 99i32) {
    return(3)
  }

  [vector<u32> mut] words{vector<u32>(5u32, 9u32)}
  [Slice<u32, Write> mut] wordsWrite{words.sliceMut()}
  wordsWrite.set(0i32, 12u32)
  if(words[0i32] != 12u32) {
    return(4)
  }

  [vector<f32> mut] floats{vector<f32>(1.5f32, 2.5f32)}
  [Slice<f32, Read>] floatsRead{floats.slice()}
  if(floatsRead.count() != 2i32 || floatsRead[1i32] != 2.5f32) {
    return(5)
  }
  return(42)
}
)";
  const std::string srcPath = writeTemp("vm_slice_zero_arg_vector.prime", source);
  const std::string runVmCmd = "./primec --emit=vm " + srcPath + " --entry /main";
  CHECK(runCommand(runVmCmd) == 42);
}

TEST_CASE("sliceBytes exposes contiguous C-layout bytes on vm and optexe") {
  const std::string source = R"(
import /std/collections/*
import /std/collections/slice/*
import /std/ffi/*

[struct layout(c)]
Vertex() {
  [public f32] px{0.0f32}
  [public f32] py{0.0f32}
  [public f32] pz{0.0f32}
  [public u32] rgba{0u32}
}

[unsafe return<int> effects(heap_alloc)]
main() {
  [vector<Vertex> mut] verts{}
  verts.push(Vertex{[px] 1.0f32, [py] 2.0f32, [pz] 3.0f32, [rgba] 0x11223344u32})
  verts.push(Vertex{[px] 4.0f32, [py] 5.0f32, [pz] 6.0f32, [rgba] 0xAABBCCDDu32})
  [Slice<Vertex, Read>] vs{verts.slice()}
  [ReadSlice<u8>] bytes{/std/ffi/sliceBytes<Vertex>(vs)}
  if(bytes.count() != 32i32) {
    return(1)
  }
  if(bytes.at(0i32) != 0x00u8 || bytes.at(1i32) != 0x00u8 ||
     bytes.at(2i32) != 0x80u8 || bytes.at(3i32) != 0x3Fu8) {
    return(2)
  }
  if(bytes.at(12i32) != 0x44u8 || bytes.at(13i32) != 0x33u8 ||
     bytes.at(14i32) != 0x22u8 || bytes.at(15i32) != 0x11u8) {
    return(3)
  }
  if(bytes.at(16i32) != 0x00u8 || bytes.at(17i32) != 0x00u8 ||
     bytes.at(18i32) != 0x80u8 || bytes.at(19i32) != 0x40u8) {
    return(4)
  }
  if(bytes.at(28i32) != 0xDDu8 || bytes.at(29i32) != 0xCCu8 ||
     bytes.at(30i32) != 0xBBu8 || bytes.at(31i32) != 0xAAu8) {
    return(5)
  }
  return(42)
}
)";
  const std::string srcPath = writeTemp("vm_slice_bytes_layout_c.prime", source);
  const std::string exePath = (testScratchPath("") / "vm_slice_bytes_layout_c_optexe").string();
  CHECK(runCommand("./primec --emit=vm " + srcPath + " --entry /main") == 42);
  CHECK(runCommand("./primec --emit=optexe " + srcPath + " --entry /main -o " + exePath) == 0);
  CHECK(runCommand(exePath) == 42);
}

TEST_CASE("sliceBytes supports u8 and rejects non-layout(c) structs") {
  const std::string u8Source = R"(
import /std/collections/*
import /std/collections/slice/*
import /std/ffi/*

[unsafe return<int> effects(heap_alloc)]
main() {
  [vector<u8> mut] raw{}
  raw.push(7u8)
  raw.push(19u8)
  [ReadSlice<u8>] bytes{/std/ffi/sliceBytes<u8>(raw.slice())}
  if(bytes.count() != 2i32 || bytes.at(0i32) != 7u8 || bytes.at(1i32) != 19u8) {
    return(1)
  }
  return(0)
}
)";
  const std::string u8Path = writeTemp("vm_slice_bytes_u8.prime", u8Source);
  CHECK(runCommand("./primec --emit=vm " + u8Path + " --entry /main") == 0);

  const std::string badSource = R"(
import /std/collections/*
import /std/collections/slice/*
import /std/ffi/*

[struct]
NotCLayout() {
  [public f32] x{0.0f32}
}

[unsafe return<int> effects(heap_alloc)]
main() {
  [vector<NotCLayout> mut] items{}
  items.push(NotCLayout{[x] 1.0f32})
  [ReadSlice<u8>] bytes{/std/ffi/sliceBytes<NotCLayout>(items.slice())}
  return(bytes.count())
}
)";
  std::string err;
  CHECK(compileErrorOf("vm_slice_bytes_non_layout_c_rejected", badSource, err) == 2);
  CHECK(err.find("size_of requires u8 or a flat layout(c) struct type") != std::string::npos);
}

TEST_SUITE_END();
