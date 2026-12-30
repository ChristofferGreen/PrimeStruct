#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

struct ComputeMslInfo {
  bool usesHardwareRaytracing = false;
  std::vector<uint32_t> accelBufferParamIndices;
  std::vector<uint32_t> writtenBufferParamIndices;
};

// Attempts to translate a standalone `[compute workgroup_size(wx, wy, wz)]`
// SSA function at `fnIndex` into Metal Shading Language (MSL) 3.0 source with
// entry point `ps_compute_main`.
// Returns false if the kernel uses constructs that cannot be lowered cleanly
// to 32-bit MSL (caller falls back to CPU execution).
bool tryEmitComputeMslSource(const SsaModule &module,
                             size_t fnIndex,
                             std::string &mslOut,
                             ComputeMslInfo *infoOut = nullptr);

} // namespace primec::optcpp
