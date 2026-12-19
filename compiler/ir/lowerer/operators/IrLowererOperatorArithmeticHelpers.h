#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {


enum class OperatorArithmeticEmitResult { Handled, NotHandled, Error };

using InferStructExprPathWithLocalsFn =
    std::function<std::string(const HirExprView &, const LocalMap &)>;
using CombineNumericKindsFn = std::function<LocalInfo::ValueKind(LocalInfo::ValueKind, LocalInfo::ValueKind)>;

OperatorArithmeticEmitResult
emitArithmeticOperatorExpr(const HirExprView &expr,
                           const LocalMap &localsIn,
                           const ExprLocalsPredicateFn &emitExpr,
                           const ExprLocalsValueKindFn &inferExprKind,
                           const InferStructExprPathWithLocalsFn &inferStructExprPath,
                           const CombineNumericKindsFn &combineNumericKinds,
                           const EmitInstructionFn &emitInstruction,
                           std::string &error);

} // namespace primec::ir_lowerer
