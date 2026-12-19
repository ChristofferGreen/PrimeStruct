#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <unordered_map>
#include <vector>

#include "primec/ir/Ir.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// A mutable `array<T>` local (`T` a scalar or a struct) owns its elements: bound from an array place (a local array, a parameter,
// a field or an element; `isTemporarySource` says the place is a temporary) it holds a heap copy, bound from a
// temporary it takes the temporary over and owns nothing until `assign` gives it a buffer; a read-only binding views
// the place (docs/spec/value-lifecycle.md, Copies). A call result that is a heap buffer (the expansion's flag says
// so, IrLowererReturnedArray.h) is owned by the local it is bound to, `mut` or not; a `mut` local bound from any other
// call result of such a definition copies it at run time. Called after the binding's slot
// received the pointer to the array it was bound from; does nothing for another kind of binding. Gives the local a
// drop flag and registers the scope-end free in the innermost file scope. When the elements need copy and destroy
// code, a copy runs it for each element, and a binding of an array literal (`mut` or not) owns the literal's
// elements, which its scope end destroys.
void bindOwnedArrayLocal(
    LocalInfo &info,
    const HirExprView &init,
    const LocalMap &locals,
    bool isTemporarySource,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage);

// Gives the local of an `array<T>` parameter `param` of struct elements what an array local of them has: the slots
// of an element and whether its copy or destroy runs code (`arrayElementLifecyclePath`), instead of the collection
// record its type names. Does nothing for another parameter.
void applyArrayParameterElementInfo(
    LocalInfo &info,
    const HirExprView &param,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition);

// A `copy` parameter of type `array<T>` (`info` its local, holding the pointer to the argument `arg`): the callee's
// body owns a copy of the caller's array, made as for a `mut` array local bound from `arg` (bindOwnedArrayLocal), and
// its scope end destroys the copied elements and frees the buffer. A temporary argument is the callee's as it is.
void bindArrayCopyParameter(
    LocalInfo &info,
    const HirExprView &arg,
    const LocalMap &callerLocals,
    bool isTemporaryArgument,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    LowerSetupStageState &setupStage);

// Slots per element of an `array<T>` local that can own a copy of its elements: 1 for a scalar `T`, the struct's
// slot count for a struct `T` (its copy and destroy code, if any, runs per element: `arrayElementLifecyclePath`),
// 0 for any other local.
int32_t ownedArrayElementSlots(const LocalInfo &info);

// Whether `assign` to the local copies elements instead of rebinding it: a `mut` array local or parameter whose
// elements copy as plain slots.
bool isOwnedArrayAssignTarget(const LocalInfo &info);

// `assign` of `rhs` to such an array local, leaving the local's pointer on the stack. A local with a drop flag owns
// its buffer: it takes a heap copy of an array place (or takes a temporary over) and frees the buffer it owned. A
// `mut` parameter (no drop flag) borrows the caller's array: the elements are copied into it, and a different count
// runs `emitCountMismatch`, since the caller's array keeps its size.
bool emitOwnedArrayLocalAssign(const LocalInfo &target,
                               const HirExprView &rhs,
                               const LocalMap &locals,
                               const ExprLocalsPredicateFn &emitExpr,
                               std::vector<IrInstruction> &instructions,
                               const Int32ProviderFn &allocTempLocal,
                               const ActionFn &emitCountMismatch);

// `assign` of `rhs` (its pointer in `srcPtrLocal`) to the array local `localIndex` whose elements need copy and
// destroy code (`helpers`). A local with a drop flag (`dropFlagLocal` >= 0) takes a heap copy of an array place, its
// copied elements running their copy code, or takes a temporary over (the elements of a literal become its own);
// then the elements it owned are destroyed and its buffer freed (OwnedArrayLocalFlag). A `mut` parameter (no drop
// flag) destroys the caller's elements and copies the new ones in; a different count runs `emitCountMismatch`.
bool emitOwnedArrayLocalElementsAssign(std::vector<IrInstruction> &instructions,
                                       const Int32ProviderFn &allocTempLocal,
                                       int32_t localIndex,
                                       int32_t dropFlagLocal,
                                       int32_t srcPtrLocal,
                                       const HirExprView &rhs,
                                       const LocalMap &locals,
                                       int32_t elementSlots,
                                       const OwnedArrayElementHelpers &helpers,
                                       const ActionFn &emitCountMismatch);

// Releases what the array in `bufferLocal` holds by the drop flag in `dropFlagLocal` (OwnedArrayLocalFlag): with
// `helpers` the elements are destroyed for any non-zero flag, and the buffer is freed for OwnedArrayLocalFlag::Buffer.
// The flag is left as is.
bool emitOwnedArrayLocalRelease(std::vector<IrInstruction> &instructions,
                                const Int32ProviderFn &allocTempLocal,
                                int32_t bufferLocal,
                                int32_t dropFlagLocal,
                                int32_t elementSlots,
                                const OwnedArrayElementHelpers *helpers);

// The per-element copy and destroy code of an `array<T>` whose element struct `elementPath` needs it, emitted into
// `instructions`. The helpers refer to `defMap`, `instructions`, `locals` and `error`, which must outlive them.
OwnedArrayElementHelpers makeOwnedArrayElementHelpers(
    const std::string &elementPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const Int32ProviderFn &allocTempLocal,
    std::vector<IrInstruction> &instructions,
    const LocalMap &locals,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::string &error);

// A struct whose fields are all one scalar kind lives as an array local. Whether `init` is a place such a binding of
// `structTypeName` copies the slots of: another such local, or an element access or a struct field that is not a temporary.
bool isScalarStructPlaceSource(const HirExprView &init,
                               const LocalMap &locals,
                               const std::string &structTypeName,
                               bool isTemporarySource);

} // namespace primec::ir_lowerer
