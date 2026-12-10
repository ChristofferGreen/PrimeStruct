#pragma once

#include <string_view>

namespace primec {

// The builtins the bitwise operators desugar to (docs/spec/transforms.md): `&` `bit_and`, `|` `bit_or`, `^` `bit_xor`,
// `~` `bit_not`, `<<` `shl` and `>>` `shr`. They are builtin operators like `plus`, on integer operands of one type
// (docs/spec/host-and-core-library.md).
inline bool isBitwiseOperatorName(std::string_view name) {
  return name == "bit_and" || name == "bit_or" || name == "bit_xor" || name == "bit_not" ||
         name == "shl" || name == "shr";
}

// The builtin operators with one operand: `negate` and `bit_not`.
inline bool isUnaryOperatorName(std::string_view name) {
  return name == "negate" || name == "bit_not";
}

} // namespace primec
