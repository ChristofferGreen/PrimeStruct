#pragma once

#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirDefinitionView.h"

namespace primec::ir_lowerer {

// The result shapes of a real call that are one slot, read from the definition's declared `return<T>` transform.

// A `string`, a `Pointer<T>`, a builtin `Result` or a stdlib error struct: the one-slot results of a library's
// functions.
bool hasSlotResultReturn(const HirDefinitionView &def);

// A `Reference<T>`: the address of a place the caller reaches, a program's own function's one-slot result.
bool hasReferenceResultReturn(const HirDefinitionView &def);

// A `Result<E>`, or a `Result<T, E>` whose value is a scalar or a `File`: one packed slot.
bool hasPackedResultReturn(const HirDefinitionView &def);

} // namespace primec::ir_lowerer
