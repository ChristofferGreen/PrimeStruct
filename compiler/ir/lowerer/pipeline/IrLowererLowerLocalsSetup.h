#pragma once

#include <string>
#include "core/IrLowererHirDefinitionView.h"
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/frontend/SemanticProduct.h"

#include "bindings/IrLowererSetupLocalsHelpers.h"
#include "structs/IrLowererStructFieldBindingHelpers.h"

namespace primec::ir_lowerer {

bool runLowerLocalsSetup(
    std::vector<std::string> &stringTable,
    IrFunction &function,
    const Program &program,
    const HirDefinitionView &entryDef,
    const std::string &entryPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByName,
    SetupLocalsOrchestration &setupLocalsOrchestrationOut,
    std::string &errorOut);

} // namespace primec::ir_lowerer
