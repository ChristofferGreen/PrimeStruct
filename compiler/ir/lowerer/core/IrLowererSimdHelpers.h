#pragma once

#include "core/IrLowererHirExprView.h"
#include "core/IrLowererSharedTypes.h"
#include "operators/IrLowererOperatorExprRules.h"

#include <optional>
#include <string>

namespace primec::ir_lowerer {

// Matches a bare or `/std/intrinsics/simd/`-qualified compiler SIMD intrinsic name.
bool getBuiltinSimdName(const HirExprView &expr, std::string &out);

// True for compiler SIMD intrinsics that emit no result value onto the operand stack.
bool isVoidSimdBuiltinCall(const HirExprView &expr);

// ValueKind returned by a SIMD intrinsic, or Unknown if not a value-returning SIMD intrinsic.
LocalInfo::ValueKind simdBuiltinValueKind(const std::string &name);

// Emits portable 128-bit SIMD IR opcodes for compiler SIMD intrinsics.
// Returns std::nullopt when `expr` is not a SIMD intrinsic.
std::optional<bool> tryEmitSimdBuiltinExpr(const OperatorExprServices &services,
                                           const HirExprView &expr,
                                           const LocalMap &localsIn);

} // namespace primec::ir_lowerer
