#include "SemanticsValidator.h"
#include "StdlibCollectionSurfaceHelpers.h"
#include "SemanticsValidatorExprCaptureSplitStep.h"

#include "primec/frontend/Lexer.h"
#include "primec/frontend/Parser.h"

#include "primec/support/BenchmarkSink.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <functional>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string_view>
#include <unordered_map>
#include <utility>

#if defined(__APPLE__)
#include <mach/mach.h>
#include <malloc/malloc.h>
#elif defined(__linux__)
#include <unistd.h>
#if defined(__GLIBC__)
#include <malloc.h>
#endif
#endif

namespace primec::semantics {

namespace {

bool isSlashlessKeyValueHelperName(std::string_view name) {
  std::string normalizedName(name);
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  return metadataBackedKeyValueHelperMethodName(normalizedName) != normalizedName;
}

uint64_t captureCurrentResidentBytes() {
#if defined(__APPLE__)
  mach_task_basic_info info{};
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(mach_task_self(),
                MACH_TASK_BASIC_INFO,
                reinterpret_cast<task_info_t>(&info),
                &count) == KERN_SUCCESS) {
    return static_cast<uint64_t>(info.resident_size);
  }
  return 0;
#elif defined(__linux__)
  std::ifstream statm("/proc/self/statm");
  uint64_t pages = 0;
  uint64_t residentPages = 0;
  if (!(statm >> pages >> residentPages)) {
    return 0;
  }
  const long pageSize = sysconf(_SC_PAGESIZE);
  if (pageSize <= 0) {
    return 0;
  }
  return residentPages * static_cast<uint64_t>(pageSize);
#else
  return 0;
#endif
}

uint64_t captureCurrentAllocatedBytes() {
#if defined(__APPLE__)
  malloc_statistics_t stats{};
  malloc_zone_statistics(nullptr, &stats);
  return static_cast<uint64_t>(stats.size_in_use);
#elif defined(__linux__) && defined(__GLIBC__)
  const struct mallinfo2 info = mallinfo2();
  return info.uordblks > 0 ? static_cast<uint64_t>(info.uordblks) : 0;
#else
  return 0;
#endif
}

} // namespace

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
    : program_(program), entryPath_(entryPath), error_(error), defaultEffects_(defaultEffects),
      entryDefaultEffects_(entryDefaultEffects), validationPlan_(std::move(validationPlan)),
      resultSink_(error, diagnosticInfo, collectDiagnostics),
      benchmarkSemanticDefinitionValidationWorkerCount_(
          benchmarkSemanticDefinitionValidationWorkerCount),
      benchmarkSemanticPhaseCountersEnabled_(benchmarkSemanticPhaseCountersEnabled),
      methodTargetMemoizationEnabled_(!benchmarkSemanticDisableMethodTargetMemoization),
      benchmarkGraphLocalAutoDependencyScratchPmrEnabled_(
          !benchmarkSemanticDisableGraphLocalAutoDependencyScratchPmr),
      lazyStdlibModuleKeys_(lazyStdlibModuleKeys),
      effectChecker_(EffectCheckerHost{
          program_,
          defMap_,
          paramsByDef_,
          structNames_,
          [this](const Expr &expr) { return resolveCalleePath(expr); },
          [this](const Expr &expr, std::string message) {
            return failExprDiagnostic(expr, std::move(message));
          },
          [this](const Definition &def, std::string message) {
            return failDefinitionDiagnostic(def, std::move(message));
          },
          [this](const Execution &exec, std::string message) {
            return failExecutionDiagnostic(exec, std::move(message));
          },
          [this](std::string message) {
            return failUncontextualizedDiagnostic(std::move(message));
          },
      }),
      borrowChecker_(BorrowCheckerHost{
          defMap_,
          paramsByDef_,
          structNames_,
          sumNames_,
          importAliases_,
          [this](const Expr &expr) { return resolveCalleePath(expr); },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &expr,
                 const std::string &candidatePath) {
            return resolveExprConcreteCallPath(params, locals, expr, candidatePath);
          },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const std::string &callNamespacePrefix,
                 const Expr &receiver,
                 const std::string &methodName,
                 std::string &resolvedOut,
                 bool &isBuiltinOut) {
            return resolveMethodTarget(params,
                                       locals,
                                       callNamespacePrefix,
                                       receiver,
                                       methodName,
                                       resolvedOut,
                                       isBuiltinOut);
          },
          [this](std::string_view path) { return hasDefinitionFamilyPath(path); },
          [this](const Definition &structDef, const Expr &fieldStmt, BindingInfo &bindingOut) {
            return resolveStructFieldBinding(structDef, fieldStmt, bindingOut);
          },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &receiver,
                 const std::string &fieldName,
                 BindingInfo &bindingOut) {
            return resolveStructFieldBinding(params, locals, receiver, fieldName, bindingOut);
          },
          [this](const std::string &typeText, const std::string &namespacePrefix) {
            return resolveSumDefinitionForTypeText(typeText, namespacePrefix);
          },
          [this](const Expr &expr,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals) {
            return inferStructReturnPath(expr, params, locals);
          },
          [this](const Expr &expr,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 std::string &typeTextOut) {
            return inferQueryExprTypeText(expr, params, locals, typeTextOut);
          },
          [this](const Expr &initializer,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 BindingInfo &bindingOut) {
            return inferCallInitializerBinding(initializer, params, locals, bindingOut);
          },
          [this](const Definition &def, BindingInfo &bindingOut) {
            return inferDefinitionReturnBinding(def, bindingOut);
          },
          [this](const Expr &expr,
                 const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals) {
            return inferExprReturnKind(expr, params, locals);
          },
          [this](ReturnKind kind) { return typeNameForReturnKind(kind); },
          [this](const BindingInfo &binding) { return expectedBindingTypeText(binding); },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &value,
                 const std::string &expectedTypeText) {
            return valueTypeMismatch(params, locals, value, expectedTypeText);
          },
          [this](const std::string &typePath) { return normalizeCollectionTypePath(typePath); },
          [this](const std::string &left,
                 const std::string &right,
                 const std::string &namespacePrefix) {
            return errorTypesMatch(left, right, namespacePrefix);
          },
          [this](const std::vector<ParameterInfo> &params,
                 const std::unordered_map<std::string, BindingInfo> &locals,
                 const Expr &expr,
                 const std::vector<Expr> *enclosingStatements,
                 size_t statementIndex) {
            return validateExpr(params, locals, expr, enclosingStatements, statementIndex);
          },
          [this](const Expr &candidate, std::string &nameOut) {
            return getVectorMutatorHelperName(candidate, nameOut);
          },
          [this](const Expr &expr, bool allowAnyName) {
            return getEnvelopeValueExpr(expr, allowAnyName);
          },
          [this](const Expr &expr) { return getIfBlockEnvelopeValueExpr(expr); },
          [this](const std::unordered_map<std::string, BindingInfo> &locals,
                 const std::string &name) {
            size_t depth = 0;
            size_t declaredDepth = 0;
            for (const LocalBindingScope *scope : activeLocalBindingScopes_) {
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
          [this](const std::function<bool()> &fn) { return runWithPreservedDiagnostic(fn); },
          [this](const std::string &effect) {
            return effectChecker_.requireEffect(effect, effectCallerContext());
          },
          [this](std::string_view definitionPath, const Expr &expr, bool isWrite) {
            noteVectorElementPlaces(
                std::string(definitionPath), expr, isWrite, vectorElementPlaceSites_);
          },
          [this](const Expr &expr, std::string message) {
            return failExprDiagnostic(expr, std::move(message));
          },
          [this](const Definition &def, std::string message) {
            return failDefinitionDiagnostic(def, std::move(message));
          },
          [this](std::string message) {
            return failUncontextualizedDiagnostic(std::move(message));
          },
      }) {
  if (!validationPlan_) {
    validationPlan_ =
        std::make_shared<SemanticValidationPlan>(
            buildSemanticValidationPlan(program_, entryPath_));
  }
  resultSink_.reset();
  if (benchmarkSemanticGraphLocalAutoLegacyKeyShadow ||
      benchmarkSemanticGraphLocalAutoLegacySideChannelShadow) {
    graphLocalAutoBenchmarkShadow_ = std::make_unique<GraphLocalAutoBenchmarkShadow>(
        benchmarkSemanticGraphLocalAutoLegacyKeyShadow,
        benchmarkSemanticGraphLocalAutoLegacySideChannelShadow);
  }
  auto registerMathImport = [&](const std::string &importPath) {
    if (importPath == "/std/math/*") {
      mathImportAll_ = true;
      return;
    }
    if (importPath.rfind("/std/math/", 0) == 0 && importPath.size() > 10) {
      std::string name = importPath.substr(10);
      if (name.find('/') == std::string::npos && name != "*") {
        mathImports_.insert(std::move(name));
      }
    }
  };
  for (const auto &importPath : validationPlan_->imports.sourceImportPaths) {
    registerMathImport(importPath);
  }
  for (const auto &importPath : validationPlan_->imports.programImportPaths) {
    registerMathImport(importPath);
  }
  if (std::getenv("PRIMEC_BENCHMARK_DISABLE_STRUCT_RETURN_MEMOIZATION") !=
      nullptr) {
    structReturnMemoizationEnabled_ = false;
  }
}

InferredEffects SemanticsValidator::inferredEffects() const {
  return effectChecker_.inferredEffects();
}

void SemanticsValidator::observeCallVisited() {
  if (!benchmarkSemanticPhaseCountersEnabled_) {
    return;
  }
  ++validationCounters_.callsVisited;
}

void SemanticsValidator::observeLocalMapSize(std::size_t size) {
  if (!benchmarkSemanticPhaseCountersEnabled_) {
    return;
  }
  validationCounters_.peakLocalMapSize =
      std::max<uint64_t>(validationCounters_.peakLocalMapSize,
                         static_cast<uint64_t>(size));
}

void SemanticsValidator::insertLocalBinding(
    std::unordered_map<std::string, BindingInfo> &locals,
    const std::string &name,
    BindingInfo info) {
  auto [it, inserted] = locals.emplace(name, std::move(info));
  if (!inserted) {
    return;
  }
  bumpLocalBindingMemoRevision(&locals);
  if (currentValidationState_.borrowState.taskHandleRecordingSuppressionDepth == 0) {
    borrowChecker_.recordTaskHandleBinding(name, it->second, currentValidationState_.borrowState);
  }
  if (activeLocalBindingScopes_.empty()) {
    return;
  }
  for (auto scopeIt = activeLocalBindingScopes_.rbegin();
       scopeIt != activeLocalBindingScopes_.rend();
       ++scopeIt) {
    if (&((*scopeIt)->locals) != &locals) {
      continue;
    }
    (*scopeIt)->insertedNames.push_back(it->first);
    return;
  }
}

uint64_t SemanticsValidator::currentLocalBindingMemoRevision(const void *localsIdentity) const {
  if (localsIdentity == nullptr) {
    return 0;
  }
  const auto it = localBindingMemoRevisionByIdentity_.find(localsIdentity);
  if (it == localBindingMemoRevisionByIdentity_.end()) {
    return 0;
  }
  return it->second;
}

void SemanticsValidator::bumpLocalBindingMemoRevision(const void *localsIdentity) {
  if (localsIdentity == nullptr) {
    return;
  }
  auto [it, inserted] = localBindingMemoRevisionByIdentity_.try_emplace(localsIdentity, 1);
  if (!inserted) {
    ++it->second;
  }
}

std::string SemanticsValidator::formatUnknownCallTarget(const Expr &expr) const {
  if (!isSlashlessKeyValueHelperName(expr.name)) {
    if (expr.sourceIsMethodCall && expr.name.find('/') != std::string::npos) {
      return expr.name.substr(expr.name.find_last_of('/') + 1);
    }
    return expr.name;
  }
  const std::string resolved = resolveCalleePath(expr);
  return resolved.empty() ? expr.name : resolved;
}

std::string SemanticsValidator::diagnosticCallTargetPath(const std::string &path) const {
  if (path.empty()) {
    return path;
  }
  const std::string keyValueHelperName = metadataBackedKeyValueHelperMethodName(path);
  const size_t keyValueTemplateSuffix = keyValueHelperName.find("__t");
  if (keyValueTemplateSuffix != std::string::npos &&
      keyValueHelperName.substr(0, keyValueTemplateSuffix) == "count") {
    const std::string canonicalKeyValueCount =
        metadataBackedCanonicalKeyValueHelperPath("count");
    if (!canonicalKeyValueCount.empty()) {
      return canonicalKeyValueCount;
    }
  }
  const size_t lastSlash = path.find_last_of('/');
  const size_t nameStart = lastSlash == std::string::npos ? 0 : lastSlash + 1;
  const size_t suffix = path.find("__t", nameStart);
  if (suffix == std::string::npos) {
    return path;
  }
  const std::string basePath = path.substr(0, suffix);
  auto it = defMap_.find(basePath);
  if (it == defMap_.end() || it->second == nullptr || it->second->templateArgs.empty()) {
    return path;
  }
  return basePath;
}

void SemanticsValidator::releaseTransientSnapshotCaches() {
  queryFactSnapshotCacheValid_ = false;
  tryValueSnapshotCacheValid_ = false;
  callBindingSnapshotCacheValid_ = false;

  std::vector<QueryFactSnapshotEntry>().swap(queryFactSnapshotCache_);
  std::vector<TryValueSnapshotEntry>().swap(tryValueSnapshotCache_);
  std::vector<CallBindingSnapshotEntry>().swap(callBindingSnapshotCache_);

  callTargetResolutionScratch_.resetArena();

  inferExprReturnKindMemo_.clear();
  inferExprReturnKindMemo_.rehash(0);
  inferStructReturnMemo_.clear();
  inferStructReturnMemo_.rehash(0);
  structFieldReturnKindMemo_.clear();
  structFieldReturnKindMemo_.rehash(0);
  localBindingMemoRevisionByIdentity_.clear();
  localBindingMemoRevisionByIdentity_.rehash(0);
}

void SemanticsValidator::invalidatePilotRoutingSemanticCollectors() {
  pilotRoutingSemanticCollectorsValid_ = false;
  mergedWorkerPublicationFactSemanticNodeIdsCurrent_ = false;
  std::vector<CollectedDirectCallTargetEntry>().swap(collectedDirectCallTargets_);
  std::vector<CollectedMethodCallTargetEntry>().swap(collectedMethodCallTargets_);
  std::vector<CollectedBridgePathChoiceEntry>().swap(collectedBridgePathChoices_);
  std::vector<CollectedCallableSummaryEntry>().swap(collectedCallableSummaries_);
  callTargetResolutionScratch_.resetArena();
}

void SemanticsValidator::invalidatePostMutationAstCaches() {
  for (const Definition &def : program_.definitions) {
    auto paramsIt = paramsByDef_.find(def.fullPath);
    if (paramsIt == paramsByDef_.end()) {
      continue;
    }
    const std::vector<ParameterInfo> &oldParams = paramsIt->second;
    std::vector<ParameterInfo> rebuilt;
    rebuilt.reserve(def.parameters.size() + 1);
    const bool hasExplicitThisParam =
        std::any_of(def.parameters.begin(), def.parameters.end(), [](const Expr &param) {
          return param.name == "this";
        });
    if (!hasExplicitThisParam && !oldParams.empty() && oldParams.front().name == "this") {
      rebuilt.push_back(oldParams.front());
      rebuilt.back().defaultExpr = nullptr;
    }
    for (const Expr &param : def.parameters) {
      const auto matchIt =
          std::find_if(oldParams.begin(), oldParams.end(), [&](const ParameterInfo &info) {
            return info.name == param.name;
          });
      if (matchIt != oldParams.end()) {
        ParameterInfo info = *matchIt;
        info.defaultExpr = param.args.size() == 1 ? &param.args.front() : nullptr;
        rebuilt.push_back(std::move(info));
      } else {
        ParameterInfo info;
        info.name = param.name;
        info.defaultExpr = param.args.size() == 1 ? &param.args.front() : nullptr;
        rebuilt.push_back(std::move(info));
      }
    }
    paramsIt->second = std::move(rebuilt);
  }

  releaseTransientSnapshotCaches();
  returnBindingMemo_.clear();
  returnBindingMemo_.rehash(0);
  queryTextMemo_.clear();
  queryTextMemo_.rehash(0);
  callSnapshotMemo_.clear();
  callSnapshotMemo_.rehash(0);
  queryTypeInferenceExprStack_.clear();
  queryTypeInferenceDefinitionStack_.clear();
  onErrorSnapshotFactCacheValid_ = false;
  onErrorSnapshotCache_.clear();
  currentExprContext_ = nullptr;
  currentDefinitionContext_ = nullptr;
  currentExecutionContext_ = nullptr;
  BorrowChecker::resetTransientState(currentValidationState_.borrowState);
  invalidatePilotRoutingSemanticCollectors();
}

bool SemanticsValidator::run() {
  const bool benchmarkDumpValidatorState =
      std::getenv("PRIMEC_BENCHMARK_SEMANTIC_VALIDATOR_STATE") != nullptr;
  auto dumpValidatorState = [&](const char *stageName) {
    if (!benchmarkDumpValidatorState) {
      return;
    }
    const size_t legacyBindingCount = graphLocalAutoBenchmarkShadow_ == nullptr
                                          ? 0
                                          : graphLocalAutoBenchmarkShadow_->legacyBindingCount();
    const size_t legacyBindingBucketCount =
        graphLocalAutoBenchmarkShadow_ == nullptr
            ? 0
            : graphLocalAutoBenchmarkShadow_->legacyBindingBucketCount();
    const size_t legacyQueryCount = graphLocalAutoBenchmarkShadow_ == nullptr
                                        ? 0
                                        : graphLocalAutoBenchmarkShadow_->legacyQueryCount();
    const size_t legacyQueryBucketCount =
        graphLocalAutoBenchmarkShadow_ == nullptr
            ? 0
            : graphLocalAutoBenchmarkShadow_->legacyQueryBucketCount();
    const size_t legacyTryCount = graphLocalAutoBenchmarkShadow_ == nullptr
                                      ? 0
                                      : graphLocalAutoBenchmarkShadow_->legacyTryCount();
    const size_t legacyTryBucketCount =
        graphLocalAutoBenchmarkShadow_ == nullptr
            ? 0
            : graphLocalAutoBenchmarkShadow_->legacyTryBucketCount();
    size_t parameterCount = 0;
    for (const auto &entry : paramsByDef_) {
      parameterCount += entry.second.size();
    }
    std::ostringstream line;
    line << "[benchmark-semantic-validator-state] {\"stage\":\"" << stageName
         << "\",\"definitions\":" << defMap_.size()
         << ",\"definition_buckets\":" << defMap_.bucket_count()
         << ",\"structs\":" << structNames_.size()
         << ",\"struct_buckets\":" << structNames_.bucket_count()
         << ",\"params_by_def\":" << paramsByDef_.size()
         << ",\"params_by_def_buckets\":" << paramsByDef_.bucket_count()
         << ",\"params_total\":" << parameterCount << ",\"return_kinds\":" << returnKinds_.size()
         << ",\"return_kind_buckets\":" << returnKinds_.bucket_count()
         << ",\"return_structs\":" << returnStructs_.size()
         << ",\"return_struct_buckets\":" << returnStructs_.bucket_count()
         << ",\"return_bindings\":" << returnBindings_.size()
         << ",\"return_binding_buckets\":" << returnBindings_.bucket_count()
         << ",\"graph_local_auto_scope_paths\":" << graphLocalAutoScopePathInterner_.size()
         << ",\"graph_local_auto_facts\":" << graphLocalAutoFacts_.size()
         << ",\"graph_local_auto_fact_buckets\":" << graphLocalAutoFacts_.bucket_count()
         << ",\"graph_local_auto_legacy_binding\":" << legacyBindingCount
         << ",\"graph_local_auto_legacy_binding_buckets\":" << legacyBindingBucketCount
         << ",\"graph_local_auto_legacy_query\":" << legacyQueryCount
         << ",\"graph_local_auto_legacy_query_buckets\":" << legacyQueryBucketCount
         << ",\"graph_local_auto_legacy_try\":" << legacyTryCount
         << ",\"graph_local_auto_legacy_try_buckets\":" << legacyTryBucketCount
         << ",\"query_fact_snapshot_cache\":" << queryFactSnapshotCache_.size()
         << ",\"try_value_snapshot_cache\":" << tryValueSnapshotCache_.size()
         << ",\"call_binding_snapshot_cache\":" << callBindingSnapshotCache_.size()
         << ",\"pilot_routing_direct_call_collectors\":" << collectedDirectCallTargets_.size()
         << ",\"pilot_routing_method_call_collectors\":" << collectedMethodCallTargets_.size()
         << ",\"pilot_routing_bridge_collectors\":" << collectedBridgePathChoices_.size()
         << ",\"pilot_routing_callable_collectors\":" << collectedCallableSummaries_.size()
         << ",\"on_error_snapshot_cache\":" << onErrorSnapshotCache_.size()
         << ",\"effect_free_def_cache\":" << effectFreeDefCache_.size()
         << ",\"effect_free_def_cache_buckets\":" << effectFreeDefCache_.bucket_count()
         << ",\"effect_free_struct_cache\":" << effectFreeStructCache_.size()
         << ",\"effect_free_struct_cache_buckets\":" << effectFreeStructCache_.bucket_count()
         << ",\"import_aliases\":" << importAliases_.size()
         << ",\"import_alias_buckets\":" << importAliases_.bucket_count()
         << ",\"overload_family_paths\":" << overloadFamilyBasePaths_.size()
         << ",\"overload_family_path_buckets\":" << overloadFamilyBasePaths_.bucket_count()
         << ",\"unique_specialization_paths\":" << uniqueSpecializationPathByBase_.size()
         << ",\"unique_specialization_path_buckets\":"
         << uniqueSpecializationPathByBase_.bucket_count()
         << ",\"ambiguous_specialization_paths\":" << ambiguousSpecializationBasePaths_.size()
         << ",\"ambiguous_specialization_path_buckets\":"
         << ambiguousSpecializationBasePaths_.bucket_count()
         << ",\"default_effects\":" << effectChecker_.defaultEffectSet().size()
         << ",\"default_effect_buckets\":" << effectChecker_.defaultEffectSet().bucket_count()
         << ",\"entry_default_effects\":" << effectChecker_.entryDefaultEffectSet().size()
         << ",\"entry_default_effect_buckets\":"
         << effectChecker_.entryDefaultEffectSet().bucket_count()
         << ",\"active_effects\":" << currentValidationState_.context.activeEffects.size()
         << ",\"active_effect_buckets\":"
         << currentValidationState_.context.activeEffects.bucket_count()
         << ",\"moved_bindings\":" << currentValidationState_.borrowState.movedBindings.size()
         << ",\"moved_binding_buckets\":"
         << currentValidationState_.borrowState.movedBindings.bucket_count()
         << ",\"ended_reference_borrows\":"
         << currentValidationState_.borrowState.endedReferenceBorrows.size()
         << ",\"ended_reference_borrow_buckets\":"
         << currentValidationState_.borrowState.endedReferenceBorrows.bucket_count()
         << ",\"inference_stack\":" << inferenceStack_.size()
         << ",\"return_binding_inference_stack\":" << returnBindingInferenceStack_.size()
         << ",\"query_type_inference_definition_stack\":"
         << queryTypeInferenceDefinitionStack_.size()
         << ",\"query_type_inference_expr_stack\":" << queryTypeInferenceExprStack_.size()
         << ",\"active_local_scopes\":" << activeLocalBindingScopes_.size()
         << ",\"local_binding_memo_revisions\":" << localBindingMemoRevisionByIdentity_.size()
         << ",\"local_binding_memo_revision_buckets\":"
         << localBindingMemoRevisionByIdentity_.bucket_count()
         << ",\"expr_return_memo\":" << inferExprReturnKindMemo_.size()
         << ",\"expr_return_memo_buckets\":" << inferExprReturnKindMemo_.bucket_count()
         << ",\"struct_return_memo\":" << inferStructReturnMemo_.size()
         << ",\"struct_return_memo_buckets\":" << inferStructReturnMemo_.bucket_count()
         << ",\"call_cache_key_interner\":" << callTargetResolutionScratch_.keyInterner.size()
         << ",\"call_cache_definition_family\":"
         << callTargetResolutionScratch_.definitionFamilyPathCache.size()
         << ",\"call_cache_overload_family\":"
         << callTargetResolutionScratch_.overloadFamilyPathCache.size()
         << ",\"call_cache_overload_prefix\":"
         << callTargetResolutionScratch_.overloadFamilyPrefixCache.size()
         << ",\"call_cache_specialization_prefix\":"
         << callTargetResolutionScratch_.specializationPrefixCache.size()
         << ",\"call_cache_overload_candidate\":"
         << callTargetResolutionScratch_.overloadCandidatePathCache.size()
         << ",\"call_cache_rooted\":" << callTargetResolutionScratch_.rootedCallNamePathCache.size()
         << ",\"call_cache_namespace\":"
         << callTargetResolutionScratch_.normalizedNamespacePrefixCache.size()
         << ",\"call_cache_joined\":" << callTargetResolutionScratch_.joinedCallPathCache.size()
         << ",\"call_cache_normalized_method\":"
         << callTargetResolutionScratch_.normalizedMethodNameCache.size()
         << ",\"call_cache_explicit_removed\":"
         << callTargetResolutionScratch_.explicitRemovedMethodPathCache.size()
         << ",\"call_cache_method_memo\":"
         << callTargetResolutionScratch_.methodTargetMemoCache.size()
         << ",\"call_cache_concrete_candidates\":"
         << callTargetResolutionScratch_.concreteCallBaseCandidates.size()
         << ",\"call_cache_method_receiver_candidates\":"
         << callTargetResolutionScratch_.methodReceiverResolutionCandidates.size()
         << ",\"call_cache_receiver_alias\":"
         << callTargetResolutionScratch_.canonicalReceiverAliasPathCache.size()
         << ",\"allocated_bytes\":" << captureCurrentAllocatedBytes()
         << ",\"rss_bytes\":" << captureCurrentResidentBytes() << "}";
    primec::support::emitBenchmarkLine(line.str());
  };
  auto runStage = [&](const char *stageName, auto &&fn) {
    try {
      const bool ok = fn();
      if (!ok && error_.empty()) {
        return failUncontextualizedDiagnostic(std::string(stageName) +
                                             " failed without diagnostic");
      }
      return ok;
    } catch (...) {
      return failUncontextualizedDiagnostic(
          std::string("semantic validator exception in ") + stageName);
    }
  };
  if (shouldCollectStructuredDiagnostics() &&
      !runStage("collectDuplicateDefinitionDiagnostics",
                [&] { return collectDuplicateDefinitionDiagnostics(); })) {
    return false;
  }
  if (!runStage("buildDefinitionMaps", [&] { return buildDefinitionMaps(); })) {
    return false;
  }
  dumpValidatorState("buildDefinitionMaps");
  if (!runStage("inferUnknownReturnKinds",
                [&] { return inferUnknownReturnKinds(); })) {
    return false;
  }
  dumpValidatorState("inferUnknownReturnKinds");
  if (!runStage("validateTraitConstraints",
                [&] { return validateTraitConstraints(); })) {
    return false;
  }
  dumpValidatorState("validateTraitConstraints");
  if (!runStage("validateStructLayouts",
                [&] { return validateStructLayouts(); })) {
    return false;
  }
  dumpValidatorState("validateStructLayouts");
  if (!runStage("validateDefinitions",
                [&] { return validateDefinitions(); })) {
    return false;
  }
  dumpValidatorState("validateDefinitions");
  if (!runStage("validateExecutions",
                [&] { return validateExecutions(); })) {
    return false;
  }
  dumpValidatorState("validateExecutions");
  const bool entryOk = runStage("validateEntry", [&] { return validateEntry(); });
  if (!entryOk) {
    return false;
  }
  dumpValidatorState("validateEntry");
  // The routing facts are collected lazily by the semantic-product take*
  // functions. Collecting them here as well was wasted work in the pipeline:
  // node-id assignment runs next and invalidates them, so the product pays for
  // a second full collection (about 30% of primec time on benchmarks/json_parse).
  return true;
}

bool SemanticsValidator::allowMathBareName(const std::string &name) const {
  (void)name;
  if (name.empty() || name.find('/') != std::string::npos) {
    return false;
  }
  if (!currentValidationState_.context.definitionPath.empty()) {
    if (currentValidationState_.context.definitionPath == "/std/math" ||
        currentValidationState_.context.definitionPath.rfind("/std/math/", 0) == 0) {
      return true;
    }
    if (currentValidationState_.context.definitionPath.rfind("/std/", 0) == 0) {
      for (const auto &importPath : validationPlan_->imports.programImportPaths) {
        if (importPath == "/std/math/*") {
          return true;
        }
        if (importPath.rfind("/std/math/", 0) == 0 && importPath.size() > 10) {
          const std::string importedName = importPath.substr(10);
          if (!importedName.empty() && importedName.find('/') == std::string::npos) {
            return true;
          }
        }
      }
    }
  }
  return hasAnyMathImport();
}

bool SemanticsValidator::hasAnyMathImport() const {
  return mathImportAll_ || !mathImports_.empty();
}

bool SemanticsValidator::isEntryArgsName(const std::string &name) const {
  if (currentValidationState_.context.definitionPath != entryPath_) {
    return false;
  }
  if (entryArgsName_.empty()) {
    return false;
  }
  return name == entryArgsName_;
}

bool SemanticsValidator::isEntryArgsAccess(const Expr &expr) const {
  if (currentValidationState_.context.definitionPath != entryPath_ || entryArgsName_.empty()) {
    return false;
  }
  if (expr.kind != Expr::Kind::Call) {
    return false;
  }
  std::string accessName;
  if (!getBuiltinArrayAccessName(expr, accessName) || expr.args.size() != 2) {
    return false;
  }
  if (expr.args.front().kind != Expr::Kind::Name) {
    return false;
  }
  return expr.args.front().name == entryArgsName_;
}

bool SemanticsValidator::isEntryArgStringBinding(const std::unordered_map<std::string, BindingInfo> &locals,
                                                 const Expr &expr) const {
  if (currentValidationState_.context.definitionPath != entryPath_) {
    return false;
  }
  if (expr.kind != Expr::Kind::Name) {
    return false;
  }
  auto it = locals.find(expr.name);
  return it != locals.end() && it->second.isEntryArgString;
}

bool SemanticsValidator::parseTransformArgumentExpr(const std::string &text,
                                                    const std::string &namespacePrefix,
                                                    Expr &out) {
  auto failParseTransformArgumentExpr = [&](std::string message) -> bool {
    return failUncontextualizedDiagnostic(std::move(message));
  };
  Lexer lexer(text);
  Parser parser(lexer.tokenize());
  std::string parseError;
  if (!parser.parseExpression(out, namespacePrefix, parseError)) {
    return failParseTransformArgumentExpr(
        parseError.empty() ? "invalid transform argument expression" : parseError);
  }
  return true;
}

} // namespace primec::semantics
