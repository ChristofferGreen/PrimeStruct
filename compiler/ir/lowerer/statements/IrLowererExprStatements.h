#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>

#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "collections/IrLowererReturnedArrayHoist.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowering of an expression statement that is a block or a call needs: the function being built, the
// call and struct queries, the emitters and the file scope stack. Built once per lowering; the emitters are
// references because the statement lowerer assigns them after the services exist.
struct ExprStatementServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  SumHelpersContext &sumHelpers;
  const ReturnedArrayHoistInput &returnedArrayHoistInput;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const Int32ProviderFn &allocTempLocal;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const LowerReturnEmitInlineDefinitionCallFn &emitInlineDefinitionCall;
  const ActionFn &pushFileScope;
  const ActionFn &popFileScope;
  const LowerReturnEmitFileScopeCleanupFn &emitFileScopeCleanup;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<std::string(const HirExprView &)> resolveExprPath;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
  ExprLocalsPredicateFn isArrayCountCall;
  ExprLocalsPredicateFn isStringCountCall;
  ExprLocalsPredicateFn isVectorCapacityCall;
  std::function<std::string(const HirExprView &, const LocalMap &)> discardedTemporaryStructPath;
  std::function<std::string(const HirExprView &, const LocalMap &)> discardedTemporarySumPath;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  std::function<bool(const LowerSetupStageState::DropEntry &)> emitBuiltinVectorDrop;
};

// An expression statement, tried by rule in order: a block `{ ... }` (with its own `on_error`), a call that carries
// a body, a call to a vector backing member, and a call whose result nobody binds (a returned array, an owning
// struct, a sum, or a fresh builtin vector) which is destroyed at the end of its statement. Returns nothing when
// `stmt` is none of them, true when emitted, and false with the error set on failure.
std::optional<bool> tryEmitExprStatement(const ExprStatementServices &services,
                                         const HirExprView &stmt,
                                         LocalMap &localsIn);

} // namespace primec::ir_lowerer
