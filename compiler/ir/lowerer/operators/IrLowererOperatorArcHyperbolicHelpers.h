#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

enum class OperatorArcHyperbolicEmitResult { Handled, NotHandled, Error };

using InferArcHyperbolicExprKindWithLocalsFn =
    ExprLocalsValueKindFn;

OperatorArcHyperbolicEmitResult
emitArcHyperbolicOperatorExpr(const HirExprView &expr,
                              const LocalMap &localsIn,
                              bool hasMathImport,
                              const ExprLocalsPredicateFn &emitExpr,
                              const InferArcHyperbolicExprKindWithLocalsFn &inferExprKind,
                              const Int32ProviderFn &allocTempLocal,
                              std::vector<IrInstruction> &instructions,
                              std::string &error);

} // namespace primec::ir_lowerer
