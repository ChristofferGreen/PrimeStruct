#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {


struct LowerStatementsCallsStepInput {

  ExprLocalsValueKindFn inferExprKind;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  ExprLocalsPredicateFn emitExpr;
  Int32ProviderFn allocTempLocal;

  ExprStringFn resolveExprPath;
  std::function<HirDefinitionPtr(const std::string &)> findDefinitionByPath;
  std::function<HirDefinitionPtr(const std::string &)> resolveDestroyHelperForStruct;
  std::function<HirDefinitionPtr(const std::string &)> resolveMoveHelperForStruct;

  ExprLocalsPredicateFn isArrayCountCall;
  ExprLocalsPredicateFn isStringCountCall;
  ExprLocalsPredicateFn isVectorCapacityCall;
  ResolveStructSlotLayoutFn resolveStructSlotLayout;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  ActionFn emitArrayIndexOutOfBounds;
  ActionFn emitVectorCapacityExceeded;
  ActionFn emitVectorPopOnEmpty;
  ActionFn emitVectorIndexOutOfBounds;
  ActionFn emitVectorReserveNegative;
  ActionFn emitVectorReserveExceeded;
  // Gives the builtin vector record pushed at `destPtrLocal` (a slot copy of the one at
  // `srcPtrLocal`) a buffer of its own; `elementTypeText` is the pushed vector's type.
  std::function<bool(int32_t, int32_t, const std::string &, const std::string &, const LocalMap &)>
      emitPushedVectorCopy;
  // Finishes copying a struct pushed from a place (its slots are already at `destPtrLocal`): runs
  // its `Copy` helper or its fields' copies, so the element owns what it holds.
  std::function<bool(int32_t, int32_t, const std::string &, const LocalMap &)> emitPushedStructCopy;
  // A legacy `Result.ok(x)` pushed onto a vector of stdlib Result sums: `isResultOkSumArgument` tells whether the
  // payload is one, and `emitResultOkArgument` builds the sum for the element type in fresh locals and pushes its
  // address (nullopt when the payload or element type is no such pair).
  std::function<bool(const HirExprView &)> isResultOkSumArgument;
  std::function<std::optional<bool>(const HirExprView &, const std::string &, const LocalMap &)>
      emitResultOkArgument;
  // Whether a struct-valued payload is a temporary the vector takes over (a constructor or a call
  // result) rather than a place that keeps owning it.
  std::function<bool(const HirExprView &, const LocalMap &)> isTemporaryStructSource;
  // The struct path (or nested builtin vector path) of a vector element type that needs
  // destroying when `pop` or `clear` drops it; empty when the element owns nothing. Returns false
  // when the element type cannot be resolved.
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveDroppedVectorElementStructPath;
  // Destroys the value of `structPath` at the address in the given local.
  std::function<bool(int32_t, const std::string &, const LocalMap &)> emitStructDestroyFromPtr;
  // The element type text a specialization of the stdlib vector struct was made for (`String`), spelled as at its
  // first use; empty when `structPath` is no such specialization.
  std::function<std::string(const std::string &)> resolveVectorRecordElementTypeText;

  std::vector<IrInstruction> *instructions = nullptr;
};

bool runLowerStatementsCallsStep(const LowerStatementsCallsStepInput &input,
                                 const HirExprView &stmt,
                                 const LocalMap &localsIn,
                                 std::string &errorOut);

} // namespace primec::ir_lowerer
