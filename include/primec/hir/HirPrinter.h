#pragma once

#include <string>

#include "primec/hir/Hir.h"

namespace primec {

// Formats an HirModule deterministically for `--dump-stage=hir` diagnostics and tests.
std::string formatHirModule(const HirModule &module);

} // namespace primec
