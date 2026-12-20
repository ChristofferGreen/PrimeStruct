#pragma once

#include <functional>
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "primec/ast/Ast.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using OnErrorByDefinition = std::unordered_map<std::string, std::optional<OnErrorHandler>>;
struct EntryCallOnErrorSetup {
  CallResolutionAdapters callResolutionAdapters{};
  bool hasTailExecution = false;
  OnErrorByDefinition onErrorByDefinition{};
};
struct EntryCountCallOnErrorSetup {
  EntryCountAccessSetup countAccessSetup{};
  EntryCallOnErrorSetup callOnErrorSetup{};
};

bool parseTransformArgumentExpr(const std::string &text,
                                const std::string &namespacePrefix,
                                Expr &out,
                                std::string &error);

bool parseOnErrorTransform(const HirExprTransforms &transforms,
                           const std::string &namespacePrefix,
                           const std::string &context,
                           const ExprStringFn &resolveExprPath,
                           const DefinitionExistsFn &definitionExists,
                           std::optional<OnErrorHandler> &out,
                           std::string &error);

bool buildOnErrorByDefinition(const HirProgramView &program,
                              const ExprStringFn &resolveExprPath,
                              const DefinitionExistsFn &definitionExists,
                              OnErrorByDefinition &out,
                              std::string &error);
bool buildOnErrorByDefinitionFromCallResolutionAdapters(
    const HirProgramView &program,
    const CallResolutionAdapters &callResolutionAdapters,
    OnErrorByDefinition &out,
    std::string &error);
bool buildEntryCallOnErrorSetup(const HirProgramView &program,
                                const HirDefinitionView &entryDef,
                                bool definitionReturnsVoid,
                                const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
                                const std::unordered_map<std::string, std::string> &importAliases,
                                EntryCallOnErrorSetup &out,
                                std::string &error);
bool buildEntryCountCallOnErrorSetup(
    const HirProgramView &program,
    const HirDefinitionView &entryDef,
    bool definitionReturnsVoid,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    EntryCountCallOnErrorSetup &out,
    std::string &error);

} // namespace primec::ir_lowerer
