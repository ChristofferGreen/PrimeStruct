#pragma once

#include "helpers/SemanticsHelpers.h"
#include "primec/ast/Ast.h"

#include <string>

namespace primec::semantics {

// Matches a bare or `/std/intrinsics/simd/`-qualified compiler SIMD intrinsic name.
bool getBuiltinSimdName(const Expr &expr, std::string &out);

// Returns the scalar return kind for a compiler SIMD intrinsic, or ReturnKind::Void for buffer
// store intrinsics, or ReturnKind::Unknown if `name` is not a SIMD intrinsic.
ReturnKind simdBuiltinReturnKind(const std::string &name);

// True for compiler SIMD intrinsics that do not push a result value.
bool isVoidSimdBuiltinName(const std::string &name);

} // namespace primec::semantics
