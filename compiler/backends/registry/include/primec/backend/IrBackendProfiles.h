#pragma once

#include "primec/backend/IrBackends.h"
#include "primec/ir/IrBackendCapabilities.h"

#include <span>
#include <string>

namespace primec {

const IrBackendDiagnostics &vmIrBackendDiagnostics();
void normalizeVmLoweringError(std::string &error);
// Rewrites the `native backend` the lowerer writes into the name of the target that lowers (`wasm backend`).
void normalizeLoweringBackendName(std::string &error, const IrBackendDiagnostics &diagnostics);

} // namespace primec
