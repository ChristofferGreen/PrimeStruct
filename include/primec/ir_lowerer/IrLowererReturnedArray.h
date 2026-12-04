#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererLowerReturnEmitStage.h"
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

// Whether the call `expr` only reads or copies its arguments, so that a returned array passed to it can be freed
// at the end of the statement: `at`, `count`, `assign` to an owned array local, a call that returns a scalar.
bool callReadsReturnedArrays(
    const Expr &expr,
    const LocalMap &locals,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<std::string(const Expr &, const LocalMap &)> &inferStructExprPath);

// Whether an expansion of `callee` can return an array that owns a heap buffer: it declares an `array<T>` result
// (a result type that is inferred, or a vector or map, never hands over a buffer).
bool mayReturnOwnedArray(const Definition &callee);

// Whether `callee` declares an `array<T>` result with a scalar `T` (the results that can own a heap buffer).
bool declaresScalarArrayResult(const Definition &callee,
                               const ValueKindFromTypeNameFn &valueKindFromTypeName);

} // namespace primec::ir_lowerer
