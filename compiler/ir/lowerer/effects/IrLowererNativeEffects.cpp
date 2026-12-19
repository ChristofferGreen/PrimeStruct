#include "effects/IrLowererNativeEffects.h"

#include "effects/IrLowererLowerEffects.h"

namespace primec::ir_lowerer {

bool validateNativeNoSoftwareNumericTypes(std::string &error) {
  return validateNoSoftwareNumericTypesForBackendSurface("native backend", error);
}

bool validateNativeNoRuntimeReflectionQueries(std::string &error) {
  return validateNoRuntimeReflectionQueriesForBackendSurface("native backend", error);
}

bool validateNativeProgramEffects(const Program &program,
                                  const std::string &entryPath,
                                  const std::vector<std::string> &defaultEffects,
                                  const std::vector<std::string> &entryDefaultEffects,
                                  std::string &error) {
  return validateProgramEffectsForBackendSurface(
      program,
      entryPath,
      defaultEffects,
      entryDefaultEffects,
      "native backend",
      error);
}

} // namespace primec::ir_lowerer
