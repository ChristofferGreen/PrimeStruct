#pragma once

#include <optional>
#include <string>

#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// The first fixed-width scalar type (`i8`, `i16`, `u16`, `u32`) the program names in a definition or execution, as its
// text, or nullopt when it uses none. The frontend and semantics accept these types before any backend lowers them.
std::optional<std::string> findUnsupportedFixedWidthScalar(const Program &program);

} // namespace primec::ir_lowerer
