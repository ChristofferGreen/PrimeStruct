#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererInlineStructArgHelpers.h"
#include "primec/ir_lowerer/IrLowererLowerReturnEmitStage.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayField.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/ir_lowerer/IrLowererStructTypeHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// A definition that returns an `array<T>` is expanded inline, so the array it returns is a block of the caller's
// frame or a heap buffer a `mut` local of the callee owned. Each expansion keeps a flag local that is set when the
// result is such a heap buffer: the caller that binds the result owns it from then on, and one that only reads it
// frees it at the end of the statement (docs/spec/value-lifecycle.md, Copies).

// Allocates the flag local of an expansion and clears it; the flag is set by `emitReturnedArrayHandoff`.
int32_t emitReturnedArrayFlagInit(std::vector<IrInstruction> &instructions,
                                  const Int32ProviderFn &allocTempLocal);

// `return(name)` of an array local that owns a heap buffer: the flag of the expansion takes the drop flag's value,
// so the caller that receives the pointer receives the ownership. The local's own flag is cleared by the return
// that follows.
void emitReturnedArrayHandoff(std::vector<IrInstruction> &instructions,
                              const LocalInfo &returned,
                              int32_t resultFlagLocal);

// Called when an expansion of `context` ends, with the expansion that contains it (`parent`, may be null): records
// the result and, when `parent` returns this call's result as is (`return(callee(...))`), hands the flag on.
void publishReturnedArrayResult(std::vector<IrInstruction> &instructions,
                                ReturnedArrayResult &published,
                                const LowerReturnEmitInlineContext &context,
                                const LowerReturnEmitInlineContext *parent);

// The flag local that says whether the call result of `callee` that was just emitted is an owned heap buffer, or -1.
int32_t returnedArrayOwnedFlag(const ReturnedArrayResult &published, const Definition *callee);

// The ownership flag of the returned array the call `arg` just yielded, or -1 when `arg` is not such a call.
int32_t returnedArrayOwnedFlagOfCall(
    const ReturnedArrayResult &published,
    const Expr &arg,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall);

// Initializes an owned `array<T>` struct field (the slot `destFieldPtrLocal` points to) from the call result `arg`,
// whose array pointer is in `srcArrayLocal`: an owned heap buffer is taken over (its flag is cleared), any other
// array is cloned. When the elements need copy or destroy code `emitViewCopy` is given: it emits the clone of a
// result that views a place (its elements copied), and a frame array whose elements the result owns is cloned with
// its elements taken over. Returns false and emits nothing when `arg` is not a call that returns an array.
bool emitReturnedArrayFieldInit(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const ReturnedArrayResult &published,
    const Expr &arg,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    int32_t destFieldPtrLocal,
    int32_t srcArrayLocal,
    int32_t elementSlots,
    const std::function<bool()> &emitViewCopy = {});

// The struct-argument emitter's callback (IrLowererInlineStructArgHelpers.h) that initializes an `array<T>` field from
// a call that returns an array with `emitReturnedArrayFieldInit`. `instructions`, `published` and
// `resolveDefinitionCall` must outlive it.
ReturnedArrayFieldInitFn makeReturnedArrayFieldInit(
    std::vector<IrInstruction> &instructions,
    Int32ProviderFn allocTempLocal,
    const ReturnedArrayResult &published,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall);

// `assign` of a whole `array<T>` struct field (the slot `destFieldPtrLocal` points to) from `rhs`, whose array
// pointer is in `srcArrayLocal`: the new array is taken over (an owned returned buffer) or cloned (any other array,
// read before the old buffer goes, so `bag.values = bag.values` stays valid), then the old buffer is freed. With
// `elementHelpers` the elements need copy or destroy code: a cloned place's elements are copied, a literal's are
// taken over, and the old buffer's elements are destroyed before it is freed.
bool emitOwnedArrayFieldAssign(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const ReturnedArrayResult &published,
    const Expr &rhs,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    int32_t destFieldPtrLocal,
    int32_t srcArrayLocal,
    int32_t elementSlots,
    const OwnedArrayElementHelpers *elementHelpers = nullptr);

// The element struct of the `array<T>` result `callee` declares when copying or destroying `T` runs code (a `String`
// field, a vector, a helper), else empty: such a result hands its elements on with the array, and its flag says
// whether it owns a heap buffer and its elements (OwnedArrayLocalFlag::Buffer), only the elements of a frame array
// (OwnedArrayLocalFlag::Elements) or nothing (a view of a place).
std::string returnedArrayLifecycleElement(
    const Definition &callee,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition);

// A `mut` array local `localIndex` bound from a call result whose flag `ownedFlagLocal` is clear (a view of a
// parameter, a field or an element, or a frame array) gets a heap copy of its own and the flag is set, so a write
// through the local never reaches the caller's array. `elementSlots` is the slot count of one element; with
// `elementHelpers` each copied element runs its copy code. A result that owns its elements (any other flag) is the
// local's as it is.
bool emitReturnedArrayMutCopy(std::vector<IrInstruction> &instructions,
                              const Int32ProviderFn &allocTempLocal,
                              int32_t localIndex,
                              int32_t ownedFlagLocal,
                              int32_t elementSlots,
                              const OwnedArrayElementHelpers *elementHelpers = nullptr);

// Whether the call `expr` only reads or copies its arguments, so that a returned array passed to it can be freed
// at the end of the statement: `at`, `count`, `assign` to an owned array local, a call that returns a scalar.
bool callReadsReturnedArrays(
    const Expr &expr,
    const LocalMap &locals,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<std::string(const Expr &, const LocalMap &)> &inferStructExprPath);

// Whether a definition with this result can return an array that owns a heap buffer: an `array<T>` result with a
// scalar `T`, declared or inferred (a vector, a map or an array of strings never hands over a buffer).
bool returnsOwnableArray(const ReturnInfo &info);

// Whether an expansion of `callee` can return an array that owns a heap buffer: `returnsOwnableArray` and
// `definitionResultIsArray` both hold.
bool mayReturnOwnedArray(
    const Definition &callee,
    const ReturnInfo &info,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    ReturnedArrayResult &published);

// Whether the result of `callee` is an `array<T>` and not a vector or a map, which return info does not tell apart:
// declared as an array, or (no declared result type) returned from an `array<T>` local or parameter, an array
// literal or a call to such a definition.
// The answer is kept per definition in `published.arrayResultCache`; a definition that is being decided counts as no
// array, which ends recursion through a cycle of definitions.
bool definitionResultIsArray(
    const Definition &callee,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    ReturnedArrayResult &published);

} // namespace primec::ir_lowerer
