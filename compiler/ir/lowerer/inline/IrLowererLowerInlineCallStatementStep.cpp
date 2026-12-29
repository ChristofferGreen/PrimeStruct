#include "core/IrLowererFunctionEmitter.h"
#include "inline/IrLowererLowerInlineCallStatementStep.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

bool runLowerInlineCallStatementStep(const LowerInlineCallStatementStepInput &input,
                                     const HirExprView &stmt,
                                     std::string &errorOut) {
  if (input.function == nullptr) {
    errorOut = "native backend missing inline-call statement step dependency: function";
    return false;
  }
  if (!input.emitStatement) {
    errorOut = "native backend missing inline-call statement step dependency: emitStatement";
    return false;
  }
  if (!input.appendInstructionSourceRange) {
    errorOut = "native backend missing inline-call statement step dependency: appendInstructionSourceRange";
    return false;
  }

  const size_t startInstructionIndex =
      IrLowererFunctionEmitter(input.function->instructions).currentPosition();
  if (!input.emitStatement(stmt)) {
    return false;
  }
  input.appendInstructionSourceRange(
      input.function->name,
      stmt,
      startInstructionIndex,
      IrLowererFunctionEmitter(input.function->instructions).currentPosition());
  return true;
}

} // namespace primec::ir_lowerer
