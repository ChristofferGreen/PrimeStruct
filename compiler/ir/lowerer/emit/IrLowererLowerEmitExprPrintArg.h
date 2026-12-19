#pragma once

#include <string>
#include "core/IrLowererHirExprView.h"

#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

bool emitPrintArgImpl(LowerSetupStageState &setupStage,
                      LowerReturnEmitStageState &stateOut,
                      const CallResolutionAdapters &callResolutionAdapters,
                      const HirExprView &arg,
                      const LocalMap &localsIn,
                      const PrintBuiltin &builtin,
                      std::string &error);

} // namespace primec::ir_lowerer
