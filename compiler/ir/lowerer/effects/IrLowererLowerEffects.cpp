#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirAstFacts.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererHirFacts.h"
#include "effects/IrLowererLowerEffects.h"

#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererHelpers.h"
#include "primec/ir/Ir.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {
namespace {

void expandEffectImplications(std::unordered_set<std::string> &effects) {
  if (effects.count("file_write") != 0) {
    effects.insert("file_read");
  }
}

// The product published callable summaries: they answer the active effects of a callable. Without them (a program the
// lowering is asked about with no semantic product) the transforms written on the callable do.
bool hirHasCallableSummaries() {
  const HirPublishedFacts *facts = currentHirPublishedFacts();
  return facts != nullptr && !facts->callableSummariesByPath.empty();
}

bool isDefinitionCallableForEffectMetadata(const HirAstCallable &def, const std::string &fullPath) {
  if (hirAstHasTransform(def, "sum")) {
    return false;
  }
  if (!hasHirPublishedFacts()) {
    return true;
  }
  if (const auto *typeMetadata = findHirTypeMetadata(fullPath);
      typeMetadata != nullptr && typeMetadata->category == "sum") {
    return false;
  }
  for (const auto &sumMetadata : hirSumTypeMetadata()) {
    if (sumMetadata.fullPath == fullPath) {
      return false;
    }
  }
  return true;
}

} // namespace

bool findEntryDefinition(const HirProgramView &program,
                         const std::string &entryPath,
                         HirDefinitionPtr &entryDefOut,
                         std::string &error) {
  entryDefOut = nullptr;
  for (const HirDefinitionView def : program.definitions) {
    if (def.fullPath == entryPath) {
      entryDefOut = HirDefinitionPtr(def);
      break;
    }
  }
  if (!entryDefOut) {
    error = "native backend requires entry definition " + entryPath;
    return false;
  }
  return true;
}

bool validateNoSoftwareNumericTypesForBackendSurface(std::string_view backendSurfaceName,
                                                     std::string &error) {
  if (!hasHirPublishedFacts()) {
    return true;
  }
  std::string_view found;
  if (!resolveHirPreflightSoftwareNumericType(found, error)) {
    return false;
  }
  if (found.empty()) {
    return true;
  }
  error = std::string(backendSurfaceName) + " does not support software numeric types: " + std::string(found);
  return false;
}

bool validateNoRuntimeReflectionQueriesForBackendSurface(std::string_view backendSurfaceName,
                                                         std::string &error) {
  if (!hasHirPublishedFacts()) {
    return true;
  }
  std::string_view found;
  if (!resolveHirPreflightRuntimeReflectionPath(found, error)) {
    return false;
  }
  if (found.empty()) {
    return true;
  }
  if (hirRuntimeReflectionUsesObjectTable()) {
    error = "runtime reflection objects/tables are unsupported: " + std::string(found);
  } else {
    error = std::string(backendSurfaceName) + " requires compile-time reflection query elimination before IR emission: " +
            std::string(found);
  }
  return false;
}

bool effectBitForName(const std::string &name, uint64_t &outBit) {
  if (name == "io_out") {
    outBit = EffectIoOut;
    return true;
  }
  if (name == "io_err") {
    outBit = EffectIoErr;
    return true;
  }
  if (name == "heap_alloc") {
    outBit = EffectHeapAlloc;
    return true;
  }
  if (name == "pathspace_notify") {
    outBit = EffectPathSpaceNotify;
    return true;
  }
  if (name == "pathspace_insert") {
    outBit = EffectPathSpaceInsert;
    return true;
  }
  if (name == "pathspace_take") {
    outBit = EffectPathSpaceTake;
    return true;
  }
  if (name == "pathspace_bind") {
    outBit = EffectPathSpaceBind;
    return true;
  }
  if (name == "pathspace_schedule") {
    outBit = EffectPathSpaceSchedule;
    return true;
  }
  if (name == "file_write") {
    outBit = EffectFileWrite;
    return true;
  }
  if (name == "file_read") {
    outBit = EffectFileRead;
    return true;
  }
  if (name == "gpu_dispatch") {
    outBit = EffectGpuDispatch;
    return true;
  }
  if (name == "task") {
    outBit = EffectTask;
    return true;
  }
  if (name == "net_io") {
    outBit = EffectNetIo;
    return true;
  }
  if (name == "atomic") {
    outBit = EffectAtomic;
    return true;
  }
  if (name == "lock") {
    outBit = EffectLock;
    return true;
  }
  if (name == "channel") {
    outBit = EffectChannel;
    return true;
  }
  if (name == "build_run") {
    outBit = EffectBuildRun;
    return true;
  }
  if (name == "ffi") {
    outBit = EffectFfi;
    return true;
  }
  return false;
}

bool isSupportedEffect(const std::string &name) {
  return name == "io_out" || name == "io_err" || name == "heap_alloc" ||
         name == "pathspace_notify" || name == "pathspace_insert" || name == "pathspace_take" ||
         name == "pathspace_bind" || name == "pathspace_schedule" || name == "file_write" ||
         name == "file_read" || name == "gpu_dispatch" || name == "task" || name == "net_io" ||
         name == "atomic" || name == "lock" || name == "channel" || name == "build_run" ||
         name == "ffi";
}

std::unordered_set<std::string>
resolveActiveEffects(const HirExprTransforms &transforms,
                     bool isEntry,
                     const std::vector<std::string> &defaultEffects,
                     const std::vector<std::string> &entryDefaultEffects) {
  std::unordered_set<std::string> effects;
  bool sawEffects = false;
  for (const auto &transform : transforms) {
    if (transform.name != "effects") {
      continue;
    }
    sawEffects = true;
    effects.clear();
    for (const auto &effect : transform.arguments) {
      effects.insert(effect);
    }
  }
  if (!sawEffects) {
    const auto &defaults = isEntry ? entryDefaultEffects : defaultEffects;
    for (const auto &effect : defaults) {
      effects.insert(effect);
    }
  }
  expandEffectImplications(effects);
  return effects;
}

bool validateEffectsTransforms(const HirExprTransforms &transforms,
                               const std::string &context,
                               std::string &error) {
  return validateEffectsTransformsForBackendSurface(transforms, context, "native backend", error);
}

bool validateEffectsTransformsForBackendSurface(const HirExprTransforms &transforms,
                                                const std::string &context,
                                                std::string_view backendSurfaceName,
                                                std::string &error) {
  for (const auto &transform : transforms) {
    if (transform.name != "effects") {
      continue;
    }
    for (const auto &effect : transform.arguments) {
      if (!isSupportedEffect(effect)) {
        error = std::string(backendSurfaceName) + " does not support effect: " + effect + " on " + context;
        return false;
      }
    }
  }
  return true;
}

bool validateActiveEffects(const HirExprTransforms &transforms,
                           const std::string &context,
                           bool isEntry,
                           const std::vector<std::string> &defaultEffects,
                           const std::vector<std::string> &entryDefaultEffects,
                           std::string &error) {
  return validateActiveEffectsForBackendSurface(
      transforms, context, isEntry, defaultEffects, entryDefaultEffects, "native backend", error);
}

bool validateActiveEffectsForBackendSurface(const HirExprTransforms &transforms,
                                            const std::string &context,
                                            bool isEntry,
                                            const std::vector<std::string> &defaultEffects,
                                            const std::vector<std::string> &entryDefaultEffects,
                                            std::string_view backendSurfaceName,
                                            std::string &error) {
  const auto effects = resolveActiveEffects(transforms, isEntry, defaultEffects, entryDefaultEffects);
  for (const auto &effect : effects) {
    if (!isSupportedEffect(effect)) {
      error = std::string(backendSurfaceName) + " does not support effect: " + effect + " on " + context;
      return false;
    }
  }
  return true;
}

bool validateProgramEffectsForBackendSurface(const std::string &entryPath,
                                             const std::vector<std::string> &defaultEffects,
                                             const std::vector<std::string> &entryDefaultEffects,
                                             std::string_view backendSurfaceName,
                                             std::string &error) {
  const std::vector<HirAstCallable> *callables = hirAstCallables();
  if (callables == nullptr) {
    return true;
  }
  const auto validateCallableEffects = [&](const std::string &fullPath,
                                           const HirExprTransforms &transforms,
                                           bool isEntry,
                                           const std::string &context) -> bool {
    if (hirHasCallableSummaries()) {
      if (const auto *callableSummary = findHirCallableSummary(fullPath);
          callableSummary != nullptr) {
        for (const auto &effect : callableSummary->activeEffects) {
          if (!isSupportedEffect(effect)) {
            error = std::string(backendSurfaceName) + " does not support effect: " + effect + " on " + context;
            return false;
          }
        }
        return true;
      }
      error = "missing semantic-product callable summary: " + fullPath;
      return false;
    }
    return validateActiveEffectsForBackendSurface(
        transforms, context, isEntry, defaultEffects, entryDefaultEffects, backendSurfaceName, error);
  };

  // The `effects(...)` transforms written inside the body, in the order a walk of the body meets them.
  const auto validateBodyEffects = [&](const HirAstCallable &callable,
                                       const std::string &context) -> bool {
    for (const std::vector<SymbolId> &arguments : callable.effectsTransformArguments) {
      for (const SymbolId effectId : arguments) {
        const std::string effect = hirAstString(effectId);
        if (!isSupportedEffect(effect)) {
          error = std::string(backendSurfaceName) + " does not support effect: " + effect + " on " +
                  context;
          return false;
        }
      }
    }
    return true;
  };

  for (const HirAstCallable &def : *callables) {
    const std::string fullPath = hirAstString(def.fullPathId);
    if (!def.isExecution) {
      if (isDefinitionCallableForEffectMetadata(def, fullPath) &&
          !validateCallableEffects(
              fullPath, hirAstTransforms(def.transforms), fullPath == entryPath, fullPath)) {
        return false;
      }
    } else if (!validateCallableEffects(
                   fullPath, hirAstTransforms(def.transforms), false, fullPath)) {
      return false;
    }
    if (!validateBodyEffects(def, fullPath)) {
      return false;
    }
  }

  return true;
}

bool resolveEntryMetadataMasks(const HirDefinitionView &entryDef,
                               const std::string &entryPath,
                               const std::vector<std::string> &defaultEffects,
                               const std::vector<std::string> &entryDefaultEffects,
                               uint64_t &entryEffectMaskOut,
                               uint64_t &entryCapabilityMaskOut,
                               std::string &error) {
  if (hasHirPublishedFacts()) {
    if (const auto *callableSummary = findHirCallableSummary(entryPath);
        callableSummary != nullptr) {
      entryEffectMaskOut = 0;
      for (const auto &effect : callableSummary->activeEffects) {
        uint64_t bit = 0;
        if (!effectBitForName(effect, bit)) {
          error = "unsupported effect in metadata: " + effect;
          return false;
        }
        entryEffectMaskOut |= bit;
      }

      entryCapabilityMaskOut = 0;
      for (const auto &capability : callableSummary->activeCapabilities) {
        uint64_t bit = 0;
        if (!effectBitForName(capability, bit)) {
          error = "unsupported capability in metadata: " + capability;
          return false;
        }
        entryCapabilityMaskOut |= bit;
      }
      return true;
    }
    error = "missing semantic-product callable summary: " + entryPath;
    return false;
  }

  const auto entryEffects = resolveActiveEffects(entryDef.transforms, true, defaultEffects, entryDefaultEffects);
  if (!resolveEffectMask(entryDef.transforms, true, defaultEffects, entryDefaultEffects, entryEffectMaskOut, error)) {
    return false;
  }
  if (!resolveCapabilityMask(entryDef.transforms, entryEffects, entryPath, entryCapabilityMaskOut, error)) {
    return false;
  }
  return true;
}

bool resolveEffectMask(const HirExprTransforms &transforms,
                       bool isEntry,
                       const std::vector<std::string> &defaultEffects,
                       const std::vector<std::string> &entryDefaultEffects,
                       uint64_t &maskOut,
                       std::string &error) {
  const auto effects = resolveActiveEffects(transforms, isEntry, defaultEffects, entryDefaultEffects);
  maskOut = 0;
  for (const auto &effect : effects) {
    uint64_t bit = 0;
    if (!effectBitForName(effect, bit)) {
      error = "unsupported effect in metadata: " + effect;
      return false;
    }
    maskOut |= bit;
  }
  return true;
}

bool resolveCapabilityMask(const HirExprTransforms &transforms,
                           const std::unordered_set<std::string> &effects,
                           const std::string &duplicateContext,
                           uint64_t &maskOut,
                           std::string &error) {
  bool sawCapabilities = false;
  std::unordered_set<std::string> capabilities;
  for (const auto &transform : transforms) {
    if (transform.name != "capabilities") {
      continue;
    }
    if (sawCapabilities) {
      error = "duplicate capabilities transform on " + duplicateContext;
      return false;
    }
    sawCapabilities = true;
    capabilities.clear();
    for (const auto &arg : transform.arguments) {
      capabilities.insert(arg);
    }
  }

  if (!sawCapabilities) {
    capabilities = effects;
  }

  maskOut = 0;
  for (const auto &capability : capabilities) {
    uint64_t bit = 0;
    if (!effectBitForName(capability, bit)) {
      error = "unsupported capability in metadata: " + capability;
      return false;
    }
    maskOut |= bit;
  }
  return true;
}

} // namespace primec::ir_lowerer
