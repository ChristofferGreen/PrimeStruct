#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include <string>
#include <vector>

#include "primec/ir/IrValidation.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

bool runLowerEntrySetup(const HirProgramView &program,
                        const std::string &entryPath,
                        const std::vector<std::string> &defaultEffects,
                        const std::vector<std::string> &entryDefaultEffects,
                        IrValidationTarget validationTarget,
                        HirDefinitionPtr &entryDefOut,
                        uint64_t &entryEffectMaskOut,
                        uint64_t &entryCapabilityMaskOut,
                        std::string &error);

} // namespace primec::ir_lowerer
