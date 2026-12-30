#pragma once

#include "flow/IrLowererSharedReturnExits.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ir/Ir.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

struct StructSlotLayoutInfo;

enum class BufferStoreStatementEmitResult {
  NotMatched,
  Emitted,
  Error,
};
enum class AtomicAddStatementEmitResult {
  NotMatched,
  Emitted,
  Error,
};
enum class DispatchStatementEmitResult {
  NotMatched,
  Emitted,
  Error,
};
enum class DirectCallStatementEmitResult {
  NotMatched,
  Emitted,
  Error,
};
enum class AssignOrExprStatementEmitResult {
  Emitted,
  Error,
};
enum class EntryCallableExecutionResult {
  Emitted,
  Error,
};

BufferStoreStatementEmitResult
tryEmitBufferStoreStatement(const HirExprView &stmt,
                            const LocalMap &localsIn,
                            const ExprLocalsValueKindFn &inferExprKind,
                            const ExprLocalsPredicateFn &emitExpr,
                            const Int32ProviderFn &allocTempLocal,
                            std::vector<IrInstruction> &instructions,
                            std::string &error);
AtomicAddStatementEmitResult tryEmitAtomicAddStatement(const HirExprView &stmt,
                                                       const LocalMap &localsIn,
                                                       const ExprLocalsValueKindFn &inferExprKind,
                                                       const ExprLocalsPredicateFn &emitExpr,
                                                       const Int32ProviderFn &allocTempLocal,
                                                       std::vector<IrInstruction> &instructions,
                                                       std::string &error);
AtomicAddStatementEmitResult
tryEmitAccelIntersectTrianglesStatement(const HirExprView &stmt,
                                        const LocalMap &localsIn,
                                        const ExprLocalsValueKindFn &inferExprKind,
                                        const ExprLocalsPredicateFn &emitExpr,
                                        std::vector<IrInstruction> &instructions,
                                        std::string &error);
DispatchStatementEmitResult tryEmitDispatchStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const ExprStringFn &resolveExprPath,
    const std::function<HirDefinitionPtr(const std::string &)> &findDefinitionByPath,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprLocalsPredicateFn &emitExpr,
    const Int32ProviderFn &allocTempLocal,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::vector<IrInstruction> &instructions,
    std::string &error);
DirectCallStatementEmitResult tryEmitDirectCallStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isArrayCountCall,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsPredicateFn &isVectorCapacityCall,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    const ActionFn &emitArrayIndexOutOfBounds,
    std::vector<IrInstruction> &instructions,
    std::string &error);
DirectCallStatementEmitResult tryEmitDirectCallStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isArrayCountCall,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsPredicateFn &isVectorCapacityCall,
    const ExprLocalsPredicateFn &emitExpr,
    const std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<
        bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::vector<IrInstruction> &instructions,
    std::string &error);
AssignOrExprStatementEmitResult
emitAssignOrExprStatementWithPop(const HirExprView &stmt,
                                 const LocalMap &localsIn,
                                 const ExprLocalsPredicateFn &emitExpr,
                                 std::vector<IrInstruction> &instructions);
bool buildCallableDefinitionCallContext(
    const HirDefinitionView &def,
    const std::unordered_set<std::string> &structNames,
    int32_t &nextLocal,
    LocalMap &definitionLocals,
    HirBuiltExpr &callExpr,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveStructSlotLayout,
    const std::function<bool(const HirExprView &, const LocalMap &, LocalInfo &, std::string &)>
        &inferParameterLocalInfo,
    std::string &error);
EntryCallableExecutionResult
emitEntryCallableExecutionWithCleanup(const HirDefinitionView &entryDef,
                                      bool definitionReturnsVoid,
                                      bool &sawReturn,
                                      std::optional<OnErrorHandler> &currentOnError,
                                      const std::optional<OnErrorHandler> &entryOnError,
                                      std::optional<ResultReturnInfo> &currentReturnResult,
                                      const std::optional<ResultReturnInfo> &entryResult,
                                      const ExprPredicateFn &emitStatement,
                                      const ActionFn &pushFileScope,
                                      const ActionFn &emitCurrentFileScopeCleanup,
                                      const ActionFn &popFileScope,
                                      std::vector<IrInstruction> &instructions,
                                      std::string &error,
                                      const SharedReturnExitHooks &sharedReturnExits = {});
// Makes the entry function 0 of the module's function table.
void finalizeEntryFunctionTable(IrFunction &entryFunction,
                                std::vector<IrFunction> &outFunctions,
                                int32_t &entryIndex);

} // namespace primec::ir_lowerer
