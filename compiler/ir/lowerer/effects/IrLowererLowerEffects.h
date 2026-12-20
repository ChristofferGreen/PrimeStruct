#pragma once

#include <cstdint>
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

bool findEntryDefinition(const HirProgramView &program,
                         const std::string &entryPath,
                         HirDefinitionPtr &entryDefOut,
                         std::string &error);

bool validateNoSoftwareNumericTypesForBackendSurface(std::string_view backendSurfaceName,
                                                     std::string &error);
bool validateNoRuntimeReflectionQueriesForBackendSurface(std::string_view backendSurfaceName,
                                                         std::string &error);

bool effectBitForName(const std::string &name, uint64_t &outBit);
bool isSupportedEffect(const std::string &name);

std::unordered_set<std::string>
resolveActiveEffects(const HirExprTransforms &transforms,
                     bool isEntry,
                     const std::vector<std::string> &defaultEffects,
                     const std::vector<std::string> &entryDefaultEffects);

bool validateEffectsTransforms(const HirExprTransforms &transforms,
                               const std::string &context,
                               std::string &error);
bool validateEffectsTransformsForBackendSurface(const HirExprTransforms &transforms,
                                                const std::string &context,
                                                std::string_view backendSurfaceName,
                                                std::string &error);

bool validateActiveEffects(const HirExprTransforms &transforms,
                           const std::string &context,
                           bool isEntry,
                           const std::vector<std::string> &defaultEffects,
                           const std::vector<std::string> &entryDefaultEffects,
                           std::string &error);
bool validateActiveEffectsForBackendSurface(const HirExprTransforms &transforms,
                                            const std::string &context,
                                            bool isEntry,
                                            const std::vector<std::string> &defaultEffects,
                                            const std::vector<std::string> &entryDefaultEffects,
                                            std::string_view backendSurfaceName,
                                            std::string &error);

bool validateProgramEffectsForBackendSurface(const std::string &entryPath,
                                             const std::vector<std::string> &defaultEffects,
                                             const std::vector<std::string> &entryDefaultEffects,
                                             std::string_view backendSurfaceName,
                                             std::string &error);

bool resolveEntryMetadataMasks(const HirDefinitionView &entryDef,
                               const std::string &entryPath,
                               const std::vector<std::string> &defaultEffects,
                               const std::vector<std::string> &entryDefaultEffects,
                               uint64_t &entryEffectMaskOut,
                               uint64_t &entryCapabilityMaskOut,
                               std::string &error);

bool resolveEffectMask(const HirExprTransforms &transforms,
                       bool isEntry,
                       const std::vector<std::string> &defaultEffects,
                       const std::vector<std::string> &entryDefaultEffects,
                       uint64_t &maskOut,
                       std::string &error);

bool resolveCapabilityMask(const HirExprTransforms &transforms,
                           const std::unordered_set<std::string> &effects,
                           const std::string &duplicateContext,
                           uint64_t &maskOut,
                           std::string &error);

} // namespace primec::ir_lowerer
