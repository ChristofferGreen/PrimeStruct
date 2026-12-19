#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "structs/IrLowererLowerSumHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"
#include "statements/IrLowererStatementBindingHelpers.h"

namespace primec::ir_lowerer {

// The queries and emitters the steps that prepare a `return` statement need, so they do not capture the statement
// lowerer.
struct ReturnPrepServices {
  SumHelpersContext &sumHelpers;
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  std::function<bool(int32_t, int32_t, int32_t)> emitStructCopySlots;
  std::function<bool(int32_t, int32_t, int32_t)> emitStructCopyFromPtrs;
  std::function<int32_t()> allocTempLocal;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  std::function<bool(const HirExprView &, const LocalMap &)> emitExpr;
  std::function<bool(const HirExprView &, const LocalMap &)> isTemporaryStructCopySource;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
};

// The statement and locals a `return` is emitted with when its value was replaced by a hidden local: the copy
// of a vector place, or the stabilized struct a real call returns.
struct ReturnRewrite {
  Expr stmt;
  LocalMap locals;
};

// A local whose value a `return` hands to the caller (returned itself, wrapped by Result.ok or a variant helper, or
// as an if branch's value) must not be destroyed by its scope: this clears its drop flag. Anything only read (a
// field, an operand, a borrowed argument) or copied stays owned here.
void releaseReturnedLocals(const HirExprView &returnedExpr,
                           LocalMap &locals,
                           std::vector<IrInstruction> &instructions,
                           SumHelpersContext &sumHelpers);

// `return(holder.values)` of a builtin vector that a place owns hands the caller a vector of its own: the elements are
// copied into a new buffer and the return reads a hidden local naming the copy, in `rewrite`. Sets `rewritten` when
// it did; a return of another shape is left alone. `definitionPath` is the definition the return belongs to.
bool rewriteReturnedVectorPlace(const HirExprView &stmt,
                                const LocalMap &locals,
                                const std::string &definitionPath,
                                LowerSetupStageState &setupStage,
                                const ReturnPrepServices &services,
                                ReturnRewrite &rewrite,
                                bool &rewritten,
                                std::string &error);

enum class SumReturnResult { NotThisKind, Emitted, Failed };

// The sum-storage returns of a function returning the stdlib Result sum: a value built by a Result constructor is
// constructed in place, and a hand-packed Result is decoded into sum storage. `returnSumDef` is the declared sum.
// `emitReturnSumStorage(ptrLocal, totalSlots)` emits the return of the storage.
SumReturnResult
tryEmitResultSumReturn(const HirExprView &returnValueExpr,
                       const LocalMap &locals,
                       HirDefinitionPtr returnSumDef,
                       bool returnsStdlibResultSum,
                       const std::function<bool(const HirExprView &)> &returnValueIsPackedResult,
                       const std::function<bool(int32_t, int32_t)> &emitReturnSumStorage,
                       LowerSetupStageState &setupStage,
                       const ReturnPrepServices &services,
                       std::string &error);

// What `stabilizeAggregateReturn` reads of the function being lowered.
struct AggregateReturnInputs {
  const std::string &functionName;
  // The block a real call returns its result in (negative when this is no real call).
  int32_t realCallStructReturnLocal;
  bool inInlinedCall;
  bool declaredReturnIsPointerLikeHandle;
  int32_t packedResultBlockSlots;
  // The struct path the definition declares as its return, empty when it has none.
  std::function<std::string()> declaredStructReturnPath;
};

// A `return` of a struct value: the value is copied into a block that outlives the frame (the caller's result block
// of a real call, or slots of this frame) and the return reads a hidden local holding the block's address. A real call
// returning a builtin vector copies its record instead. `emittedStmt` and `emittedLocals` name what to emit and are
// pointed at `rewrite` when it replaced them.
bool stabilizeAggregateReturn(const LocalMap &localsIn,
                              const AggregateReturnInputs &inputs,
                              LowerSetupStageState &setupStage,
                              const ReturnPrepServices &services,
                              ReturnRewrite &rewrite,
                              HirExprPtr &emittedStmt,
                              const LocalMap *&emittedLocals,
                              std::string &error);

// A return from a block nested in an inlined callee jumps to the call's exit, which only cleans the callee body's
// scope: removes the jump just emitted, cleans the scopes in between and emits the jump again. `cleanupScope` runs
// the cleanup of one scope.
void cleanNestedScopesBeforeInlineReturn(
    LowerSetupStageState &setupStage,
    size_t bodyScopeDepth,
    std::vector<size_t> &returnJumps,
    const std::function<void(const std::vector<int32_t> &)> &cleanupScope);

} // namespace primec::ir_lowerer
