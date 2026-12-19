#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "core/IrLowererRecursionAnalysis.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What lowering a `Task<T>` binding needs from the statement lowerer. Built once per lowering; `emitStatement` is a
// reference because the statement lowerer assigns it after the services exist.
struct TaskSpawnBindingServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  SumHelpersContext &sumHelpers;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const ResolveMethodCallDefinitionFn &resolveMethodCallDefinition;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const Int32ProviderFn &allocTempLocal;
  const ExprLocalsPredicateFn &isTemporaryStructCopySource;
  const ResolveStructSlotLayoutFn &resolveStructSlotLayout;
};

// A binding `Task<T> name{spawn(call)}` starts `call` as a task. When the runtime schedules tasks and the call has
// the shape of one, the arguments are evaluated here and the binding holds the task handle (scalars cross on the
// stack, structs and vectors in a heap block); otherwise the call runs inline. Returns no value when `stmt` is not
// a task binding, true when it lowered the binding and false when lowering failed (`error` set).
std::optional<bool> tryLowerTaskSpawnBinding(const HirExprView &stmt,
                                             const HirExprView &bindingTypeExpr,
                                             const HirExprView &init,
                                             LocalMap &localsIn,
                                             const TaskSpawnBindingServices &services);

} // namespace primec::ir_lowerer
