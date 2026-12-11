#pragma once

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "pipeline/IrLowererLowerSetupStage.h"
#include "operators/IrLowererOperatorArithmeticHelpers.h"
#include "operators/IrLowererOperatorComparisonHelpers.h"
#include "operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructAssign.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// The queries and emitters the operator rules of `emitExpr` need, so they do not capture the expression lowerer.
struct OperatorExprServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  const SemanticProductTargetAdapter *semanticProductTargets;
  const StructAssignServices &structAssign;
  ExprLocalsPredicateFn emitExpr;
  // Lowers a value that runs conditionally or repeatedly inside one statement in a scope of its own.
  ExprLocalsPredicateFn emitScopedValueExpr;
  EmitConversionsAndCallsStatementWithLocalsFn emitStatement;
  ExprLocalsValueKindFn inferExprKind;
  InferConversionsAndCallsStructExprPathFn inferStructExprPath;
  CombineNumericKindsFn combineNumericKinds;
  EmitComparisonToZeroFn emitCompareToZero;
  Int32ProviderFn allocTempLocal;
  ActionFn emitPowNegativeExponent;
  ActionFn emitPointerIndexOutOfBounds;
  ActionFn emitArrayIndexOutOfBounds;
  ResolveConversionsAndCallsStringTableTargetFn resolveStringTableTarget;
  ConversionsAndCallsValueKindFromTypeNameFn valueKindFromTypeName;
  ConversionsAndCallsGetMathConstantNameFn getMathConstantName;
  ResolveConversionsAndCallsStructTypeNameFn resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  ResolveStructFieldSlotFn resolveStructFieldSlot;
  EmitConversionsAndCallsStructCopyFromPtrsFn emitStructCopyFromPtrs;
  ResolveConversionsAndCallsDefinitionCallFn resolveDefinitionCall;
  // The definition path of the expansion being lowered, or the function name.
  std::function<std::string()> currentScopePath;
  ExprStringFn resolveExprPath;
  ExprPredicateFn isBindingMutable;
  ExprPredicateFn hasExplicitBindingTypeTransform;
  ConversionsAndCallsBindingKindFn bindingKind;
  ConversionsAndCallsBindingValueKindFn bindingValueKind;
  ExprLocalInfoVisitorFn applyStructArrayInfo;
  ExprLocalInfoVisitorFn applyStructValueInfo;
  ActionFn pushFileScope;
  ActionFn popFileScope;
  std::function<void(const std::vector<int32_t> &)> emitFileScopeCleanup;
};

// Tries the operator rules in order on a call: arithmetic, comparison, clamp/min/max/trig, arc and hyperbolic,
// pow/abs/sign, saturate/rounding/roots, conversions and calls, and the control tail (return, if, match, block).
// Returns the result of the first rule that handled `expr` (false with `services.error` set on failure), or
// nothing when no rule applies and lowering goes on.
std::optional<bool> tryEmitOperatorExpr(const OperatorExprServices &services,
                                        const Expr &expr,
                                        const LocalMap &localsIn);

} // namespace primec::ir_lowerer
