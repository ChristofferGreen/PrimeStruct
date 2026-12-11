#pragma once

#include <cstdint>

#include "operators/IrLowererMathEmitter.h"

namespace primec::ir_lowerer {

// Correctly reduced f64 `exp` and `log` for the math builtins (docs/spec/host-and-core-library.md, accuracy of
// `exp`, `log` and `pow`). Every function takes a MathEmitter set to f64, allocates its own temporaries and
// reads and writes f64 locals; an f32 builtin widens its argument first and narrows the result. The sequences
// use plain f64 arithmetic only (no fused multiply-add), so every backend runs them the same way.

// `hi + lo` is log(x), to about 2^-70 relative, for a finite positive `x` (subnormals included). Outside that
// domain `hi` is the C result (NaN for a negative or NaN `x`, -inf for zero, +inf for +inf) and `lo` is 0.
void emitPreciseLog(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t xLocal,
                    int32_t hiLocal,
                    int32_t loLocal);

// `out` is exp(hi + lo), within about one ulp for a normal result, where `lo` is a correction far below the
// ulp of `hi` (pass a local holding 0 for a plain exp). NaN stays NaN, results past the f64 range are +inf or 0.
void emitPreciseExp(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t hiLocal,
                    int32_t loLocal,
                    int32_t outLocal);

// `hi + lo` is the exact product `a * b` (Dekker's algorithm), for |a| and |b| below 2^995.
void emitTwoProduct(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t aLocal,
                    int32_t bLocal,
                    int32_t hiLocal,
                    int32_t loLocal);

// `out` is `(hi + lo) * (scaleHi + scaleLo)` rounded once more: log2 and log10 from a natural log.
void emitScaledSum(MathEmitter &fe,
                   const Int32ProviderFn &allocTempLocal,
                   int32_t hiLocal,
                   int32_t loLocal,
                   double scaleHi,
                   double scaleLo,
                   int32_t outLocal);

// `out` is pow(base, exponent) for the f64 locals: 1 for a base of 1 or an exponent of 0, NaN for a negative
// base, and exp(exponent * log(base)) with the product kept to double precision otherwise.
void emitPrecisePow(MathEmitter &fe,
                    const Int32ProviderFn &allocTempLocal,
                    int32_t baseLocal,
                    int32_t exponentLocal,
                    int32_t outLocal);

} // namespace primec::ir_lowerer
