#pragma once

#include <string_view>

namespace primec {

// The string heap functions (`__pstext_*`, see primec/runtime/VmTextHeap.h) the arm64 native backend
// answers itself with emitted code. A text block comes from the pooled heap, sized by the VM's size classes, with
// its size in the block header; the statistics and the limit count live text blocks in the data segment.
enum class NativeTextHost {
  NotText,  // not a `__pstext_*` function
  Alloc,    // __pstext_alloc(size) -> Pointer<u8>
  TryAlloc, // __pstext_try_alloc(size) -> Pointer<u8> (null on failure)
  Free,     // __pstext_free(Pointer<u8>)
  Capacity, // __pstext_capacity(Pointer<u8>) -> u64
  Length,   // __pstext_length(Pointer<u8>) -> i32
  Usable,   // __pstext_usable(Pointer<u8>) -> u64
  Argument, // __pstext_argument(i32) -> Pointer<u8>: the entry argument at the index in a fresh block
  Move,    // __pstext_move(Pointer<u8> destination, Pointer<u8> source, u64 count): overlap allowed
  Fill,    // __pstext_fill(Pointer<u8> destination, u64 value, u64 count)
  Compare, // __pstext_compare(Pointer<u8> a, Pointer<u8> b, u64 count) -> i32: -1, 0 or 1
  Find,    // __pstext_find(Pointer<u8> address, u64 count, u64 value) -> i32: the index or -1
  Literal, // __pstext_literal(string) -> Pointer<u8>: the address of a string literal's bytes in the image
  Stat,        // __pstext_stat(u64 which) -> u64: a counter of the text blocks (0 to 8)
  SetLimit,    // __pstext_set_limit(u64 bytes): the most bytes of live text blocks (0 for no limit)
  ArenaBegin,  // __pstext_arena_begin(): the text blocks that follow come from a bump region
  ArenaEnd,    // __pstext_arena_end(): the innermost arena's blocks are free at once
  ForeignTestRegion,  // __pstext_foreign_test_region(u64 length, u64 readOnly) -> Pointer<u8> (test only)
  ForeignTestRelease, // __pstext_foreign_test_release(Pointer<u8>) (test only)
  ForeignView,        // __pstext_foreign_view(u64 owner, u64 base, u64 length) -> Pointer<u8>
  ForeignRelease,     // __pstext_foreign_release(u64 owner)
  Unsupported, // a `__pstext_*` function the native backend does not answer yet
};

// The function an import names; the stdlib declares them inside a namespace, so the import name may
// carry a path.
inline NativeTextHost nativeTextHost(std::string_view importName) {
  const size_t slash = importName.rfind('/');
  const std::string_view leaf = slash == std::string_view::npos ? importName : importName.substr(slash + 1);
  if (leaf.rfind("__pstext_", 0) != 0) {
    return NativeTextHost::NotText;
  }
  if (leaf == "__pstext_alloc") {
    return NativeTextHost::Alloc;
  }
  if (leaf == "__pstext_try_alloc") {
    return NativeTextHost::TryAlloc;
  }
  if (leaf == "__pstext_free") {
    return NativeTextHost::Free;
  }
  if (leaf == "__pstext_capacity") {
    return NativeTextHost::Capacity;
  }
  if (leaf == "__pstext_length") {
    return NativeTextHost::Length;
  }
  if (leaf == "__pstext_usable") {
    return NativeTextHost::Usable;
  }
  if (leaf == "__pstext_argument") {
    return NativeTextHost::Argument;
  }
  if (leaf == "__pstext_move") {
    return NativeTextHost::Move;
  }
  if (leaf == "__pstext_fill") {
    return NativeTextHost::Fill;
  }
  if (leaf == "__pstext_compare") {
    return NativeTextHost::Compare;
  }
  if (leaf == "__pstext_find") {
    return NativeTextHost::Find;
  }
  if (leaf == "__pstext_literal") {
    return NativeTextHost::Literal;
  }
  if (leaf == "__pstext_stat") {
    return NativeTextHost::Stat;
  }
  if (leaf == "__pstext_set_limit") {
    return NativeTextHost::SetLimit;
  }
  if (leaf == "__pstext_arena_begin") {
    return NativeTextHost::ArenaBegin;
  }
  if (leaf == "__pstext_arena_end") {
    return NativeTextHost::ArenaEnd;
  }
  if (leaf == "__pstext_foreign_test_region") {
    return NativeTextHost::ForeignTestRegion;
  }
  if (leaf == "__pstext_foreign_test_release") {
    return NativeTextHost::ForeignTestRelease;
  }
  if (leaf == "__pstext_foreign_view") {
    return NativeTextHost::ForeignView;
  }
  if (leaf == "__pstext_foreign_release") {
    return NativeTextHost::ForeignRelease;
  }
  return NativeTextHost::Unsupported;
}

// The whole-file text functions (`__pstext_file_size`, `_file_read`, `_file_write`) the arm64 native backend answers
// with calls of the C library (`fopen`, `fread`, `fwrite`, ...), as the VM answers them; `nativeTextHost` keeps naming
// them `Unsupported` for the targets that do not answer them.
enum class NativeFileHost { None, Size, Read, Write };

inline NativeFileHost nativeFileHost(std::string_view importName) {
  const size_t slash = importName.rfind('/');
  const std::string_view leaf =
      slash == std::string_view::npos ? importName : importName.substr(slash + 1);
  if (leaf == "__pstext_file_size") {
    return NativeFileHost::Size;
  }
  if (leaf == "__pstext_file_read") {
    return NativeFileHost::Read;
  }
  if (leaf == "__pstext_file_write") {
    return NativeFileHost::Write;
  }
  return NativeFileHost::None;
}

// The float text functions of the string heap (`__pstext_format_f64`, `__pstext_f64_ok`, `__pstext_parse_f64`) that the
// Wasm emitter answers with helper functions of the module (no host import, in both profiles). The native backends do
// not answer them, so `nativeTextHost` keeps naming them `Unsupported`.
enum class FloatTextHost {
  None,
  Format, // __pstext_format_f64(f64 value, i32 style, i32 precision, Pointer<u8> destination, u64 capacity) -> i32
  Ok,     // __pstext_f64_ok(Pointer<u8> address, u64 count) -> i32
  Parse,  // __pstext_parse_f64(Pointer<u8> address, u64 count) -> f64
};

inline FloatTextHost floatTextHost(std::string_view importName) {
  const size_t slash = importName.rfind('/');
  const std::string_view leaf =
      slash == std::string_view::npos ? importName : importName.substr(slash + 1);
  if (leaf == "__pstext_format_f64") {
    return FloatTextHost::Format;
  }
  if (leaf == "__pstext_f64_ok") {
    return FloatTextHost::Ok;
  }
  if (leaf == "__pstext_parse_f64") {
    return FloatTextHost::Parse;
  }
  return FloatTextHost::None;
}

} // namespace primec
