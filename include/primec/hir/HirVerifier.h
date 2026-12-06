#pragma once

#include <string>

#include "primec/hir/Hir.h"

namespace primec {

// Verifies structural, symbol, def, local, and type invariants across an HirModule.
bool verifyHirModule(const HirModule &module, std::string &errorOut);

} // namespace primec
