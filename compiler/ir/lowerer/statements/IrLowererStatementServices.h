#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "bindings/IrLowererBindingLocalInfo.h"
#include "bindings/IrLowererBindingAdapters.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "statements/IrLowererExprStatements.h"
#include "statements/IrLowererLoopStatements.h"
#include "inference/IrLowererLowerInferenceSetup.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "statements/IrLowererReturnStatementPrep.h"
#include "collections/IrLowererReturnedArrayHoist.h"
#include "flow/IrLowererScopeCleanup.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "calls/IrLowererTaskSpawnBinding.h"
#include "bindings/IrLowererStorageResolution.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// The helpers of the statement lowerer that only the lowering stage defines (closures over its other state).
struct StatementHelpers {
  const ReturnedArrayHoistInput &returnedArrayHoistInput;
  const ScopeCleanupServices &scopeCleanupServices;
  std::function<bool(const HirExprView &, const LocalMap &)> emitScopedValueExpr;
  std::function<bool(const HirExprView &, const LocalMap &)> isPlaceInStatementVectorTemporary;
  std::function<std::string(const HirExprView &, const LocalMap &)> discardedTemporaryStructPath;
  std::function<std::string(const HirExprView &, const LocalMap &)> discardedTemporarySumPath;
  std::function<bool(const LowerSetupStageState::DropEntry &)> emitBuiltinVectorDrop;
  std::function<bool(const HirExprView &, const LocalMap &, int32_t, int32_t, const std::string &)>
      emitBuiltinVectorSlotInit;
  std::function<bool(int32_t, int32_t, const std::string &, const std::string &, const LocalMap &)>
      emitPushedVectorCopy;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveDroppedVectorElementStructPath;
  std::function<bool(int32_t, const std::string &, const LocalMap &)> emitStructDestroyFromPtr;
};

// What lowering a statement needs: the function being built and its set-up state, the type, struct, call and
// binding queries, the emitters, and the services of the statement families (bindings, returns, loops, expression
// statements). Built once per lowering after `emitExpr` exists; the emitters are references into the stage state
// because the lowerer assigns them after the services exist. The members carry the names the lowering stage uses
// for the same objects.
struct StatementServices {
  StatementServices(LowerSetupStageState &setupStageIn,
                    LowerReturnEmitStageState &stateOutIn,
                    SumHelpersContext &sumHelpersIn,
                    std::string &errorIn,
                    const StatementHelpers &helpers);

  const StatementHelpers helpers;
  LowerSetupStageState &setupStage;
  LowerReturnEmitStageState &stateOut;
  std::string &error;
  SumHelpersContext &sumHelpers;
  const CallResolutionAdapters &callResolutionAdapters;

  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  const std::unordered_set<std::string> &structNames;
  IrFunction &function;
  bool &sawReturn;
  int32_t &nextLocal;
  std::vector<std::vector<int32_t>> &fileScopeStack;
  const std::optional<ResultReturnInfo> &currentReturnResult;
  const bool &returnsVoid;
  const int32_t &realCallStructReturnLocal;
  LowerReturnEmitInlineContext *&activeInlineContext;

  const ExprPredicateFn &isBindingMutable;
  const ExprLocalInfoVisitorFn &setReferenceArrayInfo;
  const BindingKindFromTransformsFn &bindingKind;
  const ExprPredicateFn &isStringBinding;
  const ExprPredicateFn &isFileErrorBinding;
  const BindingValueKindFromTransformsFn &bindingValueKind;
  const ValueKindFromTypeNameFn &valueKindFromTypeName;
  const ResolveStructTypeNameFn &resolveStructTypeName;
  const ExprLocalInfoVisitorFn &applyStructArrayInfo;
  const ExprLocalInfoVisitorFn &applyStructValueInfo;
  const ResolveStructSlotLayoutFn &resolveStructSlotLayout;
  const ResolveStructFieldSlotFn &resolveStructFieldSlot;
  const ResolveUninitializedFieldTypeInfoFn &resolveUninitializedTypeInfo;
  const ResolveUninitializedStorageAccessFromFieldIndexFn &resolveUninitializedStorage;
  const InferStructExprWithLocalsFn &inferStructExprPath;
  const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo;
  const ExprLocalsValueKindFn &inferExprKind;
  const ExprLocalsValueKindFn &inferArrayElementKind;
  const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      &resolveMethodCallDefinition;
  const ExprStringFn &resolveExprPath;
  const ExprLocalsPredicateFn &isEntryArgsName;
  const ExprLocalsPredicateFn &isArrayCountCall;
  const ExprLocalsPredicateFn &isStringCountCall;
  const ExprLocalsPredicateFn &isVectorCapacityCall;
  const InternStringLiteralFn &internString;
  const ActionFn &emitArrayIndexOutOfBounds;
  const ActionFn &emitVectorCapacityExceeded;
  const ActionFn &emitVectorPopOnEmpty;
  const ActionFn &emitVectorIndexOutOfBounds;
  const ActionFn &emitVectorReserveNegative;
  const ActionFn &emitVectorReserveExceeded;
  const ActionFn &emitLoopCountNegative;

  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const LowerReturnEmitInlineDefinitionCallFn &emitInlineDefinitionCall;
  const Int32ProviderFn &allocTempLocal;
  const LowerReturnEmitStructCopyFn &emitStructCopyFromPtrs;
  const LowerReturnEmitStructCopyFn &emitStructCopySlots;
  const LowerReturnEmitFileScopeCleanupFn &emitFileScopeCleanup;
  const ActionFn &emitFileScopeCleanupAll;
  const ActionFn &pushFileScope;
  const ActionFn &popFileScope;
  const LowerReturnEmitEmitBlockFn &emitBlock;
  const EmitPrintArgForStatementFn &emitPrintArg;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const ExprLocalsPredicateFn &isTemporaryStructCopySource;

  const ReturnedArrayHoistInput &returnedArrayHoistInput;
  const ScopeCleanupServices &scopeCleanupServices;
  const std::function<bool(const HirExprView &, const LocalMap &)>
      &isPlaceInStatementVectorTemporary;
  const std::function<std::string(const HirExprView &, const LocalMap &)>
      &discardedTemporaryStructPath;
  const std::function<std::string(const HirExprView &, const LocalMap &)>
      &discardedTemporarySumPath;
  const std::function<bool(const LowerSetupStageState::DropEntry &)> &emitBuiltinVectorDrop;
  const std::function<bool(
      const HirExprView &, const LocalMap &, int32_t, int32_t, const std::string &)>
      &emitBuiltinVectorSlotInit;
  const std::function<bool(
      int32_t, int32_t, const std::string &, const std::string &, const LocalMap &)>
      &emitPushedVectorCopy;
  const std::function<bool(const std::string &, const std::string &, std::string &)>
      &resolveDroppedVectorElementStructPath;
  const std::function<bool(int32_t, const std::string &, const LocalMap &)>
      &emitStructDestroyFromPtr;

  // The services of the statement families, built from the members above.
  BindingLocalInfoServices bindingLocalInfoServices;
  TaskSpawnBindingServices taskSpawnBindingServices;
  ReturnPrepServices returnPrepServices;
  LoopStatementServices loopStatementServices;
  ExprStatementServices exprStatementServices;
};

} // namespace primec::ir_lowerer
