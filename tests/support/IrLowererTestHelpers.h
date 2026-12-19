#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/CanonicalReceiverType.h"
#include "primec/support/CallbackTypes.h"
#include "tests/support/ir_lowerer/SemanticProductFacts.h"
#include "compiler/ir/lowerer/effects/IrLowererGpuEffects.h"
#include "compiler/ir/lowerer/effects/IrLowererNativeEffects.h"
#include "compiler/ir/lowerer/effects/IrLowererVmEffects.h"
#include "compiler/ir/lowerer/pipeline/IrLowererLowerEntrySetup.h"
#include "compiler/ir/lowerer/effects/IrLowererLowerEffects.h"

#include "compiler/ir/lowerer/core/IrLowererSharedTypes.h"
#include "compiler/ir/lowerer/inference/IrLowererSetupTypeHelpers.h"
#include "compiler/ir/lowerer/inference/IrLowererSetupTypeCollectionHelpers.h"
#include "compiler/ir/lowerer/calls/IrLowererCallHelpers.h"
#include "compiler/ir/lowerer/bindings/IrLowererBindingTransformHelpers.h"
#include "compiler/ir/lowerer/bindings/IrLowererBindingAdapters.h"
#include "compiler/ir/lowerer/collections/IrLowererCollectionTypeNames.h"
#include "tests/support/ir_lowerer/IrLowererSemanticProductCoverage.h"
#include "compiler/ir/lowerer/calls/IrLowererFileWriteHelpers.h"
#include "compiler/ir/lowerer/flow/IrLowererFlowHelpers.h"
#include "compiler/ir/lowerer/core/IrLowererHelpers.h"
#include "compiler/ir/lowerer/results/IrLowererResultHelpers.h"
#include "compiler/ir/lowerer/statements/IrLowererStatementBindingHelpers.h"
#include "compiler/ir/lowerer/access/IrLowererCountAccessHelpers.h"
#include "compiler/ir/lowerer/access/IrLowererIndexKindHelpers.h"
#include "compiler/ir/lowerer/flow/IrLowererOnErrorHelpers.h"
#include "compiler/ir/lowerer/inline/IrLowererInlineCallContextHelpers.h"
#include "compiler/ir/lowerer/structs/IrLowererStructFieldBindingHelpers.h"
#include "compiler/ir/lowerer/structs/IrLowererStructTypeHelpers.h"
#include "compiler/ir/lowerer/inline/IrLowererInlineParamHelpers.h"
#include "compiler/ir/lowerer/inline/IrLowererInlineStructArgHelpers.h"
#include "compiler/ir/lowerer/inline/IrLowererInlineStructFieldInfo.h"
#include "compiler/ir/lowerer/strings/IrLowererStringCallHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorArithmeticHelpers.h"
#include "compiler/ir/lowerer/statements/IrLowererStatementCallHelpers.h"
#include "compiler/ir/lowerer/inline/IrLowererLowerInlineCallActiveContextStep.h"
#include "compiler/ir/lowerer/pipeline/IrLowererLowerExprEmitSetup.h"
#include "compiler/ir/lowerer/inference/IrLowererReturnInferenceHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererSetupMathHelpers.h"
#include "compiler/ir/lowerer/inference/IrLowererSetupInferenceHelpers.h"
#include "compiler/ir/lowerer/inference/IrLowererLowerInferenceBaseKindHelpers.h"
#include "compiler/ir/lowerer/inline/IrLowererLowerInlineCallCleanupStep.h"
#include "compiler/ir/lowerer/inline/IrLowererLowerInlineCallContextSetupStep.h"
#include "compiler/ir/lowerer/inline/IrLowererLowerInlineCallGpuLocalsStep.h"
#include "compiler/ir/lowerer/inline/IrLowererLowerInlineCallReturnValueStep.h"
#include "compiler/ir/lowerer/pipeline/IrLowererLowerImportsStructsSetup.h"
#include "compiler/ir/lowerer/inline/IrLowererLowerInlineCallStatementStep.h"
#include "compiler/ir/lowerer/strings/IrLowererStringLiteralHelpers.h"
#include "compiler/ir/lowerer/core/IrLowererRuntimeErrorHelpers.h"
#include "compiler/ir/lowerer/bindings/IrLowererStorageResolution.h"
#include "compiler/ir/lowerer/bindings/IrLowererSetupLocalsHelpers.h"
#include "compiler/ir/lowerer/pipeline/IrLowererLowerLocalsSetup.h"
#include "compiler/ir/lowerer/pipeline/IrLowererLowerReturnCallsSetup.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorArcHyperbolicHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorClampMinMaxTrigHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorComparisonHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorPowAbsSignHelpers.h"
#include "compiler/ir/lowerer/operators/IrLowererOperatorSaturateRoundingRootsHelpers.h"
#include "compiler/ir/lowerer/structs/IrLowererStructLayoutHelpers.h"
#include "compiler/ir/lowerer/structs/IrLowererStructReturnPathHelpers.h"
#include "compiler/ir/lowerer/core/IrLowererTemplateTypeParseHelpers.h"

// Convenience overloads that only the lowerer tests use: they forward to the real entry points
// with a null SemanticProgram (and no optional callbacks). They used to live in the hand-kept
// header mirrors.
namespace primec::ir_lowerer {

inline UninitializedStorageInitDropEmitResult tryEmitUninitializedStorageInitDropStatement(
    const Expr &stmt,
    LocalMap &localsIn,
    std::vector<IrInstruction> &instructions,
    const ResolveUninitializedStorageForStatementFn &resolveUninitializedStorage,
    const ExprLocalsPredicateFn &emitExpr,
    const ResolveStructSlotLayoutForStatementFn &resolveStructSlotLayout,
    const std::function<int32_t()> &allocTempLocal,
    const EmitStructCopyFromPtrsForStatementFn &emitStructCopyFromPtrs,
    std::string &error,
    const EmitUninitializedStorageDropFromPtrForStatementFn &emitDropFromPtr = {}) {
  return tryEmitUninitializedStorageInitDropStatement(stmt,
                                                     localsIn,
                                                     instructions,
                                                     resolveUninitializedStorage,
                                                     emitExpr,
                                                     resolveStructSlotLayout,
                                                     allocTempLocal,
                                                     emitStructCopyFromPtrs,
                                                     ResolveDefinitionCallForStatementFn{},
                                                     error,
                                                     emitDropFromPtr);
}

inline DirectCallStatementEmitResult tryEmitDirectCallStatement(
    const HirExprView &stmt,
    const LocalMap &localsIn,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isArrayCountCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isStringCountCall,
    const std::function<bool(const HirExprView &, const LocalMap &)> &isVectorCapacityCall,
    const std::function<primec::ir_lowerer::HirDefinitionPtr(const HirExprView &, const LocalMap &)>
        &resolveMethodCallDefinition,
    const std::function<primec::ir_lowerer::HirDefinitionPtr(const HirExprView &)>
        &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<bool(
        const HirExprView &, const primec::ir_lowerer::HirDefinitionView &, const LocalMap &, bool)>
        &emitInlineDefinitionCall,
    std::vector<IrInstruction> &instructions,
    std::string &error) {
  return tryEmitDirectCallStatement(
      stmt,
      localsIn,
      isArrayCountCall,
      isStringCountCall,
      isVectorCapacityCall,
      [](const primec::ir_lowerer::HirExprView &, const LocalMap &) { return true; },
      resolveMethodCallDefinition,
      resolveDefinitionCall,
      getReturnInfo,
      emitInlineDefinitionCall,
      instructions,
      error);
}

inline bool computeStructLayoutUncached(
    const primec::ir_lowerer::HirDefinitionView &def,
    const std::vector<LayoutFieldBinding> &fieldBindings,
    const std::function<bool(const LayoutFieldBinding &, BindingTypeLayout &, std::string &)>
        &resolveFieldTypeLayout,
    IrStructLayout &layoutOut,
    std::string &errorOut) {
  return computeStructLayoutUncached(def, fieldBindings, resolveFieldTypeLayout, nullptr, layoutOut, errorOut);
}

inline bool appendProgramStructLayouts(
    const ::primec::Program &program,
    const std::function<bool(const primec::ir_lowerer::HirDefinitionView &, IrStructLayout &)>
        &computeStructLayout,
    std::vector<IrStructLayout> &layoutsOut,
    std::string &errorOut) {
  std::unordered_map<std::string, primec::ir_lowerer::HirDefinitionPtr> defMap;
  defMap.reserve(program.definitions.size());
  for (const auto &def : program.definitions) {
    defMap.emplace(def.fullPath, &def);
  }
  return appendProgramStructLayouts(program, defMap, computeStructLayout, layoutsOut, errorOut);
}

} // namespace primec::ir_lowerer
