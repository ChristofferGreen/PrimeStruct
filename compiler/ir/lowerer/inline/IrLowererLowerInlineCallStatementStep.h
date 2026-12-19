#pragma once

#include <cstddef>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>

#include "statements/IrLowererStatementCallHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerInlineCallStatementStepInput {
  IrFunction *function = nullptr;
  ExprPredicateFn emitStatement;
  std::function<void(const std::string &, const HirExprView &, size_t, size_t)>
      appendInstructionSourceRange;
};

bool runLowerInlineCallStatementStep(const LowerInlineCallStatementStepInput &input,
                                     const HirExprView &stmt,
                                     std::string &errorOut);

} // namespace primec::ir_lowerer
