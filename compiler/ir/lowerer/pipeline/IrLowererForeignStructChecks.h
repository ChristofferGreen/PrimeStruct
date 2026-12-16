#pragma once

#include <vector>

#include "primec/frontend/SemanticProduct.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// The header checks of the `layout(c)` structs the semantic product publishes inside a `[namespace extern(header=...)]`,
// in definition order. Empty without a semantic product.
std::vector<IrForeignStructCheck> buildForeignStructChecks(const SemanticProgram *semanticProgram);

} // namespace primec::ir_lowerer
