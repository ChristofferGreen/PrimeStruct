#pragma once

#include <cstdint>

namespace primec {

// The unsigned 64-bit comparisons of the `/std/meta/value_*` requirement predicates. The pure IR comparison
// opcodes (primec/ir/IrPureSemantics.h) and the compile-time evaluator both call compareU64, so the VM,
// constant folding and compile-time evaluation agree on them without the frontend reaching into the VM.
enum class U64Comparison : uint8_t {
  Equal,
  NotEqual,
  Less,
  LessEqual,
  Greater,
  GreaterEqual,
};

constexpr bool compareU64(U64Comparison comparison, uint64_t lhs, uint64_t rhs) {
  switch (comparison) {
  case U64Comparison::Equal:
    return lhs == rhs;
  case U64Comparison::NotEqual:
    return lhs != rhs;
  case U64Comparison::Less:
    return lhs < rhs;
  case U64Comparison::LessEqual:
    return lhs <= rhs;
  case U64Comparison::Greater:
    return lhs > rhs;
  case U64Comparison::GreaterEqual:
    return lhs >= rhs;
  }
  return false;
}

} // namespace primec
