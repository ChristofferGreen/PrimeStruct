#pragma once

#include <cstddef>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <cstdint>
#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {



struct CountAccessClassifiers {
  ExprLocalsPredicateFn isEntryArgsName{};
  ExprLocalsPredicateFn isArrayCountCall{};
  ExprLocalsPredicateFn isVectorCapacityCall{};
  ExprLocalsPredicateFn isStringCountCall{};
};

struct EntryCountAccessSetup {
  bool hasEntryArgs = false;
  std::string entryArgsName{};
  CountAccessClassifiers classifiers{};
};
enum class StringCountCallEmitResult {
  NotHandled,
  Emitted,
  Error,
};
enum class CountAccessCallEmitResult {
  NotHandled,
  Emitted,
  Error,
};

bool resolveEntryArgsParameter(const HirDefinitionView &entryDef,
                               bool &hasEntryArgsOut,
                               std::string &entryArgsNameOut,
                               std::string &error);
bool buildEntryCountAccessSetup(const HirDefinitionView &entryDef,
                                EntryCountAccessSetup &out,
                                std::string &error);
CountAccessClassifiers makeCountAccessClassifiers(bool hasEntryArgs, const std::string &entryArgsName);
ExprLocalsPredicateFn makeIsEntryArgsName(bool hasEntryArgs, const std::string &entryArgsName);
ExprLocalsPredicateFn makeIsArrayCountCall(bool hasEntryArgs, const std::string &entryArgsName);
ExprLocalsPredicateFn makeIsVectorCapacityCall();
ExprLocalsPredicateFn makeIsStringCountCall();
bool isEntryArgsName(const HirExprView &expr,
                     const LocalMap &localsIn,
                     bool hasEntryArgs,
                     const std::string &entryArgsName);
bool isArrayCountCall(const HirExprView &expr,
                      const LocalMap &localsIn,
                      bool hasEntryArgs,
                      const std::string &entryArgsName);
// Takes a caller-owned, pre-built semantic index instead of rebuilding one
// on every call - prefer this overload whenever a product index is
// already available in scope (e.g. callResolutionAdapters.semanticProductTargets.semanticIndex).
bool isVectorCapacityCall(const HirExprView &expr, const LocalMap &localsIn);
bool isStringCountCall(const HirExprView &expr, const LocalMap &localsIn);
// Takes a caller-owned, pre-built semantic index instead of rebuilding one
// on every call - see isArrayCountCall's equivalent overload above.
StringCountCallEmitResult tryEmitStringCountCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const std::function<void(int32_t)> &emitPushI32,
    std::string &error);
CountAccessCallEmitResult tryEmitCountAccessCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isArrayCountCall,
    const ExprLocalsPredicateFn &isVectorCapacityCall,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const ExprLocalsPredicateFn &isDynamicCollectionCountTarget,
    const ExprLocalsPredicateFn &isDynamicVectorCountTarget,
    const ExprLocalsPredicateFn &isDynamicVectorCapacityTarget,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
CountAccessCallEmitResult tryEmitCountAccessCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isArrayCountCall,
    const ExprLocalsPredicateFn &isVectorCapacityCall,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitInstructionFn &emitInstruction,
    std::string &error);
CountAccessCallEmitResult tryEmitCountAccessCall(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isArrayCountCall,
    const ExprLocalsPredicateFn &isVectorCapacityCall,
    const ExprLocalsPredicateFn &isStringCountCall,
    const ExprLocalsPredicateFn &isEntryArgsName,
    const ExprLocalsValueKindFn &inferExprKind,
    const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
        &resolveStringTableTarget,
    const ExprLocalsPredicateFn &emitExpr,
    const EmitInstructionFn &emitInstruction,
    std::string &error);

} // namespace primec::ir_lowerer
