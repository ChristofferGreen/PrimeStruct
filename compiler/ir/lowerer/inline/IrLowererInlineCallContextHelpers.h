#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirDefinitionView.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "flow/IrLowererFlowHelpers.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

struct InlineDefinitionCallContextSetup {
  ReturnInfo returnInfo;
  bool structDefinition = false;
  bool insertedInlineStackEntry = false;
  std::optional<OnErrorHandler> scopedOnError;
  std::optional<ResultReturnInfo> scopedResult;
};

bool prepareInlineDefinitionCallContext(
    const HirDefinitionView &callee,
    bool requireValue,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<bool(const HirDefinitionView &)> &isStructDefinition,
    std::unordered_set<std::string> &inlineStack,
    const OnErrorByDefinition &onErrorByDef,
    InlineDefinitionCallContextSetup &out,
    std::string &error);
bool prepareInlineDefinitionCallContext(
    const HirDefinitionView &callee,
    bool requireValue,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<bool(const HirDefinitionView &)> &isStructDefinition,
    std::unordered_set<std::string> &inlineStack,
    const std::unordered_map<std::string, std::optional<OnErrorHandler>> &onErrorByDef,
    InlineDefinitionCallContextSetup &out,
    std::string &error);

} // namespace primec::ir_lowerer
