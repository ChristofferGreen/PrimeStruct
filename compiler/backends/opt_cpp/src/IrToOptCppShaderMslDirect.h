#pragma once

#include <cstddef>
#include <string>

#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

// Attempts to emit direct-register Metal Shading Language (MSL) source for a
// `[shader(vertex)]` or `[shader(fragment)]` SSA function at `fnIndex` without
// allocating per-thread byte or slot arenas (`bytes[]` / `mem[]`).
// Returns true and writes `mslOut` when every memory access resolves statically
// to a known constant-offset input, output, varying, or promoted local slot.
// Returns false when the shader should fall back to the general arena emitter.
bool tryEmitDirectShaderMslSource(const SsaModule &module,
                                  size_t fnIndex,
                                  std::string &mslOut);

} // namespace primec::optcpp
