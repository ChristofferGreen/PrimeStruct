#pragma once

#include "statements/IrLowererReturnShapes.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/Diagnostics.h"

namespace primec::ir_lowerer {

bool emitInlineDefinitionCallImpl(LowerSetupStageState &setupStage,
                                  LowerReturnEmitStageState &stateOut,
                                  const CallResolutionAdapters &callResolutionAdapters,
                                  DiagnosticSinkReport *diagnosticInfo,
                                  OnErrorByDefinition *onErrorByDefPtr,
                                  const HirExprView &callExpr,
                                  const HirDefinitionView &callee,
                                  const LocalMap &callerLocals,
                                  bool requireValue,
                                  std::string &error);

} // namespace primec::ir_lowerer
