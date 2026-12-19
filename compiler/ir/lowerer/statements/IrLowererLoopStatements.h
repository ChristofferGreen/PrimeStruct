#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// What the lowering of `loop`, `while`, `for` and `repeat` statements needs from the statement lowerer: the
// expression emitters, the file-scope stack for the cleanup of each iteration, and the binding queries for the
// binding a `for` condition may declare. Built once per lowering; `emitStatement` is a reference because the
// statement lowerer assigns it after the services exist.
struct LoopStatementServices {
  IrFunction &function;
  std::string &error;
  std::function<bool(const HirExprView &, const LocalMap &)> emitExpr;
  std::function<bool(const HirExprView &, const LocalMap &)> emitScopedValueExpr;
  std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> inferExprKind;
  std::function<int32_t()> allocTempLocal;
  std::function<void()> emitLoopCountNegative;
  std::function<void()> pushFileScope;
  std::function<void()> popFileScope;
  LowerReturnEmitFileScopeCleanupFn emitFileScopeCleanup;
  const std::vector<std::vector<int32_t>> &fileScopeStack;
  const LowerReturnEmitStatementFn &emitStatement;
  int32_t &nextLocal;
  const CallResolutionAdapters &callResolutionAdapters;
  LowerReturnEmitInlineContext *const &activeInlineContext;
  std::function<bool(const HirExprView &)> isBindingMutable;
  std::function<LocalInfo::Kind(const HirExprView &)> bindingKind;
  std::function<LocalInfo::ValueKind(const HirExprView &, LocalInfo::Kind)> bindingValueKind;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::function<void(const HirExprView &, LocalInfo &)> applyStructArrayInfo;
  std::function<void(const HirExprView &, LocalInfo &)> applyStructValueInfo;
};

// Each rule returns no value when the statement is not the loop it handles, true when it emitted the loop and false
// when emitting failed (`error` set).

// `loop(count) { body }`: runs the body `count` times, `count` an integer.
std::optional<bool> tryEmitLoopStatement(const HirExprView &stmt,
                                         const LocalMap &localsIn,
                                         const LoopStatementServices &services);

// `while(condition) { body }`: each iteration's body is its own scope.
std::optional<bool> tryEmitWhileStatement(const HirExprView &stmt,
                                          const LocalMap &localsIn,
                                          const LoopStatementServices &services);

// `for(init condition step) { body }`: the init (and a binding the condition declares) lives in a scope of the loop.
std::optional<bool> tryEmitForStatement(const HirExprView &stmt,
                                        const LocalMap &localsIn,
                                        const LoopStatementServices &services);

// `repeat(count) { body }`: like `loop`, and the count may be a bool.
std::optional<bool> tryEmitRepeatStatement(const HirExprView &stmt,
                                           const LocalMap &localsIn,
                                           const LoopStatementServices &services);

} // namespace primec::ir_lowerer
