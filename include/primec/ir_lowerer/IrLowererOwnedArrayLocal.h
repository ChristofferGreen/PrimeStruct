#pragma once

#include <functional>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererLowerSetupStage.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// A mutable `array<T>` local (`T` a scalar or a struct of plain slots) owns its elements: bound from an array place (a local array, a parameter,
// a field or an element; `isTemporarySource` says the place is a temporary) it holds a heap copy, bound from a
// temporary it takes the temporary over and owns nothing until `assign` gives it a buffer; a read-only binding views
// the place (docs/spec/value-lifecycle.md, Copies). A call result that is a heap buffer (the expansion's flag says
// so, IrLowererReturnedArray.h) is owned by the local it is bound to, `mut` or not; a `mut` local bound from any other
// call result of such a definition copies it at run time. Called after the binding's slot
// received the pointer to the array it was bound from; does nothing for another kind of binding. Gives the local a
// drop flag and registers the scope-end free in the innermost file scope.
void bindOwnedArrayLocal(
    LocalInfo &info,
    const Expr &init,
    const LocalMap &locals,
    bool isTemporarySource,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage);

// Slots per element of an `array<T>` local that can own a copy of its elements: 1 for a scalar `T`, the struct's
// slot count for a struct `T` whose copy and destroy are plain slot copies, 0 for any other local.
int32_t ownedArrayElementSlots(const LocalInfo &info);

// Whether `assign` to the local copies elements instead of rebinding it: a `mut` array local or parameter whose
// elements copy as plain slots.
bool isOwnedArrayAssignTarget(const LocalInfo &info);

// `assign` of `rhs` to such an array local, leaving the local's pointer on the stack. A local with a drop flag owns
// its buffer: it takes a heap copy of an array place (or takes a temporary over) and frees the buffer it owned. A
// `mut` parameter (no drop flag) borrows the caller's array: the elements are copied into it, and a different count
// runs `emitCountMismatch`, since the caller's array keeps its size.
bool emitOwnedArrayLocalAssign(const LocalInfo &target,
                               const Expr &rhs,
                               const LocalMap &locals,
                               const ExprLocalsPredicateFn &emitExpr,
                               std::vector<IrInstruction> &instructions,
                               const Int32ProviderFn &allocTempLocal,
                               const ActionFn &emitCountMismatch);

// A struct whose fields are all one scalar kind lives as an array local. Whether `init` is a place such a binding of
// `structTypeName` copies the slots of: another such local, or an element access that is not a temporary.
bool isScalarStructPlaceSource(const Expr &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource);

} // namespace primec::ir_lowerer
