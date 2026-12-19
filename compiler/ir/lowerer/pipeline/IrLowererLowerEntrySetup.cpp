#include "core/IrLowererHirFacts.h"
#include "pipeline/IrLowererLowerEntrySetup.h"

#include <array>
#include <string_view>

#include "calls/IrLowererCallHelpers.h"
#include "access/IrLowererCountAccessHelpers.h"
#include "effects/IrLowererGpuEffects.h"
#include "effects/IrLowererLowerEffects.h"
#include "effects/IrLowererNativeEffects.h"
#include "core/IrLowererRequirementContractHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "effects/IrLowererVmEffects.h"

namespace primec::ir_lowerer {

namespace {

// Everything this function checks is whole-program scoped (numeric-type,
// reflection-query, semantic-product completeness, and effect-mask
// validation over `program`/`semanticProgram` as a whole) - it only takes
// `entryDef`/`entryPath` because one of
// and the effect-mask checks need them, not because the work itself is
// entry-specific. It must only ever run once per compile; a future
// per-function-body lowering loop must not call this (or `runLowerEntrySetup`,
// which calls it) once per body.
bool validateWholeProgramForLowering(const Program &program,
                                     const std::string &entryPath,
                                     const std::vector<std::string> &defaultEffects,
                                     const std::vector<std::string> &entryDefaultEffects,
                                     IrValidationTarget validationTarget,
                                     std::string &error) {
  const bool useNativeEffectSurface = validationTarget == IrValidationTarget::Native;
  const bool useGpuEffectSurface = validationTarget == IrValidationTarget::Glsl;
  if ((useNativeEffectSurface && !validateNativeNoSoftwareNumericTypes(error)) ||
      (useGpuEffectSurface && !validateGpuNoSoftwareNumericTypes(error)) ||
      (!useNativeEffectSurface && !useGpuEffectSurface &&
       !validateNoSoftwareNumericTypesForBackendSurface("native backend", error))) {
    return false;
  }
  if ((useNativeEffectSurface && !validateNativeNoRuntimeReflectionQueries(error)) ||
      (useGpuEffectSurface && !validateGpuNoRuntimeReflectionQueries(error)) ||
      (!useNativeEffectSurface && !useGpuEffectSurface &&
       !validateNoRuntimeReflectionQueriesForBackendSurface("native backend", error))) {
    return false;
  }
  if ((validationTarget == IrValidationTarget::Vm &&
       !validateVmProgramEffects(program, entryPath, defaultEffects, entryDefaultEffects, error)) ||
      (useNativeEffectSurface &&
       !validateNativeProgramEffects(
           program, entryPath, defaultEffects, entryDefaultEffects, error)) ||
      (useGpuEffectSurface &&
       !validateGpuProgramEffects(
           program, entryPath, defaultEffects, entryDefaultEffects, error)) ||
      (validationTarget != IrValidationTarget::Vm && !useNativeEffectSurface &&
       !useGpuEffectSurface &&
       !validateProgramEffectsForBackendSurface(
           program, entryPath, defaultEffects, entryDefaultEffects, "native backend", error))) {
    return false;
  }
  return true;
}

} // namespace

// Everything remaining in this function (beyond the call to
// `validateWholeProgramForLowering`) is genuinely entry-only: rejecting
// `require(...)` contracts on the entry, and resolving the entry's own
// effect/capability masks. A future per-function-body lowering loop must
// only call this once, for the program's actual entry - never per callee.
bool runLowerEntrySetup(const Program &program,
                        const std::string &entryPath,
                        const std::vector<std::string> &defaultEffects,
                        const std::vector<std::string> &entryDefaultEffects,
                        IrValidationTarget validationTarget,
                        const Definition *&entryDefOut,
                        uint64_t &entryEffectMaskOut,
                        uint64_t &entryCapabilityMaskOut,
                        std::string &error) {
  entryDefOut = nullptr;
  entryEffectMaskOut = 0;
  entryCapabilityMaskOut = 0;

  const std::string hirEntryPath = hirModuleEntryPath();
  // "/" is the HIR's spelling of a product with no entry path (an empty program), which never mismatches.
  if (hasHirPublishedFacts() && !hirEntryPath.empty() && hirEntryPath != "/" &&
      hirEntryPath != entryPath) {
    error = "semantic product entry path mismatch: expected " + entryPath + ", got " + hirEntryPath;
    return false;
  }

  if (!findEntryDefinition(program, entryPath, entryDefOut, error)) {
    return false;
  }
  std::vector<RequirementContractCheck> entryContractChecks;
  if (!collectRequirementContractChecks(*entryDefOut, entryContractChecks, error)) {
    return false;
  }
  if (!entryContractChecks.empty()) {
    error = "runtime require(...) contracts are not supported on the program "
            "entry definition: " +
            entryDefOut->fullPath + ": " + entryContractChecks.front().sourceText;
    return false;
  }
  for (const Transform &transform : entryDefOut->transforms) {
    if (transform.name == "ensure") {
      error = "ensure(...) contracts are not supported on the program entry definition: " +
              entryDefOut->fullPath;
      return false;
    }
  }
  if (!validateWholeProgramForLowering(program,
                                       entryPath,
                                       defaultEffects,
                                       entryDefaultEffects,
                                       validationTarget,
                                       error)) {
    return false;
  }
  if (!resolveEntryMetadataMasks(*entryDefOut,
                                 entryPath,
                                 defaultEffects,
                                 entryDefaultEffects,
                                 entryEffectMaskOut,
                                 entryCapabilityMaskOut,
                                 error)) {
    return false;
  }

  return true;
}

} // namespace primec::ir_lowerer
