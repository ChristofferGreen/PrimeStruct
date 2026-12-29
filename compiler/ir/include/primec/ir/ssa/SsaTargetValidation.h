#pragma once

#include <string>

#include "primec/ir/IrValidation.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec {

// Validates an `SsaModule` for `target`, covering all target-specific rules
// from `validateIrModule` (opcode support, effects/capabilities, SIMD target
// checks, foreign calls, host imports, struct layouts, entry index,
// concurrency rejects, frame-address return safety, task-wait operand safety,
// and GLSL recursion rejection) via the shared helpers in
// `IrTargetValidationHelpers.h`, plus `verifySsaModule`.
//
// When `allowImports` is false (the default), any remaining import declaration
// is rejected as unlinked.
bool validateSsaModuleForTarget(const SsaModule &module,
                                IrValidationTarget target,
                                std::string &error,
                                bool allowImports = false);

} // namespace primec
