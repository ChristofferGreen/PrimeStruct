#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What lowering one `try` expression reads and writes: the stage state, with the names the stage uses for it.
struct TryContext {
  TryContext(LowerSetupStageState &setupStageIn,
             LowerReturnEmitStageState &stateOutIn,
             const CallResolutionAdapters &callResolutionAdaptersIn,
             SumHelpersContext &sumHelpersIn,
             const HirExprView &exprIn,
             const LocalMap &localsInIn,
             std::string &errorIn);

  using InlineContext = LowerReturnEmitInlineContext;

  LowerSetupStageState &setupStage;
  LowerReturnEmitStageState &stateOut;
  const CallResolutionAdapters &callResolutionAdapters;
  SumHelpersContext &sumHelpers;
  const HirExprView expr;
  const LocalMap &localsIn;
  std::string &error;

  decltype(LowerSetupStageState::function) &function;
  decltype(LowerSetupStageState::nextLocal) &nextLocal;
  decltype(LowerSetupStageState::structFieldInfoByName) &structFieldInfoByName;
  decltype(LowerSetupStageState::defMap) &defMap;
  int32_t &onErrorTempCounter;
  decltype(LowerSetupStageState::currentOnError) &currentOnError;
  decltype(LowerSetupStageState::currentReturnResult) &currentReturnResult;
  decltype(LowerReturnEmitStageState::activeInlineContext) &activeInlineContext;
  decltype(LowerReturnEmitStageState::emitInlineDefinitionCall) &emitInlineDefinitionCall;
  decltype(LowerReturnEmitStageState::emitFileScopeCleanupAll) &emitFileScopeCleanupAll;
  decltype(LowerSetupStageState::fileScopeStack) &fileScopeStack;
  decltype(LowerReturnEmitStageState::emitFileScopeCleanup) &emitFileScopeCleanup;
  decltype(LowerSetupStageState::setupLocalsOrchestration) &setupLocalsOrchestration;
  const bool &returnsVoid;
  decltype(LowerSetupStageState::inferenceSetupBootstrap.getReturnInfo) &getReturnInfo;
  decltype(LowerSetupStageState::inferenceSetupBootstrap
               .resolveMethodCallDefinition) &resolveMethodCallDefinition;
  decltype(LowerSetupStageState::inferenceSetupBootstrap.inferExprKind) &inferExprKind;
  const decltype(SetupLocalsOrchestration::structSlotResolutionAdapters
                     .resolveStructSlotLayout) &resolveStructSlotLayout;
  const decltype(SetupLocalsOrchestration::uninitializedResolutionAdapters
                     .inferStructExprPath) &inferStructExprPath;
  decltype(LowerReturnEmitStageState::emitExpr) &emitExpr;
  decltype(LowerReturnEmitStageState::allocTempLocal) &allocTempLocal;
  decltype(LowerReturnEmitStageState::resolveDefinitionCall) &resolveDefinitionCall;
  decltype(LowerReturnEmitStageState::emitStructCopyFromPtrs) &emitStructCopyFromPtrs;
  const decltype(SetupLocalsOrchestration::setupTypeAndStructTypeAdapters
                     .structTypeResolutionAdapters.resolveStructTypeName) &resolveStructTypeName;

  // A `?` leaves an inlined callee through the call's exit, which cleans only the callee body's own scope:
  // destroy the locals of the blocks nested in that body first, innermost first.
  void emitNestedScopeCleanupForInlineExit(const InlineContext &context) const;
};

} // namespace primec::ir_lowerer
