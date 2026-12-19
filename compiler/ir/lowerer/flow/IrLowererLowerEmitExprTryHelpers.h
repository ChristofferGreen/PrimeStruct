#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

std::optional<bool> tryLowerEmitExprTryHelper(LowerSetupStageState &setupStage,
                                              LowerReturnEmitStageState &stateOut,
                                              const CallResolutionAdapters &callResolutionAdapters,
                                              SumHelpersContext &sumHelpers,
                                              const HirExprView &expr,
                                              const LocalMap &localsIn,
                                              std::string &error);

} // namespace primec::ir_lowerer
