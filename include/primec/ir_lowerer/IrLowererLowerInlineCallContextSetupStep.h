#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "primec/ir_lowerer/IrLowererReturnedArray.h"
#include "primec/ir_lowerer/IrLowererStatementCallHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerInlineCallContextSetupStepInput {
  IrFunction *function = nullptr;
  const ReturnInfo *returnInfo = nullptr;
  Int32ProviderFn allocTempLocal;
  // The definition can return an array that owns a heap buffer (`returnsOwnableArray`).
  bool allocateOwnedResultFlag = false;
};

struct LowerInlineCallContextSetupStepOutput {
  bool returnsVoid = false;
  bool returnsArray = false;
  LocalInfo::ValueKind returnKind = LocalInfo::ValueKind::Unknown;
  int32_t returnLocal = -1;
  int32_t ownedResultFlagLocal = -1;
};

bool runLowerInlineCallContextSetupStep(const LowerInlineCallContextSetupStepInput &input,
                                        LowerInlineCallContextSetupStepOutput &output,
                                        std::string &errorOut);

} // namespace primec::ir_lowerer
