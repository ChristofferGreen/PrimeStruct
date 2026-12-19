#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the rules at the head of a call's lowering need: the definition tables, the call resolution, the sum helpers
// and the expression emitter. Built once per lowering; `emitExpr` is a reference because the expression lowerer
// assigns it after the services exist.
struct CallHeadServices {
  LowerSetupStageState &setupStage;
  const CallResolutionAdapters &callResolutionAdapters;
  std::string &error;
  const ExprLocalsPredicateFn &emitExpr;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  SumHelpersContext &sumHelpers;
  // Whether `candidate` reads an element of a fresh builtin vector that lives to the end of the statement.
  std::function<bool(const HirExprView &, const LocalMap &)> readsStatementVectorTemporary;
};

// The rules that apply before a call's own family is looked at, in order: `at(values = v, i)` with swapped named
// arguments, a count or field read of an element a wrapper returned as a struct (an error), `wait(task)` and the
// multi-wait of tasks without results, a `pick` over a sum, and a sum constructor. Returns the result of the rule
// that handled `expr` (false with the error set on failure), or nothing when no rule applies.
std::optional<bool> tryEmitCallHeadRule(const CallHeadServices &services,
                                        const HirExprView &expr,
                                        const LocalMap &localsIn);

// A key-value helper spelled with a path, namespace or template arguments that resolves to no definition
// (a map `count` spelled with its full path) is lowered as the builtin helper it names. Returns nothing when `expr` is not such
// a call.
std::optional<bool> tryEmitKeyValueHelperAlias(const CallHeadServices &services,
                                               const HirExprView &expr,
                                               const LocalMap &localsIn);

} // namespace primec::ir_lowerer
