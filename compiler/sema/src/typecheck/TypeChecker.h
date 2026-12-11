#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "ownership/BorrowChecker.h"
#include "effects/EffectChecker.h"
#include "validator/SemanticDiagnostics.h"
#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"
#include "typecheck/TypeCheckerExprs.h"
#include "typecheck/TypeCheckerInference.h"
#include "typecheck/TypeCheckerStatements.h"

namespace primec::semantics {

class NameResolver;
struct DefinitionPartitionChunk;

class TypeChecker {
public:
  using RunDefinitionWorkerFn = std::function<bool(const DefinitionPartitionChunk &chunk,
                                                   SemanticDefinitionWorkerResultBundle &result)>;

  TypeChecker(SemanticValidatorState &state,
              SemanticDiagnostics &diagnostics,
              NameResolver &nameResolver,
              EffectChecker &effectChecker,
              BorrowChecker &borrowChecker,
              RunDefinitionWorkerFn runDefinitionWorkerFn);

  TypeCheckerInference &inference() {
    return inference_;
  }
  const TypeCheckerInference &inference() const {
    return inference_;
  }
  TypeCheckerExprs &exprs() {
    return exprs_;
  }
  const TypeCheckerExprs &exprs() const {
    return exprs_;
  }
  TypeCheckerStatements &statements() {
    return statements_;
  }
  const TypeCheckerStatements &statements() const {
    return statements_;
  }

  bool runPasses();
  void dumpState(const char *stageName) const;

  bool buildDefinitionMaps();
  bool validateDefinitionBuildTransforms(
      const Definition &def,
      bool isStructHelper,
      bool isLifecycleHelper,
      std::unordered_set<std::string> &explicitStructs,
      std::vector<SemanticDiagnosticRecord> *transformDiagnosticRecords,
      bool &definitionTransformError);
  bool validateRequirementPredicates();
  bool buildDefinitionReturnKinds(const std::unordered_set<std::string> &explicitStructs);
  std::string resolveStructReturnPathForBuild(const std::string &typeName,
                                              const std::string &namespacePrefix) const;
  bool validateLifecycleHelperDefinitions();
  bool buildParameters();

  bool validateTraitConstraints();
  bool validateStructLayouts();
  bool validateDefinitions();
  bool validateDefinitionsFromStableIndexResolver(
      std::size_t stableCount, const std::function<std::size_t(std::size_t)> &resolveStableIndex);
  bool validateDefinitionsForStableIndices(const std::vector<std::size_t> &stableIndices);
  bool validateDefinitionsForStableRange(std::size_t stableOrderOffset,
                                         std::size_t stableOrderCount);
  bool runDefinitionValidationWorkerChunk(std::size_t stableOrderOffset,
                                          std::size_t stableOrderCount);
  bool validateExecutions();
  bool validateEntry();
  bool publishPassesDefinitionsDiagnostic(const Expr *expr = nullptr);

  void collectDefinitionIntraBodyCallDiagnostics(const Definition &def,
                                                 std::vector<SemanticDiagnosticRecord> &out);
  void collectExecutionIntraBodyCallDiagnostics(const Execution &exec,
                                                std::vector<SemanticDiagnosticRecord> &out);
  void collectIntraBodyCallDiagnostics(const IntraBodyCallOwner &owner,
                                       std::vector<SemanticDiagnosticRecord> &out);

  std::optional<std::string>
  validateUninitializedDefiniteState(const std::vector<ParameterInfo> &params,
                                     const std::vector<Expr> &statements);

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

  void collectDefinitionPublicationFactsForStableRange(std::size_t stableOrderOffset,
                                                       std::size_t stableOrderCount,
                                                       SemanticPublicationSurface &out);

private:
  void forEachLocalAwareSnapshotCall(
      const std::function<void(const Definition &,
                               const std::vector<ParameterInfo> &,
                               const Expr &,
                               const std::unordered_map<std::string, BindingInfo> &)> &visitor);
  void forEachInferredQuerySnapshot(
      const std::function<void(const Definition &, const Expr &, QuerySnapshotData &&)> &visitor);
  void ensureQuerySnapshotFactCaches();
  void ensureCallAndTrySnapshotFactCaches(bool includeTryValues, bool includeCallBindings);
  void collectPilotRoutingSemanticProductFacts();
  void collectCallableSummaryEntriesForStableRange(
      std::size_t stableOrderOffset,
      std::size_t stableOrderCount,
      std::vector<CollectedCallableSummaryEntry> &out) const;
  void rebindMergedWorkerPublicationFactSemanticNodeIds();
  void
  collectExecutionCallableSummaryEntries(std::vector<CollectedCallableSummaryEntry> &out) const;
  void rebindCollectedCallableSummarySemanticNodeIds(
      std::vector<CollectedCallableSummaryEntry> &entries) const;
  void rebindCollectedOnErrorSemanticNodeIds(std::vector<OnErrorSnapshotEntry> &entries) const;
  static void sortCollectedCallableSummaries(std::vector<CollectedCallableSummaryEntry> &entries);
  void collectOnErrorSnapshotEntriesForStableRange(std::size_t stableOrderOffset,
                                                   std::size_t stableOrderCount,
                                                   std::vector<OnErrorSnapshotEntry> &out) const;
  static void sortCollectedOnErrorSnapshots(std::vector<OnErrorSnapshotEntry> &entries);
  void ensureOnErrorSnapshotFactCache() const;

  EffectCallerContext effectCallerContext() const {
    return EffectCallerContext{
        state_.currentValidationState.context.activeEffects,
        state_.currentValidationState.context.definitionPath,
        diagnostics_.currentDefinition(),
        diagnostics_.currentExecution(),
    };
  }
  BorrowContext borrowContext() {
    return BorrowContext{
        state_.currentValidationState.borrowState,
        state_.currentValidationState.context.definitionPath,
        state_.currentValidationState.context.definitionIsUnsafe,
        diagnostics_.currentDefinition(),
    };
  }
  BorrowReadContext borrowReadContext() const {
    return BorrowReadContext{
        state_.currentValidationState.borrowState,
        state_.currentValidationState.context.definitionPath,
        state_.currentValidationState.context.definitionIsUnsafe,
        diagnostics_.currentDefinition(),
    };
  }

  SemanticValidatorState &state_;
  SemanticDiagnostics &diagnostics_;
  NameResolver &nameResolver_;
  EffectChecker &effectChecker_;
  BorrowChecker &borrowChecker_;
  RunDefinitionWorkerFn runDefinitionWorkerFn_;
  TypeCheckerInference inference_;
  TypeCheckerExprs exprs_;
  TypeCheckerStatements statements_;

  bool queryFactSnapshotCacheValid_ = false;
  std::vector<QueryFactSnapshotEntry> queryFactSnapshotCache_;
  bool tryValueSnapshotCacheValid_ = false;
  bool callBindingSnapshotCacheValid_ = false;
  std::vector<TryValueSnapshotEntry> tryValueSnapshotCache_;
  std::vector<CallBindingSnapshotEntry> callBindingSnapshotCache_;
  bool pilotRoutingSemanticCollectorsValid_ = false;
  bool mergedWorkerPublicationFactsValid_ = false;
  bool mergedWorkerPublicationFactSemanticNodeIdsCurrent_ = false;
  bool mergedWorkerPublicationSeedStringsValid_ = false;
  std::vector<CollectedDirectCallTargetEntry> collectedDirectCallTargets_;
  std::vector<CollectedMethodCallTargetEntry> collectedMethodCallTargets_;
  std::vector<CollectedBridgePathChoiceEntry> collectedBridgePathChoices_;
  std::vector<CollectedCallableSummaryEntry> collectedCallableSummaries_;
  SemanticPublicationSurface mergedWorkerPublicationFacts_;
  std::vector<std::string> mergedWorkerPublicationSeedStrings_;
  mutable bool onErrorSnapshotFactCacheValid_ = false;
  mutable std::vector<OnErrorSnapshotEntry> onErrorSnapshotCache_;
};

} // namespace primec::semantics
