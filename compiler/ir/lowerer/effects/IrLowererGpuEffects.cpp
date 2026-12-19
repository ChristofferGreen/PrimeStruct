#include "effects/IrLowererGpuEffects.h"

#include "effects/IrLowererLowerEffects.h"

namespace primec::ir_lowerer {

bool validateGpuNoSoftwareNumericTypes(std::string &error) {
  return validateNoSoftwareNumericTypesForBackendSurface("gpu backend", error);
}

bool validateGpuNoRuntimeReflectionQueries(std::string &error) {
  return validateNoRuntimeReflectionQueriesForBackendSurface("gpu backend", error);
}

bool validateGpuProgramEffects(const Program &program,
                               const std::string &entryPath,
                               const std::vector<std::string> &defaultEffects,
                               const std::vector<std::string> &entryDefaultEffects,
                               std::string &error) {
  return validateProgramEffectsForBackendSurface(
      program,
      entryPath,
      defaultEffects,
      entryDefaultEffects,
      "gpu backend",
      error);
}

} // namespace primec::ir_lowerer
