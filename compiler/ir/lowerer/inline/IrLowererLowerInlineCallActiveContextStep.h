#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>

#include "statements/IrLowererStatementCallHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerInlineCallActiveContextStepInput {
  HirDefinitionPtr callee = nullptr;
  bool structDefinition = false;
  bool definitionReturnsVoid = false;
  ActionFn activateInlineContext;
  ActionFn restoreInlineContext;
  ExprPredicateFn emitInlineStatement;
  std::function<bool()> runInlineCleanup;
};

bool runLowerInlineCallActiveContextStep(const LowerInlineCallActiveContextStepInput &input,
                                         std::string &errorOut);

} // namespace primec::ir_lowerer
