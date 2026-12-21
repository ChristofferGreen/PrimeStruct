#include "SemanticProductValidation.h"

#include <algorithm>
#include <cctype>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "SemanticProductCoverage.h"
#include "ValidationHirScope.h"
#include "SemanticProductFacts.h"
#include "bindings/IrLowererBindingTransformHelpers.h"
#include "calls/IrLowererCallHelpers.h"
#include "collections/IrLowererCollectionTypeNames.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "primec/support/CollectionHelperNames.h"
#include "primec/support/SoaPathHelpers.h"
#include "primec/support/StdlibCollectionPaths.h"
#include <array>

#include "primec/ir/IrSemanticProductValidation.h"
#include "primec/support/InternalError.h"
#include "core/IrLowererHirScope.h"

#include "access/IrLowererCountAccessHelpers.h"
#include "effects/IrLowererLowerEffects.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "results/IrLowererResultHelpers.h"
#include "structs/IrLowererStructLayoutHelpers.h"

namespace primec::ir_lowerer {

namespace {

struct SemanticProductCompletenessContext {
  const Program &program;
  const Definition *entryDef = nullptr;
  const SemanticProgram *semanticProgram = nullptr;
};

using SemanticProductCompletenessCheckFn = bool (*)(const SemanticProductCompletenessContext &,
                                                    std::string &error);

struct SemanticProductCompletenessCheck {
  const char *factFamily = "";
  const char *requiredField = "";
  SemanticProductCompletenessCheckFn validate = nullptr;
};

struct SemanticProductContractManifest {
  uint32_t version = SemanticProductContractVersionCurrent;
  const std::array<SemanticProductCompletenessCheck, 11> *checks = nullptr;
};

bool validateDirectCallFactFamily(const SemanticProductCompletenessContext &context,
                                  std::string &error) {
  return validateSemanticProductDirectCallCoverage(context.program, context.semanticProgram, error);
}

bool validateBridgePathFactFamily(const SemanticProductCompletenessContext &context,
                                  std::string &error) {
  return validateSemanticProductBridgePathCoverage(context.program, context.semanticProgram, error);
}

bool validateMethodCallFactFamily(const SemanticProductCompletenessContext &context,
                                  std::string &error) {
  return validateSemanticProductMethodCallCoverage(context.program, context.semanticProgram, error);
}

bool validateBindingFactFamily(const SemanticProductCompletenessContext &context,
                               std::string &error) {
  return validateSemanticProductBindingCoverage(context.program, context.semanticProgram, error);
}

bool validateLocalAutoFactFamily(const SemanticProductCompletenessContext &context,
                                 std::string &error) {
  return validateSemanticProductLocalAutoCoverage(context.program, context.semanticProgram, error);
}

bool validateCollectionSpecializationFactFamily(const SemanticProductCompletenessContext &context,
                                                std::string &error) {
  return validateSemanticProductCollectionSpecializationCoverage(
      context.program, context.semanticProgram, error);
}

bool validateArrayExtentFactFamily(const SemanticProductCompletenessContext &context,
                                   std::string &error) {
  return validateSemanticProductArrayExtentCoverage(
      context.program, context.semanticProgram, error);
}

bool validateStructLayoutFactFamily(const SemanticProductCompletenessContext &context,
                                    std::string &error) {
  return validateSemanticProductStructLayoutCoverage(
      context.program, context.semanticProgram, error);
}

bool validateResultMetadataFactFamily(const SemanticProductCompletenessContext &context,
                                      std::string &error) {
  return validateSemanticProductResultMetadataCompleteness(context.semanticProgram, error);
}

bool validateEntryParameterFactFamily(const SemanticProductCompletenessContext &context,
                                      std::string &error) {
  if (context.semanticProgram == nullptr || context.entryDef == nullptr) {
    return true;
  }
  bool hasEntryArgs = false;
  std::string entryArgsName;
  return resolveEntryArgsParameter(*context.entryDef, hasEntryArgs, entryArgsName, error);
}

bool validateOnErrorFactFamily(const SemanticProductCompletenessContext &context,
                               std::string &error) {
  if (context.semanticProgram == nullptr) {
    return true;
  }
  const auto callableSummaries = hirCallableSummaryView();
  for (const auto *summary : callableSummaries) {
    if (summary == nullptr) {
      continue;
    }
    const std::string_view callablePath =
        semanticProgramCallableSummaryFullPath(*context.semanticProgram, *summary);
    if (summary->fullPathId == InvalidSymbolId || callablePath.empty()) {
      error = "missing semantic-product callable summary path id";
      return false;
    }
    if (!summary->hasOnError) {
      continue;
    }
    const SemanticProgramOnErrorFact *onErrorFact = nullptr;
    if (summary->semanticNodeId != 0) {
      onErrorFact = findHirOnErrorFactById(summary->semanticNodeId);
    }
    if (onErrorFact == nullptr) {
      error = "missing semantic-product on_error fact: " + std::string(callablePath);
      return false;
    }
    const std::string_view handlerPath =
        semanticProgramOnErrorFactHandlerPath(*context.semanticProgram, *onErrorFact);
    if (onErrorFact->handlerPathId == InvalidSymbolId || handlerPath.empty()) {
      error = "missing semantic-product on_error handler path id: " + std::string(callablePath);
      return false;
    }
    if (std::string(handlerPath) != summary->onErrorHandlerPath ||
        onErrorFact->errorType != summary->onErrorErrorType ||
        onErrorFact->boundArgCount != summary->onErrorBoundArgCount) {
      error = "stale semantic-product on_error fact: " + std::string(callablePath);
      return false;
    }
    const bool hasInternedOnErrorResultMetadata =
        onErrorFact->returnResultValueTypeId != InvalidSymbolId ||
        onErrorFact->returnResultErrorTypeId != InvalidSymbolId;
    if (summary->hasResultType && hasInternedOnErrorResultMetadata) {
      const std::string_view onErrorResultValueType =
          onErrorFact->returnResultValueTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*context.semanticProgram,
                                                       onErrorFact->returnResultValueTypeId)
              : std::string_view(onErrorFact->returnResultValueType);
      const std::string_view expectedResultValueType =
          summary->resultValueTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*context.semanticProgram,
                                                       summary->resultValueTypeId)
              : std::string_view(summary->resultValueType);
      const std::string_view onErrorResultErrorType =
          onErrorFact->returnResultErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*context.semanticProgram,
                                                       onErrorFact->returnResultErrorTypeId)
              : std::string_view(onErrorFact->returnResultErrorType);
      const std::string_view expectedResultErrorType =
          summary->resultErrorTypeId != InvalidSymbolId
              ? semanticProgramResolveCallTargetString(*context.semanticProgram,
                                                       summary->resultErrorTypeId)
              : std::string_view(summary->resultErrorType);
      if (onErrorFact->returnResultHasValue != summary->resultTypeHasValue ||
          (onErrorFact->returnResultHasValue && !expectedResultValueType.empty() &&
           onErrorResultValueType != expectedResultValueType) ||
          (!expectedResultErrorType.empty() && onErrorResultErrorType != expectedResultErrorType)) {
        error = "stale semantic-product on_error result metadata: " + std::string(callablePath);
        return false;
      }
    }
    if (onErrorFact->boundArgTexts.size() != onErrorFact->boundArgCount) {
      error = "semantic-product on_error bound arg mismatch on " + std::string(callablePath);
      return false;
    }
  }
  return true;
}

const std::array<SemanticProductCompletenessCheck, 11> kSemanticProductCompletenessMatrix = {{
    {"routing.direct-call", "directCallTargets[].resolvedPathId", validateDirectCallFactFamily},
    {"routing.bridge-path", "bridgePathChoices[].chosenPathId", validateBridgePathFactFamily},
    {"routing.method-call", "methodCallTargets[].resolvedPathId", validateMethodCallFactFamily},
    {"type-shape.binding", "bindingFacts[].resolvedPathId", validateBindingFactFamily},
    {"type-shape.collection-specialization",
     "collectionSpecializations[].collectionFamily",
     validateCollectionSpecializationFactFamily},
    {"type-shape.array-extent",
     "arrayExtentFacts[].elementTypeText",
     validateArrayExtentFactFamily},
    {"type-shape.local-auto", "localAutoFacts[].bindingTypeText", validateLocalAutoFactFamily},
    {"type-shape.struct-layout",
     "typeMetadata[] + structFieldMetadata[]",
     validateStructLayoutFactFamily},
    {"result-control.entry-args", "entryPath + bindingFacts[]", validateEntryParameterFactFamily},
    {"result-control.on-error", "onErrorFacts[].handlerPathId", validateOnErrorFactFamily},
    {"result-control.metadata", "callableSummaries[].fullPathId", validateResultMetadataFactFamily},
}};

const SemanticProductContractManifest kSemanticProductContractManifestV3 = {
    .version = SemanticProductContractVersionV3,
    .checks = &kSemanticProductCompletenessMatrix,
};

bool validateModuleResolvedArtifactIdentity(const SemanticProgram &semanticProgram,
                                            std::string &error) {
  auto validateFamilyIndices = [&](std::string_view factFamily,
                                   std::string_view moduleKey,
                                   const std::vector<std::size_t> &indices,
                                   std::size_t familySize) {
    for (const std::size_t entryIndex : indices) {
      if (entryIndex < familySize) {
        continue;
      }
      const std::string moduleLabel = moduleKey.empty() ? "<unknown>" : std::string(moduleKey);
      error = "semantic-product contract module index out of range: family " +
              std::string(factFamily) + ", module " + moduleLabel + ", index " +
              std::to_string(entryIndex);
      return false;
    }
    return true;
  };

  for (const auto &module : semanticProgram.moduleResolvedArtifacts) {
    const std::string_view moduleKey = module.identity.moduleKey;
    if (!validateFamilyIndices("routing.direct-call",
                               moduleKey,
                               module.directCallTargetIndices,
                               semanticProgram.directCallTargets.size()) ||
        !validateFamilyIndices("routing.method-call",
                               moduleKey,
                               module.methodCallTargetIndices,
                               semanticProgram.methodCallTargets.size()) ||
        !validateFamilyIndices("routing.bridge-path",
                               moduleKey,
                               module.bridgePathChoiceIndices,
                               semanticProgram.bridgePathChoices.size()) ||
        !validateFamilyIndices("type-shape.callable-summary",
                               moduleKey,
                               module.callableSummaryIndices,
                               semanticProgram.callableSummaries.size()) ||
        !validateFamilyIndices("type-shape.binding",
                               moduleKey,
                               module.bindingFactIndices,
                               semanticProgram.bindingFacts.size()) ||
        !validateFamilyIndices("type-shape.return",
                               moduleKey,
                               module.returnFactIndices,
                               semanticProgram.returnFacts.size()) ||
        !validateFamilyIndices("type-shape.collection-specialization",
                               moduleKey,
                               module.collectionSpecializationIndices,
                               semanticProgram.collectionSpecializations.size()) ||
        !validateFamilyIndices("type-shape.array-extent",
                               moduleKey,
                               module.arrayExtentFactIndices,
                               semanticProgram.arrayExtentFacts.size()) ||
        !validateFamilyIndices("type-shape.local-auto",
                               moduleKey,
                               module.localAutoFactIndices,
                               semanticProgram.localAutoFacts.size()) ||
        !validateFamilyIndices("result-control.query",
                               moduleKey,
                               module.queryFactIndices,
                               semanticProgram.queryFacts.size()) ||
        !validateFamilyIndices("result-control.try",
                               moduleKey,
                               module.tryFactIndices,
                               semanticProgram.tryFacts.size()) ||
        !validateFamilyIndices("result-control.on-error",
                               moduleKey,
                               module.onErrorFactIndices,
                               semanticProgram.onErrorFacts.size()) ||
        !validateFamilyIndices("requirements.predicate",
                               moduleKey,
                               module.requirementPredicateFactIndices,
                               semanticProgram.requirementPredicateFacts.size())) {
      return false;
    }
  }

  return true;
}

} // namespace

bool validateSemanticProductCompletenessMatrix(const Program &program,
                                               const Definition *entryDef,
                                               const SemanticProgram *semanticProgram,
                                               std::string &error) {
  const ValidationHirScope hirScope(semanticProgram);
  if (semanticProgram == nullptr) {
    return true;
  }
  if (semanticProgram->contractVersion != kSemanticProductContractManifestV3.version) {
    error = "semantic-product contract version mismatch: expected " +
            std::to_string(kSemanticProductContractManifestV3.version) + ", got " +
            std::to_string(semanticProgram->contractVersion);
    return false;
  }
  if (!validateModuleResolvedArtifactIdentity(*semanticProgram, error)) {
    return false;
  }
  if (kSemanticProductContractManifestV3.checks == nullptr) {
    error = "semantic-product contract manifest missing checks";
    return false;
  }

  const SemanticProductCompletenessContext context{
      .program = program,
      .entryDef = entryDef,
      .semanticProgram = semanticProgram,
  };
  for (const auto &check : *kSemanticProductContractManifestV3.checks) {
    if (check.validate == nullptr) {
      continue;
    }
    if (!check.validate(context, error)) {
      if (error.empty()) {
        error = "semantic-product contract check failed: " + std::string(check.factFamily) +
                " requires " + std::string(check.requiredField);
      }
      return false;
    }
  }
  return true;
}

} // namespace primec::ir_lowerer

namespace primec {

bool validateSemanticProductForLowering(const Program &program,
                                        const SemanticProgram &semanticProgram,
                                        const HirModule &hirModule,
                                        const std::string &entryPath,
                                        std::string &error) {
  const ir_lowerer::HirLoweringScope hirScope(&hirModule);
  ir_lowerer::HirDefinitionPtr entryDef = nullptr;
  std::string entryError;
  if (!ir_lowerer::findEntryDefinition(program, entryPath, entryDef, entryError)) {
    entryDef = nullptr;
  }
  if (!ir_lowerer::validateSemanticProductCompletenessMatrix(
          program, entryDef ? entryDef->definitionAddress() : nullptr, &semanticProgram, error)) {
    error = markInternalCompilerError(error);
    return false;
  }
  return true;
}

} // namespace primec
