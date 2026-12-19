#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "primec/ast/Ast.h"

namespace primec {

// Canonical std::function callback aliases shared by the emitter, lowerer and
// their testing mirrors. One name per signature; a call site's meaning comes
// from the parameter or field it initializes, not from a bespoke alias. The
// signatures that mention lowerer-local types (LocalMap, LocalInfo, HirExprView) live next
// to those types in compiler/ir/lowerer/core/IrLowererSharedTypes.h.
using Int32ProviderFn = std::function<int32_t()>;
using SizeProviderFn = std::function<size_t()>;
using ActionFn = std::function<void()>;

} // namespace primec
