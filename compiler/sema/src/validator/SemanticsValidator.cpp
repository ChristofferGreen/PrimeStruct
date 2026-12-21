#include "validator/SemanticsValidator.h"

#include "helpers/SemanticsHelpers.h"
#include "pipeline/SemanticsWorkerSymbolMerge.h"
#include "primec/frontend/SymbolInterner.h"
#include "primec/semantics/SemanticsDefinitionPartitioner.h"

#include <cstdlib>
#include <utility>

namespace primec::semantics {

SemanticsValidator::SemanticsValidator(
    const Program &program,
    const std::string &entryPath,
    std::string &error,
    const std::vector<std::string> &defaultEffects,
    const std::vector<std::string> &entryDefaultEffects,
    SemanticDiagnosticInfo *diagnosticInfo,
    bool collectDiagnostics,
    uint32_t benchmarkSemanticDefinitionValidationWorkerCount,
    bool benchmarkSemanticPhaseCountersEnabled,
    bool benchmarkSemanticDisableMethodTargetMemoization,
    bool benchmarkSemanticGraphLocalAutoLegacyKeyShadow,
    bool benchmarkSemanticGraphLocalAutoLegacySideChannelShadow,
    bool benchmarkSemanticDisableGraphLocalAutoDependencyScratchPmr,
    std::shared_ptr<const SemanticValidationPlan> validationPlan,
    const std::unordered_set<std::string> *lazyStdlibModuleKeys)
    : state_(program,
             entryPath,
             defaultEffects,
             entryDefaultEffects,
             validationPlan ? std::move(validationPlan)
                            : std::make_shared<SemanticValidationPlan>(
                                  buildSemanticValidationPlan(program, entryPath)),
             lazyStdlibModuleKeys,
             benchmarkSemanticDefinitionValidationWorkerCount,
             benchmarkSemanticPhaseCountersEnabled,
             !benchmarkSemanticDisableMethodTargetMemoization,
             std::getenv("PRIMEC_BENCHMARK_DISABLE_STRUCT_RETURN_MEMOIZATION") == nullptr,
             !benchmarkSemanticDisableGraphLocalAutoDependencyScratchPmr),
      diagnostics_(error, diagnosticInfo, collectDiagnostics),
      effectChecker_(EffectCheckerHost{
          state_.program,
          state_.defMap,
          state_.paramsByDef,
          state_.structNames,
          [this](const Expr &expr) { return nameResolver_.resolveCalleePath(expr); },
          [this](const Expr &expr, std::string message) {
            return diagnostics_.failExprDiagnostic(expr, std::move(message));
          },
          [this](const Definition &def, std::string message) {
            return diagnostics_.failDefinitionDiagnostic(def, std::move(message));
          },
          [this](const Execution &exec, std::string message) {
            return diagnostics_.failExecutionDiagnostic(exec, std::move(message));
          },
          [this](std::string message) {
            return diagnostics_.failUncontextualizedDiagnostic(std::move(message));
          },
      }),
      nameResolver_(
          state_,
          diagnostics_,
          NameResolverHost{
              [this](const Expr &expr,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals) {
                return typeChecker_.inference().inferExprReturnKind(expr, params, locals);
              },
              [this](const Expr &expr,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals) {
                return typeChecker_.inference().inferStructReturnPath(expr, params, locals);
              },
              [this](const Definition &def, BindingInfo &bindingOut) {
                return typeChecker_.inference().inferDefinitionReturnBinding(def, bindingOut);
              },
              [this](const Expr &expr,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     std::string &typeTextOut) {
                return typeChecker_.inference().inferQueryExprTypeText(
                    expr, params, locals, typeTextOut);
              },
              [this](const Expr &initializer,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     BindingInfo &bindingOut,
                     const Expr *bindingExpr) {
                return typeChecker_.inference().inferBindingTypeFromInitializer(
                    initializer, params, locals, bindingOut, bindingExpr);
              },
              [this](const Expr &initializer,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     BindingInfo &bindingOut,
                     const Expr *bindingExpr) {
                return typeChecker_.inference().inferCallInitializerBinding(
                    initializer, params, locals, bindingOut, bindingExpr);
              },
              [this](const std::string &resolvedPath, BindingInfo &bindingOut) {
                return typeChecker_.inference().inferResolvedDirectCallBindingType(resolvedPath,
                                                                                   bindingOut);
              },
              [this](const Definition &def) {
                return typeChecker_.inference().ensureDefinitionReturnKindReady(def);
              },
              [this]() { return !typeChecker_.inference().queryTypeInferenceExprStackEmpty(); },
              [this](const Definition &structDef, const Expr &fieldStmt, BindingInfo &bindingOut) {
                return typeChecker_.inference().resolveStructFieldBinding(
                    structDef, fieldStmt, bindingOut);
              },
              [this](const Expr &expr,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     ResultTypeInfo &out) {
                return typeChecker_.inference().resolveResultTypeForExpr(expr, params, locals, out);
              },
              [this](const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     const Expr &storage,
                     BindingInfo &bindingOut,
                     bool &resolvedOut) {
                return typeChecker_.inference().resolveUninitializedStorageBinding(
                    params, locals, storage, bindingOut, resolvedOut);
              },
              [this](const Expr &initializer, BindingInfo &bindingOut) {
                return typeChecker_.exprs().inferExplicitSumConstructorBinding(initializer,
                                                                               bindingOut);
              },
              [this](const Expr &expr) {
                return typeChecker_.exprs().isStructConstructorValueExpr(expr);
              },
              [this](const std::string &name) {
                return typeChecker_.statements().isEntryArgsName(name);
              },
              [this](const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     const Expr &expr,
                     const std::string &builtinName,
                     std::string &helperPathOut) {
                return typeChecker_.exprs().resolveReflectedStructEqualityHelperPath(
                    params, locals, expr, builtinName, helperPathOut);
              },
              [this](const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     const Expr &expr) {
                return typeChecker_.exprs().validateExpr(params, locals, expr);
              },
          }),
      borrowChecker_(BorrowCheckerHost{
          state_.defMap,
          state_.paramsByDef,
          state_.structNames,
          state_.sumNames,
          nameResolver_.importAliases(),
          [this](const Expr &expr) { return nameResolver_.resolveCalleePath(expr); },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &expr,
                 const std::string &candidatePath) {
            return nameResolver_.resolveExprConcreteCallPath(params, locals, expr, candidatePath);
          },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const std::string &callNamespacePrefix,
                 const Expr &receiver,
                 const std::string &methodName,
                 std::string &resolvedOut,
                 bool &isBuiltinOut) {
            return nameResolver_.resolveMethodTarget(params,
                                                     locals,
                                                     callNamespacePrefix,
                                                     receiver,
                                                     methodName,
                                                     resolvedOut,
                                                     isBuiltinOut);
          },
          [this](std::string_view path) { return nameResolver_.hasDefinitionFamilyPath(path); },
          [this](const Definition &structDef, const Expr &fieldStmt, BindingInfo &bindingOut) {
            return typeChecker_.inference().resolveStructFieldBinding(
                structDef, fieldStmt, bindingOut);
          },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &receiver,
                 const std::string &fieldName,
                 BindingInfo &bindingOut) {
            return nameResolver_.resolveStructFieldBinding(
                params, locals, receiver, fieldName, bindingOut);
          },
          [this](const std::string &typeText, const std::string &namespacePrefix) {
            return nameResolver_.resolveSumDefinitionForTypeText(typeText, namespacePrefix);
          },
          [this](const Expr &expr,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals) {
            return typeChecker_.inference().inferStructReturnPath(expr, params, locals);
          },
          [this](const Expr &expr,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 std::string &typeTextOut) {
            return typeChecker_.inference().inferQueryExprTypeText(
                expr, params, locals, typeTextOut);
          },
          [this](const Expr &initializer,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 BindingInfo &bindingOut) {
            return typeChecker_.inference().inferCallInitializerBinding(
                initializer, params, locals, bindingOut);
          },
          [this](const Definition &def, BindingInfo &bindingOut) {
            return typeChecker_.inference().inferDefinitionReturnBinding(def, bindingOut);
          },
          [this](const Expr &expr,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals) {
            return typeChecker_.inference().inferExprReturnKind(expr, params, locals);
          },
          [](ReturnKind kind) { return typeNameForReturnKind(kind); },
          [](const BindingInfo &binding) { return expectedBindingTypeText(binding); },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &value,
                 const std::string &expectedTypeText) {
            return typeChecker_.exprs().valueTypeMismatch(params, locals, value, expectedTypeText);
          },
          [this](const std::string &typePath) {
            return nameResolver_.normalizeCollectionTypePath(typePath);
          },
          [this](const std::string &left,
                 const std::string &right,
                 const std::string &namespacePrefix) {
            return typeChecker_.inference().errorTypesMatch(left, right, namespacePrefix);
          },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &expr,
                 const std::vector<Expr> *enclosingStatements,
                 size_t statementIndex) {
            return typeChecker_.exprs().validateExpr(
                params, locals, expr, enclosingStatements, statementIndex);
          },
          [this](const Expr &candidate, std::string &nameOut) {
            return nameResolver_.getVectorMutatorHelperName(candidate, nameOut);
          },
          [this](const Expr &expr, bool allowAnyName) {
            return nameResolver_.getEnvelopeValueExpr(expr, allowAnyName);
          },
          [](const Expr &expr) { return getIfBlockEnvelopeValueExpr(expr); },
          [this](const std::unordered_map<std::string, BindingInfo> &locals,
                 const std::string &name) {
            size_t depth = 0;
            size_t declaredDepth = 0;
            for (const LocalBindingScope *scope : state_.activeLocalBindingScopes) {
              if (&scope->locals != &locals) {
                continue;
              }
              ++depth;
              for (const std::string &inserted : scope->insertedNames) {
                if (inserted == name) {
                  declaredDepth = depth;
                }
              }
            }
            return declaredDepth;
          },
          [this](const std::function<bool()> &fn) {
            return diagnostics_.runWithPreservedDiagnostic(fn);
          },
          [this](const std::string &effect) {
            return effectChecker_.requireEffect(
                effect,
                EffectCallerContext{
                    state_.currentValidationState.context.activeEffects,
                    state_.currentValidationState.context.definitionPath,
                    diagnostics_.currentDefinition(),
                    diagnostics_.currentExecution(),
                });
          },
          [this](std::string_view definitionPath, const Expr &expr, bool isWrite) {
            noteVectorElementPlaces(
                std::string(definitionPath), expr, isWrite, state_.vectorElementPlaceSites);
          },
          [this](const Expr &expr, std::string message) {
            return diagnostics_.failExprDiagnostic(expr, std::move(message));
          },
          [this](const Definition &def, std::string message) {
            return diagnostics_.failDefinitionDiagnostic(def, std::move(message));
          },
          [this](std::string message) {
            return diagnostics_.failUncontextualizedDiagnostic(std::move(message));
          },
      }),
      typeChecker_(
          state_,
          diagnostics_,
          nameResolver_,
          effectChecker_,
          borrowChecker_,
          [this](const DefinitionPartitionChunk &chunk,
                 SemanticDefinitionWorkerResultBundle &result) {
            const auto partitionKey = chunk.partitionKey;
            const std::size_t stableOrderOffset = chunk.stableOrderOffset;
            const std::size_t stableOrderCount = chunk.stableOrderCount;
            result.partitionKey = partitionKey;
            const bool collectDiagnostics = diagnostics_.shouldCollectStructuredDiagnostics();
            SemanticsValidator worker(state_.program,
                                      state_.entryPath,
                                      result.error,
                                      state_.defaultEffects,
                                      state_.entryDefaultEffects,
                                      collectDiagnostics ? &result.diagnostics : nullptr,
                                      collectDiagnostics,
                                      1,
                                      state_.benchmarkSemanticPhaseCountersEnabled,
                                      false,
                                      false,
                                      false,
                                      !state_.benchmarkGraphLocalAutoDependencyScratchPmrEnabled,
                                      state_.validationPlan);
            result.ok = worker.typeChecker_.runDefinitionValidationWorkerChunk(stableOrderOffset,
                                                                               stableOrderCount);
            result.counters = worker.validationCounters();
            result.vectorElementPlaceSites = worker.vectorElementPlaceSites();
            result.proofSites = worker.proofSites();
            result.operatorRewriteDemand = worker.operatorRewriteDemand();
            result.effectDemands = worker.effectDemands();
            if (result.ok) {
              worker.typeChecker_.collectDefinitionPublicationFactsForStableRange(
                  stableOrderOffset, stableOrderCount, result.publicationFacts);
              SymbolInterner publicationStringInterner;
              appendSemanticPublicationStringOrigins(publicationStringInterner,
                                                     state_.program,
                                                     state_.validationPlan->definitionPrepass,
                                                     result.publicationFacts.callableSummaries,
                                                     result.publicationFacts.onErrorFacts);
              result.publicationStringSnapshot =
                  publicationStringInterner.snapshotForWorker(partitionKey);
            }
            return result.ok;
          }) {
  if (benchmarkSemanticGraphLocalAutoLegacyKeyShadow ||
      benchmarkSemanticGraphLocalAutoLegacySideChannelShadow) {
    typeChecker_.inference().setGraphLocalAutoBenchmarkShadow(
        std::make_unique<GraphLocalAutoBenchmarkShadow>(
            benchmarkSemanticGraphLocalAutoLegacyKeyShadow,
            benchmarkSemanticGraphLocalAutoLegacySideChannelShadow));
  }
}

bool SemanticsValidator::run() {
  return typeChecker_.runPasses();
}

std::vector<SemanticsValidator::ReturnResolutionSnapshotEntry>
SemanticsValidator::returnResolutionSnapshotForTesting() const {
  return typeChecker_.returnResolutionSnapshotForTesting();
}

std::vector<LocalAutoBindingSnapshotEntry>
SemanticsValidator::localAutoBindingSnapshotForTesting() const {
  return typeChecker_.localAutoBindingSnapshotForTesting();
}

std::vector<SemanticsValidator::CallBindingSnapshotEntry>
SemanticsValidator::callBindingSnapshotForTesting() {
  return typeChecker_.callBindingSnapshotForTesting();
}

std::vector<CollectedDirectCallTargetEntry>
SemanticsValidator::takeCollectedDirectCallTargetsForSemanticProduct() {
  return typeChecker_.takeCollectedDirectCallTargetsForSemanticProduct();
}

std::vector<CollectedMethodCallTargetEntry>
SemanticsValidator::takeCollectedMethodCallTargetsForSemanticProduct() {
  return typeChecker_.takeCollectedMethodCallTargetsForSemanticProduct();
}

std::vector<CollectedBridgePathChoiceEntry>
SemanticsValidator::takeCollectedBridgePathChoicesForSemanticProduct() {
  return typeChecker_.takeCollectedBridgePathChoicesForSemanticProduct();
}

std::vector<CollectedCallableSummaryEntry>
SemanticsValidator::takeCollectedCallableSummariesForSemanticProduct() {
  return typeChecker_.takeCollectedCallableSummariesForSemanticProduct();
}

SemanticPublicationSurface SemanticsValidator::takeSemanticPublicationSurfaceForSemanticProduct(
    const SemanticProductBuildConfig *buildConfig) {
  return typeChecker_.takeSemanticPublicationSurfaceForSemanticProduct(buildConfig);
}

void SemanticsValidator::invalidatePilotRoutingSemanticCollectors() {
  typeChecker_.invalidatePilotRoutingSemanticCollectors();
}

void SemanticsValidator::invalidatePostMutationAstCaches() {
  typeChecker_.invalidatePostMutationAstCaches();
}

void SemanticsValidator::releaseTransientSnapshotCaches() {
  typeChecker_.releaseTransientSnapshotCaches();
}

std::vector<TypeMetadataSnapshotEntry>
SemanticsValidator::typeMetadataSnapshotForSemanticProduct() const {
  return typeChecker_.typeMetadataSnapshotForSemanticProduct();
}

std::vector<StructFieldMetadataSnapshotEntry>
SemanticsValidator::structFieldMetadataSnapshotForSemanticProduct() {
  return typeChecker_.structFieldMetadataSnapshotForSemanticProduct();
}

std::vector<SumTypeMetadataSnapshotEntry>
SemanticsValidator::sumTypeMetadataSnapshotForSemanticProduct() const {
  return typeChecker_.sumTypeMetadataSnapshotForSemanticProduct();
}

std::vector<SumVariantMetadataSnapshotEntry>
SemanticsValidator::sumVariantMetadataSnapshotForSemanticProduct() const {
  return typeChecker_.sumVariantMetadataSnapshotForSemanticProduct();
}

std::vector<BindingFactSnapshotEntry> SemanticsValidator::bindingFactSnapshotForSemanticProduct() {
  return typeChecker_.bindingFactSnapshotForSemanticProduct();
}

std::vector<ArrayExtentFactSnapshotEntry>
SemanticsValidator::arrayExtentFactSnapshotForSemanticProduct() {
  return typeChecker_.arrayExtentFactSnapshotForSemanticProduct();
}

std::vector<ReturnFactSnapshotEntry> SemanticsValidator::returnFactSnapshotForSemanticProduct() {
  return typeChecker_.returnFactSnapshotForSemanticProduct();
}

std::vector<LocalAutoBindingSnapshotEntry>
SemanticsValidator::localAutoFactSnapshotForSemanticProduct() const {
  return typeChecker_.localAutoFactSnapshotForSemanticProduct();
}

std::vector<QueryFactSnapshotEntry> SemanticsValidator::queryFactSnapshotForSemanticProduct() {
  return typeChecker_.queryFactSnapshotForSemanticProduct();
}

std::vector<TryValueSnapshotEntry> SemanticsValidator::tryFactSnapshotForSemanticProduct() {
  return typeChecker_.tryFactSnapshotForSemanticProduct();
}

std::vector<OnErrorSnapshotEntry> SemanticsValidator::onErrorFactSnapshotForSemanticProduct() {
  return typeChecker_.onErrorFactSnapshotForSemanticProduct();
}

} // namespace primec::semantics
