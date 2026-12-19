#pragma once

#include "operators/IrLowererOperatorArcHyperbolicHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

OperatorArcHyperbolicEmitResult
emitExpOperatorExpr(const HirExprView &expr,
                    const LocalMap &localsIn,
                    bool hasMathImport,
                    const ExprLocalsPredicateFn &emitExpr,
                    const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                    const Int32ProviderFn &allocTempLocal,
                    std::vector<IrInstruction> &instructions,
                    std::string &error);

OperatorArcHyperbolicEmitResult
emitLogOperatorExpr(const HirExprView &expr,
                    const LocalMap &localsIn,
                    bool hasMathImport,
                    const ExprLocalsPredicateFn &emitExpr,
                    const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                    const Int32ProviderFn &allocTempLocal,
                    std::vector<IrInstruction> &instructions,
                    std::string &error);

OperatorArcHyperbolicEmitResult
emitHyperbolicOperatorExpr(const HirExprView &expr,
                           const LocalMap &localsIn,
                           bool hasMathImport,
                           const ExprLocalsPredicateFn &emitExpr,
                           const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                           const Int32ProviderFn &allocTempLocal,
                           std::vector<IrInstruction> &instructions,
                           std::string &error);

OperatorArcHyperbolicEmitResult
emitArcHyperbolicBuiltinExpr(const HirExprView &expr,
                             const LocalMap &localsIn,
                             bool hasMathImport,
                             const ExprLocalsPredicateFn &emitExpr,
                             const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                             const Int32ProviderFn &allocTempLocal,
                             std::vector<IrInstruction> &instructions,
                             std::string &error);

} // namespace primec::ir_lowerer
