#pragma once

#include <optional>
#include <string>

#include "primec/hir/Hir.h"

namespace primec::ir_lowerer {

// The first use of a fixed-width scalar (`i8`, `i16`, `u16`) the lowerer cannot run yet, as text, or nullopt.
// A binding, parameter, return, literal, `convert<T>`, comparison, print or assignment of such a value runs on the
// slot kinds, and so do struct fields and `array<T>`, `Pointer<T>` and `Reference<T>` of one of them; math builtins
// and other containers (`vector<T>`, `map<K, V>`) do not yet. `u32` runs on the full lowering surface like `u8`.
std::optional<std::string> findUnsupportedFixedWidthScalar(const HirModule &hirModule);

} // namespace primec::ir_lowerer
