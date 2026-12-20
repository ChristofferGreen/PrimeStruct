#pragma once

#include <string>
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/frontend/SemanticProduct.h"

#include "structs/IrLowererStructFieldBindingHelpers.h"

namespace primec::ir_lowerer {

bool runLowerImportsStructsSetup(
    const HirProgramView &program,
    IrModule &outModule,
    std::unordered_map<std::string, HirDefinitionPtr> &defMapOut,
    std::unordered_set<std::string> &structNamesOut,
    std::unordered_map<std::string, std::string> &importAliasesOut,
    std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByNameOut,
    std::string &errorOut);

} // namespace primec::ir_lowerer
