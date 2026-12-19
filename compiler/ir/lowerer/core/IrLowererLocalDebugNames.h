#pragma once

#include <cstddef>
#include "core/IrLowererHirExprView.h"
#include <string>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/ir/IrLocalDebugSlots.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// The names a debugger shows for the frame slots of a lowered function (`IrFunction::localDebugSlots`). A compile
// that no debugger reads and that writes no module never calls these, so its IR is the same as without them.
//
// A scalar local names its own slot. A struct local that owns a block in the frame names the block's header slot
// with the struct's path and each field slot with the dotted path `local.field` (`local.inner.field` for a nested
// struct; the slots of a field that takes several, such as a vector record, are `local.field`, `local.field#1`, ...),
// because the frame block is not the packed `IrStructLayout`: it has a header slot and a slot per scalar field.
// The slot that holds the block's address is marked as the compiler's (`hiddenSlotType`), so a debugger lists none.

// Names the slots of the binding `stmt` that was just lowered into `locals`. `firstInstruction` is the size of
// `function.instructions` before the statement, to find the block it allocated.
void recordBindingDebugSlots(IrFunction &function,
                             const HirExprView &stmt,
                             const LocalMap &locals,
                             size_t firstInstruction,
                             const ResolveStructSlotLayoutFn &resolveStructSlotLayout);

// Marks the frame slots `[firstSlot, endSlot)` as one range that an inlined call to `calleePath` took as the body's,
// not the caller's (`inlinedBodySlotCount` in primec/ir/IrLocalDebugSlots.h reads the mark). Only the outermost
// inlined call is marked: the calls nested in its body took slots inside its range. A debugger lists no slot of the
// range except those a named local of the caller claims.
void recordInlinedBodySlots(IrFunction &function,
                            const std::string &calleePath,
                            int32_t firstSlot,
                            int32_t endSlot);

// Marks the slots in `[firstSlot, endSlot)` that no entry of `function.localDebugSlots` from index `firstEntry` on
// covers as compiler temporaries of the caller's own statement (drop flags, the temporaries of an initializer, the
// cleanup of a scope), so a debugger lists none of them. Slots a named local or an inlined range claims stay as
// they are.
void recordStatementTemporarySlots(IrFunction &function,
                                   size_t firstEntry,
                                   int32_t firstSlot,
                                   int32_t endSlot);

// Names the parameters of an inlined call to `calleePath` that took a slot of their own at or after `firstSlot`, as
// `<callee name>.<parameter>`, in the type the callee declares. A parameter that aliases a slot of the caller is not
// named again. Only a call to a program function is named: the parameters of an inlined stdlib helper stay hidden
// with the rest of its body.
void recordInlinedParameterSlots(IrFunction &function,
                                 const std::string &calleePath,
                                 const HirExprViewRange &callParams,
                                 const LocalMap &calleeLocals,
                                 int32_t firstSlot);

// Names the slot of a parameter (or the receiver `this`) that the prologue stores into `info.index`.
void recordParameterDebugSlot(IrFunction &function,
                              const std::string &name,
                              const Expr *declaration,
                              const LocalInfo &info);

} // namespace primec::ir_lowerer
