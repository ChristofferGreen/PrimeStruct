#pragma once

#include "WasmEmitterFloatDsl.h"

namespace primec {
namespace wasm_float {

// The decimal bignums of the float text helpers live in memory: a u32 limb count at the address, then that many u32
// limbs, least significant first (no leading zero limb; zero has no limb). A number holds `BigLimbs` limbs at most,
// 6,400 bits, more than the 1,100 decimal digits and the 1,100 binary digits a double needs together.
inline constexpr int64_t BigLimbs = 200;
inline constexpr int64_t BigStride = 4 + 4 * BigLimbs + 4;

inline uint32_t floatFn(const WasmRuntimeContext &runtime, WasmFloatHelper helper) {
  return runtime.floatFunction[static_cast<size_t>(helper)];
}

// Address of limb `index` of the number at `address`.
inline Ex limbAddress(const Ex &address, const Ex &index) {
  return add(add(address, 4), shl(index, 2));
}

// The bignum helpers (WasmEmitterFloatBig.cpp): the body of each, with the function indexes of the others from `runtime`.
WasmCodeBody buildBigHelper(WasmFloatHelper helper, const WasmRuntimeContext &runtime);

// The formatter (WasmEmitterFloatFormat.cpp): `FormatCore(bits, style, precision, destination, capacity) -> length` over
// the bits of the f64, and `FormatF64` with the f64 itself as the first parameter.
WasmCodeBody buildFormatCore(const WasmRuntimeContext &runtime);
WasmCodeBody buildFormatEntry(const WasmRuntimeContext &runtime);

// The parser (WasmEmitterFloatParse.cpp): `ParseCore(address, count, mode)` with mode 0 giving 1 or 0 (the text converts to a
// finite value) and mode 1 the bits of the value, and the entries `F64Ok` and `ParseF64` (an f64 result) over it.
WasmCodeBody buildParseCore(const WasmRuntimeContext &runtime);
WasmCodeBody buildParseEntry(const WasmRuntimeContext &runtime, bool wantValue);

} // namespace wasm_float
} // namespace primec
