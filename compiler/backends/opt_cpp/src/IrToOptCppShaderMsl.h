#pragma once

#include <cstddef>
#include <string>

#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

// Emits a complete, self-contained Metal Shading Language (MSL) source string
// for the `[shader(vertex)]` or `[shader(fragment)]` SSA function at `fnIndex`,
// including all transitively called pure helper functions.
// Returns true on success; populates `error` on unsupported opcodes.
bool emitShaderMslSource(const SsaModule &module,
                         size_t fnIndex,
                         std::string &mslOut,
                         std::string &error);

} // namespace primec::optcpp
