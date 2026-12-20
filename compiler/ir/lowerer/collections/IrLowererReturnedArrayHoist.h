#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// A returned array that is an argument of another call is bound to a hidden local that lives to the end of the
// statement and frees the buffer there (docs/spec/value-lifecycle.md, Copies). When the call only reads or copies
// its arguments that is all there is to it; when the call itself returns an array it may return the argument as it
// is, so the result can be the hidden local's buffer: `emitReturnedArrayAliasHandoff` checks for that at run time and
// moves the ownership to the call result.

// A hidden local that holds a returned array argument.
struct HoistedReturnedArray {
  int32_t slotLocal = -1;
  int32_t flagLocal = -1;
};

// What the hoist needs from the lowering; built once and shared by every expression.
struct ReturnedArrayHoistInput {
  LowerSetupStageState &setupStage;
  const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall;
  const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo;
  const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath;
  Int32ProviderFn allocTempLocal;
  std::function<bool(const HirExprView &, LocalMap &)> emitStatement;
};

struct ReturnedArrayHoistResult {
  HirBuiltExpr rewritten;
  LocalMap locals;
  std::vector<HoistedReturnedArray> hoisted;
  // The call returns an array: its result may be one of the hoisted buffers.
  HirDefinitionPtr arrayCallee = nullptr;
  // Lowering a hoisted argument failed (the lowering error is set).
  bool failed = false;
};

// Whether `expr` is a call inside a statement that has a call among its arguments: the only expressions the hoist
// looks at, so the check is cheap for every other expression.
bool mayHoistReturnedArrayArguments(const LowerSetupStageState &setupStage,
                                    const HirExprView &expr);

// Hoists the returned-array arguments of `expr` into hidden locals when that is safe; returns whether it did.
bool hoistReturnedArrayArguments(const ReturnedArrayHoistInput &input,
                                 const LocalMap &locals,
                                 const HirExprView &expr,
                                 ReturnedArrayHoistResult &result);

// An expression statement that calls a definition returning an array that can own a heap buffer (`dup_array(a)`
// alone): the call result is bound to a hidden local that frees the buffer, and destroys elements it owns, at the end
// of the statement. Returns false and emits nothing when `stmt` is no such call; else `lowered` says whether
// lowering the binding succeeded.
bool bindDiscardedReturnedArray(const ReturnedArrayHoistInput &input,
                                const LocalMap &locals,
                                const HirExprView &stmt,
                                bool &lowered);

// Called with the result of the rewritten call on the stack: when the result is one of the hoisted buffers the
// result's ownership flag (and the flag of the expansion that returns the call as it is, `parentFlagLocal`, may be -1)
// takes over the hidden local's drop flag, so the hidden local no longer frees it. `resultFlagLocal` is the flag of
// the call's expansion.
void emitReturnedArrayAliasHandoff(std::vector<IrInstruction> &instructions,
                                   const Int32ProviderFn &allocTempLocal,
                                   const std::vector<HoistedReturnedArray> &hoisted,
                                   int32_t resultFlagLocal,
                                   int32_t parentFlagLocal);

} // namespace primec::ir_lowerer
