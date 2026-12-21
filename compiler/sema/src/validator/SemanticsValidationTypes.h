#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ownership/BorrowCheckerState.h"
#include "pipeline/SemanticsDefinitionWorkerResult.h"
#include "helpers/SemanticsHelpers.h"
#include "ownership/SemanticsVectorElementPlaces.h"
#include "rewrites/SemanticsProofSites.h"
#include "primec/semantics/SemanticValidationPlan.h"
#include "primec/semantics/Semantics.h"

namespace primec::semantics {

// Result of a rule function of a decomposed validator/checker.
enum class PhaseStatus { Continue, Done };

using ExprSubstitutions = std::vector<std::pair<std::string, const Expr *>>;

struct OnErrorHandler {
  std::string errorType;
  std::string handlerPath;
  std::vector<Expr> boundArgs;
};

struct ValidationContext {
  std::unordered_set<std::string> activeEffects;
  std::string definitionPath;
  bool definitionIsCompute = false;
  bool definitionIsUnsafe = false;
  std::optional<ResultTypeInfo> resultType;
  std::optional<OnErrorHandler> onError;
};

struct ValidationState {
  ValidationContext context;
  BorrowCheckerState borrowState;
  std::unordered_map<std::string, std::string> compileTimeTypeLocals;
};

struct ValidationStateScope {
  ValidationState &currentState;
  ValidationState previous;

  ValidationStateScope(ValidationState &currentStateIn, ValidationState state)
      : currentState(currentStateIn), previous(std::move(currentStateIn)) {
    currentState = std::move(state);
  }

  ~ValidationStateScope() {
    currentState = std::move(previous);
  }
};

struct ReturnResolutionSnapshotEntry {
  std::string definitionPath;
  ReturnKind kind = ReturnKind::Unknown;
  std::string structPath;
  BindingInfo binding;
};

struct CallBindingSnapshotEntry {
  std::string scopePath;
  std::string callName;
  std::string resolvedPath;
  int sourceLine = 0;
  int sourceColumn = 0;
  BindingInfo binding;
};

struct DefinitionValidationSliceContext {
  const Definition *definition = nullptr;
  const std::vector<ParameterInfo> *params = nullptr;
  ValidationState validationState;
  std::unordered_map<std::string, BindingInfo> locals;
  ReturnKind returnKind = ReturnKind::Unknown;
  bool sawReturn = false;
};

struct EffectFreeSummary {
  bool effectFree = false;
  bool writesThis = false;
};

struct EffectFreeContext {
  const std::vector<ParameterInfo> *params = nullptr;
  std::unordered_map<std::string, BindingInfo> locals;
  std::unordered_set<std::string> paramNames;
  std::string thisName;
};

// What differs between an execution and a definition body when collecting
// intra-body call diagnostics: the label and position of the related span,
// the parameters in scope (none for an execution) and the expressions to scan.
struct IntraBodyCallOwner {
  std::string label;
  int sourceLine = 0;
  int sourceColumn = 0;
  const std::vector<ParameterInfo> &params;
  std::vector<const Expr *> roots;
};

struct BuiltinCollectionDispatchResolverAdapters {
  std::function<bool(const Expr &, BindingInfo &)> resolveBindingTarget;
  std::function<bool(const Expr &, BindingInfo &)> inferCallBinding;
};

struct BuiltinCollectionDispatchResolvers {
  std::function<bool(const Expr &, std::string &)> resolveIndexedArgsPackElementType;
  std::function<bool(const Expr &, std::string &)> resolveDereferencedIndexedArgsPackElementType;
  std::function<bool(const Expr &, std::string &)> resolveWrappedIndexedArgsPackElementType;
  std::function<bool(const Expr &, std::string &)> resolveArgsPackAccessTarget;
  std::function<bool(const Expr &, std::string &)> resolveArrayTarget;
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveCollectionVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveCollectionVectorValueTarget;
  std::function<bool(const Expr &, std::string &)> resolveSoaVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveBufferTarget;
  std::function<bool(const Expr &)> resolveStringTarget;
  std::function<bool(const Expr &, std::string &, std::string &)> resolveMapTarget;
  std::function<bool(const Expr &, std::string &, std::string &)> resolveKeyValueTarget;
  std::function<bool(const Expr &, std::string &, std::string &)> resolveDirectKeyValueTarget;
  std::shared_ptr<void> resolverStateKeepAlive;
};

struct SemanticValidatorState {
  SemanticValidatorState(const Program &programIn,
                         const std::string &entryPathIn,
                         const std::vector<std::string> &defaultEffectsIn,
                         const std::vector<std::string> &entryDefaultEffectsIn,
                         std::shared_ptr<const SemanticValidationPlan> validationPlanIn,
                         const std::unordered_set<std::string> *lazyStdlibModuleKeysIn,
                         uint32_t benchmarkWorkerCountIn,
                         bool benchmarkPhaseCountersEnabledIn,
                         bool methodTargetMemoizationEnabledIn,
                         bool structReturnMemoizationEnabledIn,
                         bool benchmarkGraphLocalAutoDependencyScratchPmrEnabledIn)
      : program(programIn), entryPath(entryPathIn), defaultEffects(defaultEffectsIn),
        entryDefaultEffects(entryDefaultEffectsIn), validationPlan(std::move(validationPlanIn)),
        lazyStdlibModuleKeys(lazyStdlibModuleKeysIn),
        benchmarkSemanticDefinitionValidationWorkerCount(benchmarkWorkerCountIn),
        benchmarkSemanticPhaseCountersEnabled(benchmarkPhaseCountersEnabledIn),
        methodTargetMemoizationEnabled(methodTargetMemoizationEnabledIn),
        structReturnMemoizationEnabled(structReturnMemoizationEnabledIn),
        benchmarkGraphLocalAutoDependencyScratchPmrEnabled(
            benchmarkGraphLocalAutoDependencyScratchPmrEnabledIn) {
  }

  const Program &program;
  const std::string &entryPath;
  const std::vector<std::string> &defaultEffects;
  const std::vector<std::string> &entryDefaultEffects;
  std::shared_ptr<const SemanticValidationPlan> validationPlan;
  const std::unordered_set<std::string> *lazyStdlibModuleKeys = nullptr;
  uint32_t benchmarkSemanticDefinitionValidationWorkerCount = 1;
  bool benchmarkSemanticPhaseCountersEnabled = false;
  bool methodTargetMemoizationEnabled = true;
  bool structReturnMemoizationEnabled = true;
  bool benchmarkGraphLocalAutoDependencyScratchPmrEnabled = true;
  SemanticDefinitionWorkerCounters validationCounters;

  std::unordered_map<std::string, const Definition *> defMap;
  std::unordered_map<std::string, ReturnKind> returnKinds;
  std::unordered_map<std::string, std::string> returnStructs;
  std::unordered_map<std::string, BindingInfo> returnBindings;
  std::unordered_set<std::string> structNames;
  std::unordered_set<std::string> sumNames;
  std::unordered_set<std::string> publicDefinitions;
  std::unordered_map<std::string, std::vector<ParameterInfo>> paramsByDef;
  ValidationState currentValidationState;
  std::set<std::string> operatorRewriteDemand;
  VectorElementPlaceSites vectorElementPlaceSites;
  ProofSites proofSites;
  std::string entryArgsName;
  bool allowEntryArgStringUse = false;
  bool skipLocalAwareCallRefinement = false;
  struct LocalBindingScope *activeLocalBindingScopeHead = nullptr;
  std::vector<struct LocalBindingScope *> activeLocalBindingScopes;
  std::unordered_map<const void *, uint64_t> localBindingMemoRevisionByIdentity;

  uint64_t currentLocalBindingMemoRevision(const void *localsIdentity) const {
    if (localsIdentity == nullptr) {
      return 0;
    }
    const auto it = localBindingMemoRevisionByIdentity.find(localsIdentity);
    return it == localBindingMemoRevisionByIdentity.end() ? 0 : it->second;
  }

  void bumpLocalBindingMemoRevision(const void *localsIdentity) {
    if (localsIdentity == nullptr) {
      return;
    }
    auto [it, inserted] = localBindingMemoRevisionByIdentity.try_emplace(localsIdentity, 1);
    if (!inserted) {
      ++it->second;
    }
  }

  void observeCallVisited() {
    if (benchmarkSemanticPhaseCountersEnabled) {
      ++validationCounters.callsVisited;
    }
  }

  void observeLocalMapSize(std::size_t size) {
    if (benchmarkSemanticPhaseCountersEnabled) {
      validationCounters.peakLocalMapSize =
          std::max<uint64_t>(validationCounters.peakLocalMapSize, static_cast<uint64_t>(size));
    }
  }
};

struct EntryArgStringScope {
  SemanticValidatorState &state;
  bool previous = false;

  EntryArgStringScope(SemanticValidatorState &stateIn, bool allow)
      : state(stateIn), previous(stateIn.allowEntryArgStringUse) {
    state.allowEntryArgStringUse = allow;
  }

  ~EntryArgStringScope() {
    state.allowEntryArgStringUse = previous;
  }
};

struct OnErrorScope {
  SemanticValidatorState &state;
  std::optional<OnErrorHandler> previous;

  OnErrorScope(SemanticValidatorState &stateIn, std::optional<OnErrorHandler> nextIn)
      : state(stateIn), previous(std::move(stateIn.currentValidationState.context.onError)) {
    state.currentValidationState.context.onError = std::move(nextIn);
  }

  ~OnErrorScope() {
    state.currentValidationState.context.onError = std::move(previous);
  }
};

struct LocalBindingScope {
  SemanticValidatorState &state;
  std::unordered_map<std::string, BindingInfo> &locals;
  std::vector<std::string> insertedNames;

  explicit LocalBindingScope(SemanticValidatorState &stateIn,
                             std::unordered_map<std::string, BindingInfo> &localsIn)
      : state(stateIn), locals(localsIn) {
    state.activeLocalBindingScopes.push_back(this);
  }

  ~LocalBindingScope() {
    bool erasedAny = false;
    for (auto it = insertedNames.rbegin(); it != insertedNames.rend(); ++it) {
      erasedAny = locals.erase(*it) > 0 || erasedAny;
      // A binding that goes out of scope takes its moved state with it: a later binding of the same name in a
      // sibling scope is a new local, not the one that was moved.
      forgetMovedBindingInState(*it, state.currentValidationState.borrowState);
    }
    if (erasedAny) {
      state.bumpLocalBindingMemoRevision(&locals);
    }
    if (!state.activeLocalBindingScopes.empty()) {
      state.activeLocalBindingScopes.pop_back();
    }
  }
};

} // namespace primec::semantics
