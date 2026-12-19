#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "flow/IrLowererFlowHelpers.h"

namespace primec::ir_lowerer {

using LowerExprEmitUnaryPassthroughCallFn = std::function<UnaryPassthroughCallResult(
    const HirExprView &, const LocalMap &, const ExprLocalsPredicateFn &, std::string &)>;
using LowerExprEmitMovePassthroughCallFn = LowerExprEmitUnaryPassthroughCallFn;
using LowerExprEmitUploadPassthroughCallFn = LowerExprEmitUnaryPassthroughCallFn;
using LowerExprEmitReadbackPassthroughCallFn = LowerExprEmitUnaryPassthroughCallFn;

struct LowerExprEmitSetupInput {};

bool runLowerExprEmitSetup(const LowerExprEmitSetupInput &input,
                           LowerExprEmitMovePassthroughCallFn &emitMovePassthroughCallOut,
                           LowerExprEmitUploadPassthroughCallFn &emitUploadPassthroughCallOut,
                           LowerExprEmitReadbackPassthroughCallFn &emitReadbackPassthroughCallOut,
                           std::string &errorOut);
UnaryPassthroughCallResult runLowerExprEmitMovePassthroughStep(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const LowerExprEmitMovePassthroughCallFn &emitMovePassthroughCall,
    const ExprLocalsPredicateFn &emitExpr,
    std::string &errorOut);
UnaryPassthroughCallResult runLowerExprEmitUploadReadbackPassthroughStep(
    const HirExprView &expr,
    const LocalMap &localsIn,
    const LowerExprEmitUploadPassthroughCallFn &emitUploadPassthroughCall,
    const LowerExprEmitReadbackPassthroughCallFn &emitReadbackPassthroughCall,
    const ExprLocalsPredicateFn &emitExpr,
    std::string &errorOut);

} // namespace primec::ir_lowerer
