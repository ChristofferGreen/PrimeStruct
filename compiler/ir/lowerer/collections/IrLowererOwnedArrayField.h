#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// An `array<T>` struct field is one slot holding a pointer to an owned heap buffer laid out like an array value:
// the count, then the elements inline. The struct owns the buffer: a copy of the struct clones it, a destroy frees
// it, and a null pointer is an empty, disowned field that both skip.
bool isOwnedArrayField(const StructSlotFieldInfo &field);

// Whether copying or destroying a value of the struct `structPath` runs anything beyond copying its slots (a
// `Copy`/`Move`/`Destroy` helper, a vector, an array or a sum, in it or in a nested struct).
bool arrayElementNeedsLifecycleCode(
    const std::string &structPath,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition);

// Slots per element of an `array<elementTypeText>` whose element is a struct (each element's slots live inline after
// the count), or 0 when the element is not a struct.
int32_t arrayStructElementSlots(
    const std::string &elementTypeText,
    const std::string &namespacePrefix,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout);

// Whether `expr` is an `array<T>{...}` literal, whose elements are temporaries nothing else destroys.
bool isArrayLiteralExpr(const HirExprView &expr);

// Code run for each element of an `array<T>` field whose elements need copy or destroy code: `copyElement(dest,
// src)` gives an element that starts as a slot copy of another what it owns, `destroyElement(element)` destroys one.
struct OwnedArrayElementHelpers {
  std::function<bool(int32_t, int32_t)> copyElement;
  std::function<bool(int32_t)> destroyElement;
};

// What the drop flag of an `array<T>` local says it owns: a heap buffer (and its elements), or, for elements that
// need destroy code, only the elements of an array literal living in the frame.
enum class OwnedArrayLocalFlag : int32_t { None = 0, Buffer = 1, Elements = 2 };

// Whether a field declared `typeName` / `typeTemplateArg` (or inline `array<T>`) is an `array<T>`; gives `T`.
bool splitArrayFieldElementType(const std::string &typeName,
                                const std::string &typeTemplateArg,
                                std::string &elementTypeOut);

// Fills `info` for an `array<elementTypeText>` field. An element is a scalar or a struct; for a struct whose copy or
// destroy runs code (a `Copy`/`Destroy`/`Move` helper, a `String`, a vector, an array) `arrayElementNeedsLifecycle`
// is set, and the field's copies and destroys run that code for each element.
bool resolveOwnedArrayFieldInfo(
    const std::string &fieldName,
    const std::string &structPath,
    const std::string &elementTypeText,
    const std::string &namespacePrefix,
    const ValueKindFromTypeNameFn &valueKindFromTypeName,
    const std::function<bool(const std::string &, StructSlotFieldInfo &, std::string &)>
        &resolveElementStruct,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveElementLayout,
    const std::function<bool(const std::string &)> &hasDefinition,
    StructSlotFieldInfo &info,
    std::string &error);

// Stores into the slot at `destFieldPtrLocal` a pointer to a new heap buffer holding a copy of the array value
// `srcArrayPtrLocal` points to (null stays null). Used to construct the field from an array value, and to give a
// copied struct a buffer of its own after its slots were copied.
void emitOwnedArrayClone(std::vector<IrInstruction> &instructions,
                         const Int32ProviderFn &allocTempLocal,
                         int32_t destFieldPtrLocal,
                         int32_t srcArrayPtrLocal,
                         int32_t elementSlots);

// The same for a struct copy: `destFieldPtrLocal` and `srcFieldPtrLocal` address the field slots, and the source
// slot is read to find the buffer to clone.
void emitOwnedArrayFieldCopy(std::vector<IrInstruction> &instructions,
                             const Int32ProviderFn &allocTempLocal,
                             int32_t destFieldPtrLocal,
                             int32_t srcFieldPtrLocal,
                             int32_t elementSlots);

// Initializes the mutable array local `localIndex`, which holds a pointer to the array it was bound from: with
// `copySource` it becomes a heap copy of that array. Returns the drop flag local, set while the local owns a buffer.
int32_t emitOwnedArrayLocalInit(std::vector<IrInstruction> &instructions,
                                const Int32ProviderFn &allocTempLocal,
                                int32_t localIndex,
                                bool copySource,
                                int32_t elementSlots);

// `assign` to a mutable array local `localIndex` whose drop flag `dropFlagLocal` is set while it owns a heap buffer:
// frees that buffer, then makes the local a heap copy of the array `srcArrayPtrLocal` points to (`copySource`, the
// flag is set) or takes the source over as is (a temporary, the flag is cleared).
void emitOwnedArrayAssign(std::vector<IrInstruction> &instructions,
                          const Int32ProviderFn &allocTempLocal,
                          int32_t localIndex,
                          int32_t dropFlagLocal,
                          int32_t srcArrayPtrLocal,
                          bool copySource,
                          int32_t elementSlots);

// Calls `visitElement(elementPtrLocal, otherElementPtrLocal)` to emit code run for each element of the buffer the
// field slot at `fieldPtrLocal` points to (nothing for a null buffer). With `otherFieldPtrLocal` >= 0 the element
// at the same index of that field's buffer, which has at least as many elements, is visited alongside (-1 otherwise).
bool emitOwnedArrayElementLoop(std::vector<IrInstruction> &instructions,
                               const Int32ProviderFn &allocTempLocal,
                               int32_t fieldPtrLocal,
                               int32_t otherFieldPtrLocal,
                               int32_t elementSlots,
                               const std::function<bool(int32_t, int32_t)> &visitElement);

// Frees the buffer of the field at `fieldPtrLocal` and clears the slot, so a second destroy is a no-op.
void emitOwnedArrayFieldDestroy(std::vector<IrInstruction> &instructions,
                                const Int32ProviderFn &allocTempLocal,
                                int32_t fieldPtrLocal);

} // namespace primec::ir_lowerer
