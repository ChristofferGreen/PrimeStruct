#pragma once

#include "primec/support/Options.h"

#include <cstdint>
#include <span>
#include <string_view>

namespace primec {

enum class IrBackendCapability : uint32_t {
  GraphicsRuntimeSubstrate = 1u << 0,
  RuntimeReflection = 1u << 1,
};

struct IrBackendCapabilityProfile {
  const char *emitKind = "";
  const char *wasmProfile = "";
  const char *targetName = "";
  uint32_t capabilities = 0;
};

struct IrBackendCapabilitySupport {
  bool supported = true;
  std::string_view targetName;
};

// Future backend/profile feature gates should add a capability bit here and
// query this registry instead of branching directly on emit/profile strings.
std::span<const IrBackendCapabilityProfile> listIrBackendCapabilityProfiles();
bool irBackendCapabilityProfileSupports(const IrBackendCapabilityProfile &profile,
                                        IrBackendCapability capability);
IrBackendCapabilitySupport queryIrBackendCapabilitySupport(const Options &options,
                                                           IrBackendCapability capability);

} // namespace primec
