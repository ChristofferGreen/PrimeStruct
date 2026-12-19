#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "collections/IrLowererReturnedArrayHoist.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowering of a read of a temporary needs from the expression lowerer: the queries that tell a temporary
// from a place, and the emitters of the hidden binding and of the scope it lives in. Built once per lowering; the
// emitters are references because the expression lowerer assigns them after the services exist.
struct StatementTemporaryServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  const ReturnedArrayHoistInput &returnedArrayHoist;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const Int32ProviderFn &allocTempLocal;
  LowerReturnEmitInlineContext *const &activeInlineContext;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const ResolveMethodCallDefinitionFn &resolveMethodCallDefinition;
  const ExprLocalsValueKindFn &inferExprKind;
  const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath;
  // The struct path of the owning value a call produces when nobody binds it (empty for any other expression).
  std::function<std::string(const HirExprView &, const LocalMap &)> ownedTemporaryStructPath;
  const ExprLocalsPredicateFn &isTemporaryStructCopySource;
  const ActionFn &pushFileScope;
  const ActionFn &popFileScope;
  const LowerReturnEmitFileScopeCleanupFn &emitFileScopeCleanup;
};

// The hidden binding `__temporary_receiver_<tempLocal> = receiver`, at the receiver's source position and namespace.
Expr makeTemporaryReceiverBinding(const HirExprView &receiver, int32_t tempLocal);

// Makes `target` a reference to the hidden local `name` (a name expression in the namespace `namespacePrefix`).
void replaceWithHiddenLocalName(Expr &target,
                                const std::string &name,
                                const std::string &namespacePrefix);

// Lowers `hiddenBinding` into `readLocals` in the innermost file scope and hands the drops of the entries it added
// to the end of the statement (`LowerSetupStageState::statementTemporaryDrops`), so the hidden local lives to the end
// of the statement and is destroyed there. Returns false with the error set when the binding fails.
bool emitStatementLifetimeBinding(LowerSetupStageState &setupStage,
                                  const LowerReturnEmitStatementFn &emitStatement,
                                  const HirExprView &hiddenBinding,
                                  LocalMap &readLocals);

// Whether `candidate` (`at(vector, index)`) reads an element of a fresh builtin vector inside a statement: the vector
// becomes a hidden local that lives to the end of the statement, so the element is a place like any other.
bool readsStatementVectorTemporary(const StatementTemporaryServices &services,
                                   const HirExprView &candidate,
                                   const LocalMap &localsIn);

// Whether `place` (a chain of field and element reads) lies inside such a statement temporary: it is gone when the
// statement ends, so a binding cannot stay a view of it.
bool isPlaceInStatementVectorTemporary(const StatementTemporaryServices &services,
                                       const HirExprView &place,
                                       const LocalMap &localsIn);

// The rules that give a temporary a hidden local before `expr` is lowered, in order: a returned array argument is
// hoisted; a read of a fresh vector (`make_values().count()`) reads a hidden vector; a method call or element read
// on a call result that owns resources, and a method call on a field of one, bind the receiver to a hidden local that
// lives to the end of the statement. Returns the result of the rule that handled `expr` (false with the error set on
// failure), or nothing when no rule applies and lowering goes on.
std::optional<bool> tryEmitStatementTemporaryRead(const StatementTemporaryServices &services,
                                                  const HirExprView &expr,
                                                  const LocalMap &localsIn);

} // namespace primec::ir_lowerer
