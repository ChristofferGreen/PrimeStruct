#include "typecheck/TypeChecker.h"

#include "typecheck/NameResolver.h"
#include "bindings/SemanticsValidatorBindingContext.h"
#include "bindings/SemanticsValidatorBindingReferenceContext.h"
#include "primec/support/BenchmarkSink.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <sstream>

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

uint64_t captureCurrentResidentBytes() {
#if defined(__APPLE__)
  mach_task_basic_info info{};
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  if (task_info(
          mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&info), &count) ==
      KERN_SUCCESS) {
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

TypeChecker::TypeChecker(SemanticValidatorState &state,
                         SemanticDiagnostics &diagnostics,
                         NameResolver &nameResolver,
                         EffectChecker &effectChecker,
                         BorrowChecker &borrowChecker,
                         RunDefinitionWorkerFn runDefinitionWorkerFn)
    : state_(state), diagnostics_(diagnostics), nameResolver_(nameResolver),
      effectChecker_(effectChecker), borrowChecker_(borrowChecker),
      runDefinitionWorkerFn_(std::move(runDefinitionWorkerFn)),
      inference_(state_,
                 diagnostics_,
                 nameResolver_,
                 effectChecker_,
                 borrowChecker_,
                 TypeCheckerInferenceHost{
                     [this](const Expr &expr,
                            const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals) {
                       return exprs_.inferPickExprReturnKind(expr, params, locals);
                     },
                     [this](const Expr &expr,
                            const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            std::string &typeTextOut) {
                       return exprs_.inferPickExprTypeText(expr, params, locals, typeTextOut);
                     },
                     [this](const Expr &expr,
                            const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals) {
                       return exprs_.inferPickExprStructReturnPath(expr, params, locals);
                     },
                     [this](const Expr &expr,
                            const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            const std::string &namespacePrefix) {
                       return exprs_.resolvePickSumDefinitionForExpr(
                           expr, params, locals, namespacePrefix);
                     },
                     [this](const Expr &initializer, BindingInfo &bindingOut) {
                       return exprs_.inferExplicitSumConstructorBinding(initializer, bindingOut);
                     },
                     [this](const Expr &expr) { return exprs_.isStructConstructorValueExpr(expr); },
                     [this](const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            const std::string &namespacePrefix,
                            const Expr &stmt,
                            const ExprSubstitutions &substitutions,
                            const Expr &targetExpr,
                            std::string &targetOut) {
                       (void)substitutions;
                       bool handled = false;
                       BindingContext bindingCtx{
                           params,
                           const_cast<std::unordered_map<std::string, BindingInfo> &>(locals),
                           stmt,
                           namespacePrefix,
                           handled};
                       BindingReferenceContext refCtx{
                           params,
                           const_cast<std::unordered_map<std::string, BindingInfo> &>(locals),
                           stmt,
                           namespacePrefix,
                           bindingCtx,
                           targetExpr};
                       return statements_.resolvePointerTargetType(refCtx, targetExpr, targetOut);
                     },
                 }),
      exprs_(
          state_,
          diagnostics_,
          nameResolver_,
          inference_,
          effectChecker_,
          borrowChecker_,
          TypeCheckerExprHost{
              [this](const std::vector<ParameterInfo> &params,
                     std::unordered_map<std::string, BindingInfo> &locals,
                     const Expr &stmt,
                     ReturnKind returnKind,
                     bool allowReturn,
                     bool allowBindings,
                     bool *sawReturn,
                     const std::string &namespacePrefix,
                     const std::vector<Expr> *enclosingStatements,
                     size_t statementIndex,
                     bool allowCompileTimeTypeBindings) {
                return statements_.validateStatement(params,
                                                     locals,
                                                     stmt,
                                                     returnKind,
                                                     allowReturn,
                                                     allowBindings,
                                                     sawReturn,
                                                     namespacePrefix,
                                                     enclosingStatements,
                                                     statementIndex,
                                                     allowCompileTimeTypeBindings);
              },
              [this](const std::vector<ParameterInfo> &params,
                     std::unordered_map<std::string, BindingInfo> &locals,
                     const Expr &stmt,
                     bool allowBindings,
                     const std::string &namespacePrefix,
                     bool allowCompileTimeTypeBindings,
                     bool &handled) {
                return statements_.validateBindingStatement(params,
                                                            locals,
                                                            stmt,
                                                            allowBindings,
                                                            namespacePrefix,
                                                            allowCompileTimeTypeBindings,
                                                            handled);
              },
              [this](const std::string &typeName,
                     const std::string &namespacePrefix,
                     const std::vector<std::string> *definitionTemplateArgs,
                     std::unordered_set<std::string> &visitingStructs) {
                return statements_.isRelocationTrivialContainerElementType(
                    typeName, namespacePrefix, definitionTemplateArgs, visitingStructs);
              },
              [this](const BindingInfo &binding,
                     const std::string &helperName,
                     const std::string &namespacePrefix,
                     const std::vector<std::string> *definitionTemplateArgs) {
                return statements_.validateVectorIndexedRemovalHelperElementType(
                    binding, helperName, namespacePrefix, definitionTemplateArgs);
              },
              [this](const BindingInfo &binding,
                     const std::string &helperName,
                     const std::string &namespacePrefix,
                     const std::vector<std::string> *definitionTemplateArgs) {
                return statements_.validateVectorRelocationHelperElementType(
                    binding, helperName, namespacePrefix, definitionTemplateArgs);
              },
              [this](const Expr &arg,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals) {
                return statements_.isStringStatementExpr(arg, params, locals);
              },
              [this](const Expr &arg,
                     const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals) {
                return statements_.isPrintableStatementExpr(arg, params, locals);
              },
              [this](const std::string &name) { return statements_.isEntryArgsName(name); },
              [this](const Expr &expr) { return statements_.isEntryArgsAccess(expr); },
              [this](const std::unordered_map<std::string, BindingInfo> &locals, const Expr &expr) {
                return statements_.isEntryArgStringBinding(locals, expr);
              },
          }),
      statements_(
          state_, diagnostics_, nameResolver_, inference_, exprs_, effectChecker_, borrowChecker_) {
}

void TypeChecker::dumpState(const char *stageName) const {
  if (std::getenv("PRIMEC_BENCHMARK_SEMANTIC_VALIDATOR_STATE") == nullptr) {
    return;
  }
  const auto *shadow = inference_.graphLocalAutoBenchmarkShadow();
  const size_t legacyBindingCount = shadow == nullptr ? 0 : shadow->legacyBindingCount();
  const size_t legacyBindingBucketCount =
      shadow == nullptr ? 0 : shadow->legacyBindingBucketCount();
  const size_t legacyQueryCount = shadow == nullptr ? 0 : shadow->legacyQueryCount();
  const size_t legacyQueryBucketCount = shadow == nullptr ? 0 : shadow->legacyQueryBucketCount();
  const size_t legacyTryCount = shadow == nullptr ? 0 : shadow->legacyTryCount();
  const size_t legacyTryBucketCount = shadow == nullptr ? 0 : shadow->legacyTryBucketCount();
  size_t parameterCount = 0;
  for (const auto &entry : state_.paramsByDef) {
    parameterCount += entry.second.size();
  }
  const auto &scratch = nameResolver_.callTargetResolutionScratch();
  std::ostringstream line;
  line << "[benchmark-semantic-validator-state] {\"stage\":\"" << stageName
       << "\",\"definitions\":" << state_.defMap.size()
       << ",\"definition_buckets\":" << state_.defMap.bucket_count()
       << ",\"structs\":" << state_.structNames.size()
       << ",\"struct_buckets\":" << state_.structNames.bucket_count()
       << ",\"params_by_def\":" << state_.paramsByDef.size()
       << ",\"params_by_def_buckets\":" << state_.paramsByDef.bucket_count()
       << ",\"params_total\":" << parameterCount
       << ",\"return_kinds\":" << state_.returnKinds.size()
       << ",\"return_kind_buckets\":" << state_.returnKinds.bucket_count()
       << ",\"return_structs\":" << state_.returnStructs.size()
       << ",\"return_struct_buckets\":" << state_.returnStructs.bucket_count()
       << ",\"return_bindings\":" << state_.returnBindings.size()
       << ",\"return_binding_buckets\":" << state_.returnBindings.bucket_count()
       << ",\"graph_local_auto_scope_paths\":" << inference_.graphLocalAutoScopePathInternerSize()
       << ",\"graph_local_auto_facts\":" << inference_.graphLocalAutoFacts().size()
       << ",\"graph_local_auto_fact_buckets\":" << inference_.graphLocalAutoFacts().bucket_count()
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
       << ",\"effect_free_def_cache\":" << inference_.effectFreeDefCacheSize()
       << ",\"effect_free_def_cache_buckets\":" << inference_.effectFreeDefCacheBucketCount()
       << ",\"effect_free_struct_cache\":" << inference_.effectFreeStructCacheSize()
       << ",\"effect_free_struct_cache_buckets\":" << inference_.effectFreeStructCacheBucketCount()
       << ",\"import_aliases\":" << nameResolver_.importAliases().size()
       << ",\"import_alias_buckets\":" << nameResolver_.importAliases().bucket_count()
       << ",\"overload_family_paths\":" << nameResolver_.overloadFamilyBasePathCount()
       << ",\"overload_family_path_buckets\":" << nameResolver_.overloadFamilyBasePathBucketCount()
       << ",\"unique_specialization_paths\":" << nameResolver_.uniqueSpecializationPathCount()
       << ",\"unique_specialization_path_buckets\":"
       << nameResolver_.uniqueSpecializationPathBucketCount()
       << ",\"ambiguous_specialization_paths\":" << nameResolver_.ambiguousSpecializationPathCount()
       << ",\"ambiguous_specialization_path_buckets\":"
       << nameResolver_.ambiguousSpecializationPathBucketCount()
       << ",\"default_effects\":" << effectChecker_.defaultEffectSet().size()
       << ",\"default_effect_buckets\":" << effectChecker_.defaultEffectSet().bucket_count()
       << ",\"entry_default_effects\":" << effectChecker_.entryDefaultEffectSet().size()
       << ",\"entry_default_effect_buckets\":"
       << effectChecker_.entryDefaultEffectSet().bucket_count()
       << ",\"active_effects\":" << state_.currentValidationState.context.activeEffects.size()
       << ",\"active_effect_buckets\":"
       << state_.currentValidationState.context.activeEffects.bucket_count()
       << ",\"moved_bindings\":" << state_.currentValidationState.borrowState.movedBindings.size()
       << ",\"moved_binding_buckets\":"
       << state_.currentValidationState.borrowState.movedBindings.bucket_count()
       << ",\"ended_reference_borrows\":"
       << state_.currentValidationState.borrowState.endedReferenceBorrows.size()
       << ",\"ended_reference_borrow_buckets\":"
       << state_.currentValidationState.borrowState.endedReferenceBorrows.bucket_count()
       << ",\"inference_stack\":" << inference_.inferenceStackSize()
       << ",\"return_binding_inference_stack\":" << inference_.returnBindingInferenceStackSize()
       << ",\"query_type_inference_definition_stack\":"
       << inference_.queryTypeInferenceDefinitionStackSize()
       << ",\"query_type_inference_expr_stack\":" << inference_.queryTypeInferenceExprStackSize()
       << ",\"active_local_scopes\":" << state_.activeLocalBindingScopes.size()
       << ",\"local_binding_memo_revisions\":" << state_.localBindingMemoRevisionByIdentity.size()
       << ",\"local_binding_memo_revision_buckets\":"
       << state_.localBindingMemoRevisionByIdentity.bucket_count()
       << ",\"expr_return_memo\":" << inference_.exprReturnMemoSize()
       << ",\"expr_return_memo_buckets\":" << inference_.exprReturnMemoBucketCount()
       << ",\"struct_return_memo\":" << inference_.structReturnMemoSize()
       << ",\"struct_return_memo_buckets\":" << inference_.structReturnMemoBucketCount()
       << ",\"call_cache_key_interner\":" << scratch.keyInterner.size()
       << ",\"call_cache_definition_family\":" << scratch.definitionFamilyPathCache.size()
       << ",\"call_cache_overload_family\":" << scratch.overloadFamilyPathCache.size()
       << ",\"call_cache_overload_prefix\":" << scratch.overloadFamilyPrefixCache.size()
       << ",\"call_cache_specialization_prefix\":" << scratch.specializationPrefixCache.size()
       << ",\"call_cache_overload_candidate\":" << scratch.overloadCandidatePathCache.size()
       << ",\"call_cache_rooted\":" << scratch.rootedCallNamePathCache.size()
       << ",\"call_cache_namespace\":" << scratch.normalizedNamespacePrefixCache.size()
       << ",\"call_cache_joined\":" << scratch.joinedCallPathCache.size()
       << ",\"call_cache_normalized_method\":" << scratch.normalizedMethodNameCache.size()
       << ",\"call_cache_explicit_removed\":" << scratch.explicitRemovedMethodPathCache.size()
       << ",\"call_cache_method_memo\":" << scratch.methodTargetMemoCache.size()
       << ",\"call_cache_concrete_candidates\":" << scratch.concreteCallBaseCandidates.size()
       << ",\"call_cache_method_receiver_candidates\":"
       << scratch.methodReceiverResolutionCandidates.size()
       << ",\"call_cache_receiver_alias\":" << scratch.canonicalReceiverAliasPathCache.size()
       << ",\"allocated_bytes\":" << captureCurrentAllocatedBytes()
       << ",\"rss_bytes\":" << captureCurrentResidentBytes() << "}";
  primec::support::emitBenchmarkLine(line.str());
}

bool TypeChecker::runPasses() {
  auto runStage = [&](const char *stageName, auto &&fn) {
    try {
      const bool ok = fn();
      if (!ok && diagnostics_.error().empty()) {
        return diagnostics_.failUncontextualizedDiagnostic(std::string(stageName) +
                                                           " failed without diagnostic");
      }
      return ok;
    } catch (...) {
      return diagnostics_.failUncontextualizedDiagnostic(
          std::string("semantic validator exception in ") + stageName);
    }
  };
  if (diagnostics_.shouldCollectStructuredDiagnostics() &&
      !runStage("collectDuplicateDefinitionDiagnostics", [&] {
        return diagnostics_.collectDuplicateDefinitionDiagnostics(state_.program);
      })) {
    return false;
  }
  if (!runStage("buildDefinitionMaps", [&] { return buildDefinitionMaps(); })) {
    return false;
  }
  dumpState("buildDefinitionMaps");
  if (!runStage("inferUnknownReturnKinds", [&] { return inference_.inferUnknownReturnKinds(); })) {
    return false;
  }
  dumpState("inferUnknownReturnKinds");
  if (!runStage("validateTraitConstraints", [&] { return validateTraitConstraints(); })) {
    return false;
  }
  dumpState("validateTraitConstraints");
  if (!runStage("validateStructLayouts", [&] { return validateStructLayouts(); })) {
    return false;
  }
  dumpState("validateStructLayouts");
  if (!runStage("validateDefinitions", [&] { return validateDefinitions(); })) {
    return false;
  }
  dumpState("validateDefinitions");
  if (!runStage("validateExecutions", [&] { return validateExecutions(); })) {
    return false;
  }
  dumpState("validateExecutions");
  const bool entryOk = runStage("validateEntry", [&] { return validateEntry(); });
  if (!entryOk) {
    return false;
  }
  dumpState("validateEntry");
  return true;
}

void TypeChecker::releaseTransientSnapshotCaches() {
  queryFactSnapshotCacheValid_ = false;
  tryValueSnapshotCacheValid_ = false;
  callBindingSnapshotCacheValid_ = false;

  std::vector<QueryFactSnapshotEntry>().swap(queryFactSnapshotCache_);
  std::vector<TryValueSnapshotEntry>().swap(tryValueSnapshotCache_);
  std::vector<CallBindingSnapshotEntry>().swap(callBindingSnapshotCache_);

  nameResolver_.resetCallTargetResolutionScratch();
  inference_.releaseTransientCaches();
  state_.localBindingMemoRevisionByIdentity.clear();
  state_.localBindingMemoRevisionByIdentity.rehash(0);
}

void TypeChecker::invalidatePilotRoutingSemanticCollectors() {
  pilotRoutingSemanticCollectorsValid_ = false;
  mergedWorkerPublicationFactSemanticNodeIdsCurrent_ = false;
  std::vector<CollectedDirectCallTargetEntry>().swap(collectedDirectCallTargets_);
  std::vector<CollectedMethodCallTargetEntry>().swap(collectedMethodCallTargets_);
  std::vector<CollectedBridgePathChoiceEntry>().swap(collectedBridgePathChoices_);
  std::vector<CollectedCallableSummaryEntry>().swap(collectedCallableSummaries_);
  nameResolver_.resetCallTargetResolutionScratch();
}

void TypeChecker::invalidatePostMutationAstCaches() {
  for (const Definition &def : state_.program.definitions) {
    auto paramsIt = state_.paramsByDef.find(def.fullPath);
    if (paramsIt == state_.paramsByDef.end()) {
      continue;
    }
    const std::vector<ParameterInfo> &oldParams = paramsIt->second;
    std::vector<ParameterInfo> rebuilt;
    rebuilt.reserve(def.parameters.size() + 1);
    const bool hasExplicitThisParam =
        std::any_of(def.parameters.begin(), def.parameters.end(), [](const Expr &param) {
          return param.name() == "this";
        });
    if (!hasExplicitThisParam && !oldParams.empty() && oldParams.front().name == "this") {
      rebuilt.push_back(oldParams.front());
      rebuilt.back().defaultExpr = nullptr;
    }
    for (const Expr &param : def.parameters) {
      const auto matchIt =
          std::find_if(oldParams.begin(), oldParams.end(), [&](const ParameterInfo &info) {
            return info.name == param.name();
          });
      if (matchIt != oldParams.end()) {
        ParameterInfo info = *matchIt;
        info.defaultExpr = param.args().size() == 1 ? &param.args().front() : nullptr;
        rebuilt.push_back(std::move(info));
      } else {
        ParameterInfo info;
        info.name = param.name();
        info.defaultExpr = param.args().size() == 1 ? &param.args().front() : nullptr;
        rebuilt.push_back(std::move(info));
      }
    }
    paramsIt->second = std::move(rebuilt);
  }

  releaseTransientSnapshotCaches();
  inference_.resetPostMutationCaches();
  onErrorSnapshotFactCacheValid_ = false;
  onErrorSnapshotCache_.clear();
  diagnostics_.clearActiveContexts();
  BorrowChecker::resetTransientState(state_.currentValidationState.borrowState);
  invalidatePilotRoutingSemanticCollectors();
}

} // namespace primec::semantics
