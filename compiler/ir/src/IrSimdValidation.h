#pragma once

#include "primec/ir/Ir.h"
#include "primec/ir/IrValidation.h"

#include <cstddef>
#include <string>

namespace primec {

bool validateSimdInstruction(size_t functionIndex,
                             const IrFunction &function,
                             size_t instructionIndex,
                             const IrInstruction &inst,
                             IrValidationTarget target,
                             std::string &error);

bool validateSimdFunction(size_t functionIndex,
                          const IrFunction &function,
                          IrValidationTarget target,
                          std::string &error);

} // namespace primec
