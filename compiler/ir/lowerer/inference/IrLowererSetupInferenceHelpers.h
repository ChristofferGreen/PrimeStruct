#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/support/CallbackTypes.h"

namespace primec {
}

namespace primec::ir_lowerer {

using GetSetupInferenceBuiltinOperatorNameFn =
    std::function<bool(const HirExprView &, std::string &)>;
using ResolveSetupInferenceDefinitionCallFn = std::function<HirDefinitionPtr(const HirExprView &)>;
using ResolveSetupInferenceArrayElementKindByPathFn =
    std::function<bool(const std::string &, LocalInfo::ValueKind &)>;
using ResolveSetupInferenceArrayReturnKindFn =
    std::function<bool(const HirExprView &, const LocalMap &, LocalInfo::ValueKind &)>;
using ResolveSetupInferenceCallReturnKindFn =
    std::function<bool(const HirExprView &, const LocalMap &, LocalInfo::ValueKind &, bool &)>;
using ResolveSetupInferenceCallCollectionAccessValueKindFn =
    std::function<bool(const HirExprView &, const LocalMap &, LocalInfo::ValueKind &)>;
using SetupInferenceBindingKindFn = std::function<LocalInfo::Kind(const HirExprView &)>;
using SetupInferenceBindingValueKindFn =
    std::function<LocalInfo::ValueKind(const HirExprView &, LocalInfo::Kind)>;
using InferSetupInferenceStructExprPathFn =
    std::function<std::string(const HirExprView &, const LocalMap &)>;
using SetupInferenceCombineNumericKindsFn =
    std::function<LocalInfo::ValueKind(LocalInfo::ValueKind, LocalInfo::ValueKind)>;
using LowerSetupInferenceMatchToIfFn =
    std::function<bool(const HirExprView &, Expr &, std::string &)>;
using InferSetupInferenceBodyValueKindFn =
    std::function<LocalInfo::ValueKind(const HirExprViewRange &, const LocalMap &)>;
using IsSetupInferenceKnownDefinitionPathFn = std::function<bool(const std::string &)>;

enum class CallExpressionReturnKindResolution {
  NotResolved,
  Resolved,
  MatchedButUnsupported,
};
enum class ArrayKeyValueAccessElementKindResolution {
  NotMatched,
  Resolved,
};
enum class MathBuiltinReturnKindResolution {
  NotMatched,
  Resolved,
};
enum class NonMathScalarCallReturnKindResolution {
  NotMatched,
  Resolved,
};
enum class ControlFlowCallReturnKindResolution {
  NotMatched,
  Resolved,
};
enum class PointerBuiltinCallReturnKindResolution {
  NotMatched,
  Resolved,
};
enum class ComparisonOperatorCallReturnKindResolution {
  NotMatched,
  Resolved,
};
enum class GpuBufferCallReturnKindResolution {
  NotMatched,
  Resolved,
};
enum class CountCapacityCallReturnKindResolution {
  NotMatched,
  Resolved,
};

LocalInfo::ValueKind
inferPointerTargetValueKind(const HirExprView &expr,
                            const LocalMap &localsIn,
                            const GetSetupInferenceBuiltinOperatorNameFn &getBuiltinOperatorName);
LocalInfo::ValueKind
inferBufferElementValueKind(const HirExprView &expr,
                            const LocalMap &localsIn,
                            const ExprLocalsValueKindFn &inferArrayElementKind);
LocalInfo::ValueKind inferArrayElementValueKind(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsValueKindFn &inferBufferElementKind,
    const ExprStringFn &resolveExprPath,
    const ResolveSetupInferenceArrayElementKindByPathFn &resolveStructArrayElementKindByPath,
    const ResolveSetupInferenceArrayReturnKindFn &resolveDirectCallArrayReturnKind,
    const ResolveSetupInferenceArrayReturnKindFn &resolveCountMethodArrayReturnKind,
    const ResolveSetupInferenceArrayReturnKindFn &resolveMethodCallArrayReturnKind);
CallExpressionReturnKindResolution resolveCallExpressionReturnKind(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ResolveSetupInferenceCallReturnKindFn &resolveDefinitionCallReturnKind,
    const ResolveSetupInferenceCallReturnKindFn &resolveCountMethodCallReturnKind,
    const ResolveSetupInferenceCallReturnKindFn &resolveMethodCallReturnKind,
    LocalInfo::ValueKind &kindOut);
ArrayKeyValueAccessElementKindResolution resolveArrayKeyValueAccessElementKind(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsPredicateFn &isEntryArgsName,
    LocalInfo::ValueKind &kindOut,
    const ResolveSetupInferenceCallCollectionAccessValueKindFn
        &resolveCallCollectionAccessValueKind =
            ResolveSetupInferenceCallCollectionAccessValueKindFn{},
    const ExprLocalsValueKindFn &inferExprKind = ExprLocalsValueKindFn{});
LocalInfo::ValueKind inferBodyValueKindWithLocalsScaffolding(
    const HirExprViewRange &bodyExpressions,
    const LocalMap &localsBase,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprPredicateFn &isBindingMutable,
    const SetupInferenceBindingKindFn &bindingKind,
    const SetupInferenceBindingValueKindFn &bindingValueKind,
    const ExprLocalInfoVisitorFn &applyStructArrayInfo,
    const ExprLocalInfoVisitorFn &applyStructValueInfo,
    const InferSetupInferenceStructExprPathFn &inferStructExprPath,
    const ResolveSetupInferenceDefinitionCallFn &resolveDefinitionCall = {});
LocalInfo::ValueKind inferBodyValueKindWithLocalsScaffolding(
    const HirExprViewRange &bodyExpressions,
    const LocalMap &localsBase,
    const ExprLocalsValueKindFn &inferExprKind,
    const ExprPredicateFn &isBindingMutable,
    const SetupInferenceBindingKindFn &bindingKind,
    const SetupInferenceBindingValueKindFn &bindingValueKind,
    const ExprLocalInfoVisitorFn &applyStructArrayInfo,
    const ExprLocalInfoVisitorFn &applyStructValueInfo,
    const InferSetupInferenceStructExprPathFn &inferStructExprPath,
    const ResolveSetupInferenceDefinitionCallFn &resolveDefinitionCall);
MathBuiltinReturnKindResolution
inferMathBuiltinReturnKind(const HirExprView &expr,
                           const LocalMap &localsIn,
                           bool hasMathImport,
                           const ExprLocalsValueKindFn &inferExprKind,
                           const SetupInferenceCombineNumericKindsFn &combineNumericKinds,
                           LocalInfo::ValueKind &kindOut);
NonMathScalarCallReturnKindResolution
inferNonMathScalarCallReturnKind(const HirExprView &expr,
                                 const LocalMap &localsIn,
                                 const ExprLocalsValueKindFn &inferExprKind,
                                 const ExprLocalsValueKindFn &inferPointerTargetKind,
                                 LocalInfo::ValueKind &kindOut);
ControlFlowCallReturnKindResolution
inferControlFlowCallReturnKind(const HirExprView &expr,
                               const LocalMap &localsIn,
                               const ExprStringFn &resolveExprPath,
                               const LowerSetupInferenceMatchToIfFn &lowerMatchToIf,
                               const ExprLocalsValueKindFn &inferExprKind,
                               const SetupInferenceCombineNumericKindsFn &combineNumericKinds,
                               const InferSetupInferenceBodyValueKindFn &inferBodyValueKind,
                               const IsSetupInferenceKnownDefinitionPathFn &isKnownDefinitionPath,
                               std::string &error,
                               LocalInfo::ValueKind &kindOut);
PointerBuiltinCallReturnKindResolution
inferPointerBuiltinCallReturnKind(const HirExprView &expr,
                                  const LocalMap &localsIn,
                                  const ExprLocalsValueKindFn &inferPointerTargetKind,
                                  LocalInfo::ValueKind &kindOut);
ComparisonOperatorCallReturnKindResolution inferComparisonOperatorCallReturnKind(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const ExprLocalsValueKindFn &inferExprKind,
    const SetupInferenceCombineNumericKindsFn &combineNumericKinds,
    LocalInfo::ValueKind &kindOut);
GpuBufferCallReturnKindResolution
inferGpuBufferCallReturnKind(const HirExprView &expr,
                             const LocalMap &localsIn,
                             const ExprLocalsValueKindFn &inferBufferElementKind,
                             LocalInfo::ValueKind &kindOut);
CountCapacityCallReturnKindResolution
inferCountCapacityCallReturnKind(const HirExprView &expr,
                                 const LocalMap &localsIn,
                                 const ExprLocalsPredicateFn &isArrayCountCall,
                                 const ExprLocalsPredicateFn &isStringCountCall,
                                 const ExprLocalsPredicateFn &isVectorCapacityCall,
                                 LocalInfo::ValueKind &kindOut);

} // namespace primec::ir_lowerer
