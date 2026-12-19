#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "statements/IrLowererStatementCallHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerStatementsEntryExecutionStepInput {
  HirDefinitionPtr entryDef = nullptr;
  bool returnsVoid = false;
  bool *sawReturn = nullptr;

  const std::unordered_map<std::string, std::optional<OnErrorHandler>> *onErrorByDef = nullptr;
  std::optional<OnErrorHandler> *currentOnError = nullptr;
  std::optional<ResultReturnInfo> *currentReturnResult = nullptr;

  bool entryHasResultInfo = false;
  const ResultReturnInfo *entryResultInfo = nullptr;

  ExprPredicateFn emitEntryStatement;
  ActionFn pushFileScope;
  ActionFn emitCurrentFileScopeCleanup;
  ActionFn popFileScope;

  std::vector<IrInstruction> *instructions = nullptr;
  SharedReturnExitHooks sharedReturnExits;
};

bool runLowerStatementsEntryExecutionStep(const LowerStatementsEntryExecutionStepInput &input,
                                          std::string &errorOut);

} // namespace primec::ir_lowerer
