#pragma once

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ownership/BorrowChecker.h"
#include "effects/EffectChecker.h"
#include "typecheck/NameResolver.h"
#include "validator/SemanticDiagnostics.h"
#include "validator/SemanticsValidationTypes.h"
#include "typecheck/TypeChecker.h"
#include "primec/semantics/SemanticValidationPlan.h"
#include "primec/semantics/SemanticValidationResult.h"

namespace primec::semantics {

class SemanticsValidator {
public:
  using ReturnResolutionSnapshotEntry = primec::semantics::ReturnResolutionSnapshotEntry;
  using CallBindingSnapshotEntry = primec::semantics::CallBindingSnapshotEntry;
  using ValidationCounters = SemanticDefinitionWorkerCounters;

  SemanticsValidator(const Program &program,
                     const std::string &entryPath,
                     std::string &error,
                     const std::vector<std::string> &defaultEffects,
                     const std::vector<std::string> &entryDefaultEffects,
                     SemanticDiagnosticInfo *diagnosticInfo,
                     bool collectDiagnostics,
                     uint32_t benchmarkSemanticDefinitionValidationWorkerCount = 1,
                     bool benchmarkSemanticPhaseCountersEnabled = false,
                     bool benchmarkSemanticDisableMethodTargetMemoization = false,
                     bool benchmarkSemanticGraphLocalAutoLegacyKeyShadow = false,
                     bool benchmarkSemanticGraphLocalAutoLegacySideChannelShadow = false,
                     bool benchmarkSemanticDisableGraphLocalAutoDependencyScratchPmr = false,
                     std::shared_ptr<const SemanticValidationPlan> validationPlan = nullptr,
                     const std::unordered_set<std::string> *lazyStdlibModuleKeys = nullptr);

  bool run();
  const ValidationCounters &validationCounters() const {
    return state_.validationCounters;
  }
  const EffectDemandGraph &effectDemands() const {
    return effectChecker_.effectDemands();
  }
  InferredEffects inferredEffects() const {
    return effectChecker_.inferredEffects();
  }
  const std::set<std::string> &operatorRewriteDemand() const {
    return state_.operatorRewriteDemand;
  }
  const VectorElementPlaceSites &vectorElementPlaceSites() const {
    return state_.vectorElementPlaceSites;
  }
  const ProofSites &proofSites() const {
    return state_.proofSites;
  }
  const std::unordered_map<std::string, std::string> &importAliases() const {
    return nameResolver_.importAliases();
  }

  std::vector<ReturnResolutionSnapshotEntry> returnResolutionSnapshotForTesting() const;
  std::vector<LocalAutoBindingSnapshotEntry> localAutoBindingSnapshotForTesting() const;
  std::vector<CallBindingSnapshotEntry> callBindingSnapshotForTesting();
  std::vector<CollectedDirectCallTargetEntry> takeCollectedDirectCallTargetsForSemanticProduct();
  std::vector<CollectedMethodCallTargetEntry> takeCollectedMethodCallTargetsForSemanticProduct();
  std::vector<CollectedBridgePathChoiceEntry> takeCollectedBridgePathChoicesForSemanticProduct();
  std::vector<CollectedCallableSummaryEntry> takeCollectedCallableSummariesForSemanticProduct();
  SemanticPublicationSurface takeSemanticPublicationSurfaceForSemanticProduct(
      const SemanticProductBuildConfig *buildConfig = nullptr);
  void invalidatePilotRoutingSemanticCollectors();
  void invalidatePostMutationAstCaches();
  void releaseTransientSnapshotCaches();

  std::vector<TypeMetadataSnapshotEntry> typeMetadataSnapshotForSemanticProduct() const;
  std::vector<StructFieldMetadataSnapshotEntry> structFieldMetadataSnapshotForSemanticProduct();
  std::vector<SumTypeMetadataSnapshotEntry> sumTypeMetadataSnapshotForSemanticProduct() const;
  std::vector<SumVariantMetadataSnapshotEntry> sumVariantMetadataSnapshotForSemanticProduct() const;
  std::vector<BindingFactSnapshotEntry> bindingFactSnapshotForSemanticProduct();
  std::vector<ArrayExtentFactSnapshotEntry> arrayExtentFactSnapshotForSemanticProduct();
  std::vector<ReturnFactSnapshotEntry> returnFactSnapshotForSemanticProduct();
  std::vector<LocalAutoBindingSnapshotEntry> localAutoFactSnapshotForSemanticProduct() const;
  std::vector<QueryFactSnapshotEntry> queryFactSnapshotForSemanticProduct();
  std::vector<TryValueSnapshotEntry> tryFactSnapshotForSemanticProduct();
  std::vector<OnErrorSnapshotEntry> onErrorFactSnapshotForSemanticProduct();

private:
  SemanticValidatorState state_;
  SemanticDiagnostics diagnostics_;
  EffectChecker effectChecker_;
  NameResolver nameResolver_;
  BorrowChecker borrowChecker_;
  TypeChecker typeChecker_;
};

} // namespace primec::semantics
