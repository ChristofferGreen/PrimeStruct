#pragma once

#include <cstddef>
#include <string>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// The names a debugger shows for the frame slots of a lowered function (`IrFunction::localDebugSlots`). A compile
// that no debugger reads and that writes no module never calls these, so its IR is the same as without them.
//
// A scalar local names its own slot. A struct local that owns a block in the frame names the block's header slot
// with the struct's path and each field slot with the dotted path `local.field` (`local.inner.field` for a nested
// struct; the slots of a field that takes several, such as a vector record, are `local.field`, `local.field#1`, ...),
// because the frame block is not the packed `IrStructLayout`: it has a header slot and a slot per scalar field.
// The slot that holds the block's address stays unnamed.

// Names the slots of the binding `stmt` that was just lowered into `locals`. `firstInstruction` is the size of
// `function.instructions` before the statement, to find the block it allocated.
void recordBindingDebugSlots(IrFunction &function,
                             const Expr &stmt,
                             const LocalMap &locals,
                             size_t firstInstruction,
                             const ResolveStructSlotLayoutFn &resolveStructSlotLayout);

// Names the slot of a parameter (or the receiver `this`) that the prologue stores into `info.index`.
void recordParameterDebugSlot(IrFunction &function,
                              const std::string &name,
                              const Expr *declaration,
                              const LocalInfo &info);

} // namespace primec::ir_lowerer
