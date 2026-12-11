#pragma once

#include "primec/ast/Ast.h"

namespace primec::semantics {

// Whether `def` declares a struct-like type (struct, enum, pod, handle and the like) rather than a function.
bool isStructLikeDefinition(const Definition &def);

} // namespace primec::semantics
