#pragma once

#include <cstddef>
#include <array>
#include <functional>
#include <cstdint>
#include <memory_resource>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <utility>
#include <vector>

#include "primec/testing/EffectInference.h"
#include "ReferenceParameterEffects.h"
#include "SemanticPublicationSurface.h"
#include "SemanticsDefinitionWorkerResult.h"
#include "SemanticsValidatorGraphLocalAuto.h"
#include "SemanticsHelpers.h"
#include "SemanticsSendable.h"
#include "SemanticsVectorElementPlaces.h"
#include "primec/semantics/SemanticValidationPlan.h"
#include "primec/semantics/SemanticValidationResult.h"
#include "primec/frontend/SymbolInterner.h"
#include "primec/semantics/Semantics.h"

namespace primec::semantics {

struct TypeResolutionGraph;
struct TypeResolutionGraphNode;

// Result of a phase function of a split giant validation function.
enum class PhaseStatus { Continue, Done };
struct ExprCallContext;

struct BindingContext;

struct BindingReferenceContext;
using ExprSubstitutions = std::vector<std::pair<std::string, const Expr *>>;

class SemanticsValidator {
public:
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
  const ValidationCounters &validationCounters() const { return validationCounters_; }
  // The `/std/math` operator helpers the validated operator sites lower to (Program::operatorRewriteDemand).
  // The demands and call edges seen while validating (merged from the definition workers), and the effect set
  // inferred from them for every definition (see EffectInference.h).
  const EffectDemandGraph &effectDemands() const {
    return effectDemands_;
  }
  InferredEffects inferredEffects() const;
  const std::set<std::string> &operatorRewriteDemand() const {
    return operatorRewriteDemand_;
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
  // The stdlib `Vector` element reads that validation found a write going through.
  const VectorElementPlaceSites &vectorElementPlaceSites() const {
    return vectorElementPlaceSites_;
  }
  const std::unordered_map<std::string, std::string> &importAliases() const {
    return importAliases_;
  }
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
  void releaseTransientSnapshotCaches();

private:
  #include "SemanticsValidatorPrivateCore.h"
  #include "SemanticsValidatorPrivateExprValidation.h"
  #include "SemanticsValidatorPrivateExprInference.h"
  #include "SemanticsValidatorPrivateStatements.h"

  struct EffectScope {
    SemanticsValidator &validator;
    std::unordered_set<std::string> previous;
    EffectScope(SemanticsValidator &validatorIn, std::unordered_set<std::string> nextIn)
        : validator(validatorIn), previous(std::move(validatorIn.currentValidationState_.context.activeEffects)) {
      validator.currentValidationState_.context.activeEffects = std::move(nextIn);
    }
    ~EffectScope() {
      validator.currentValidationState_.context.activeEffects = std::move(previous);
    }
  };
  struct ValidationStateScope {
    SemanticsValidator &validator;
    ValidationState previous;
    ValidationStateScope(SemanticsValidator &validatorIn, ValidationState state)
        : validator(validatorIn), previous(std::move(validatorIn.currentValidationState_)) {
      validator.currentValidationState_ = std::move(state);
    }
    ~ValidationStateScope() {
      validator.currentValidationState_ = std::move(previous);
    }
  };
  struct DefinitionValidationSliceContext {
    const Definition *definition = nullptr;
    const std::vector<ParameterInfo> *params = nullptr;
    ValidationState validationState;
    std::unordered_map<std::string, BindingInfo> locals;
    ReturnKind returnKind = ReturnKind::Unknown;
    bool sawReturn = false;
  };
  struct WorkerLocalDefinitionValidationScope {
    SemanticsValidator &validator;
    DefinitionValidationSliceContext &context;
    const Definition *previousDefinition = nullptr;
    ValidationState previousValidationState;

    WorkerLocalDefinitionValidationScope(SemanticsValidator &validatorIn,
                                         DefinitionValidationSliceContext &contextIn)
        : validator(validatorIn),
          context(contextIn),
          previousDefinition(validatorIn.currentDefinitionContext_),
          previousValidationState(std::move(validatorIn.currentValidationState_)) {
      validator.currentDefinitionContext_ = context.definition;
      validator.currentValidationState_ = std::move(context.validationState);
    }

    ~WorkerLocalDefinitionValidationScope() {
      if (!validator.error_.empty() && context.definition != nullptr) {
        validator.captureDefinitionContext(*context.definition);
      }
      context.validationState = std::move(validator.currentValidationState_);
      validator.currentDefinitionContext_ = previousDefinition;
      validator.currentValidationState_ = std::move(previousValidationState);
    }
  };
  struct EntryArgStringScope {
    SemanticsValidator &validator;
    bool previous = false;
    EntryArgStringScope(SemanticsValidator &validatorIn, bool allow)
        : validator(validatorIn), previous(validatorIn.allowEntryArgStringUse_) {
      validator.allowEntryArgStringUse_ = allow;
    }
    ~EntryArgStringScope() {
      validator.allowEntryArgStringUse_ = previous;
    }
  };
  struct OnErrorScope {
    SemanticsValidator &validator;
    std::optional<OnErrorHandler> previous;
    OnErrorScope(SemanticsValidator &validatorIn, std::optional<OnErrorHandler> nextIn)
        : validator(validatorIn), previous(std::move(validatorIn.currentValidationState_.context.onError)) {
      validator.currentValidationState_.context.onError = std::move(nextIn);
    }
    ~OnErrorScope() {
      validator.currentValidationState_.context.onError = std::move(previous);
    }
  };
  struct MovedScope {
    SemanticsValidator &validator;
    std::unordered_set<std::string> previous;
    MovedScope(SemanticsValidator &validatorIn, std::unordered_set<std::string> nextIn)
        : validator(validatorIn), previous(std::move(validatorIn.currentValidationState_.movedBindings)) {
      validator.currentValidationState_.movedBindings = std::move(nextIn);
    }
    ~MovedScope() {
      validator.currentValidationState_.movedBindings = std::move(previous);
    }
  };
  struct BorrowEndScope {
    SemanticsValidator &validator;
    std::unordered_set<std::string> previous;
    BorrowEndScope(SemanticsValidator &validatorIn, std::unordered_set<std::string> nextIn)
        : validator(validatorIn), previous(std::move(validatorIn.currentValidationState_.endedReferenceBorrows)) {
      validator.currentValidationState_.endedReferenceBorrows = std::move(nextIn);
    }
    ~BorrowEndScope() {
      validator.currentValidationState_.endedReferenceBorrows = std::move(previous);
    }
  };
  struct LocalBindingScope {
    SemanticsValidator &validator;
    std::unordered_map<std::string, BindingInfo> &locals;
    std::vector<std::string> insertedNames;
    explicit LocalBindingScope(SemanticsValidator &validatorIn,
                               std::unordered_map<std::string, BindingInfo> &localsIn)
        : validator(validatorIn), locals(localsIn) {
      validator.activeLocalBindingScopes_.push_back(this);
    }
    ~LocalBindingScope() {
      bool erasedAny = false;
      for (auto it = insertedNames.rbegin(); it != insertedNames.rend(); ++it) {
        erasedAny = locals.erase(*it) > 0 || erasedAny;
        // A binding that goes out of scope takes its moved state with it: a later binding of the same name in a
        // sibling scope is a new local, not the one that was moved.
        validator.currentValidationState_.movedBindings.erase(*it);
        validator.currentValidationState_.moveArgumentSites.erase(*it);
      }
      if (erasedAny) {
        validator.bumpLocalBindingMemoRevision(&locals);
      }
      if (!validator.activeLocalBindingScopes_.empty()) {
        validator.activeLocalBindingScopes_.pop_back();
      }
    }
  };
  struct ExprContextScope {
    SemanticsValidator &validator;
    const Expr *previous;
    const Expr &current;
    ExprContextScope(SemanticsValidator &validatorIn, const Expr &exprIn)
        : validator(validatorIn), previous(validatorIn.currentExprContext_), current(exprIn) {
      validator.currentExprContext_ = &exprIn;
    }
    ~ExprContextScope() {
      if (!validator.error_.empty()) {
        validator.captureExprContext(current);
      }
      validator.currentExprContext_ = previous;
    }
  };
  struct DefinitionContextScope {
    SemanticsValidator &validator;
    const Definition *previous;
    const Definition &current;
    DefinitionContextScope(SemanticsValidator &validatorIn, const Definition &defIn)
        : validator(validatorIn), previous(validatorIn.currentDefinitionContext_), current(defIn) {
      validator.currentDefinitionContext_ = &defIn;
    }
    ~DefinitionContextScope() {
      if (!validator.error_.empty()) {
        validator.captureDefinitionContext(current);
      }
      validator.currentDefinitionContext_ = previous;
    }
  };
  struct ExecutionContextScope {
    SemanticsValidator &validator;
    const Execution *previous;
    const Execution &current;
    ExecutionContextScope(SemanticsValidator &validatorIn, const Execution &execIn)
        : validator(validatorIn), previous(validatorIn.currentExecutionContext_), current(execIn) {
      validator.currentExecutionContext_ = &execIn;
    }
    ~ExecutionContextScope() {
      if (!validator.error_.empty()) {
        validator.captureExecutionContext(current);
      }
      validator.currentExecutionContext_ = previous;
    }
  };

  struct CallTargetResolutionScratch {
    struct SymbolPairKey {
      SymbolId first = InvalidSymbolId;
      SymbolId second = InvalidSymbolId;

      bool operator==(const SymbolPairKey &other) const {
        return first == other.first && second == other.second;
      }
    };

    struct SymbolPairKeyHash {
      std::size_t operator()(const SymbolPairKey &key) const {
        std::size_t hash = std::hash<SymbolId>{}(key.first);
        hash ^= std::hash<SymbolId>{}(key.second) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        return hash;
      }
    };

    struct MethodTargetMemoKey {
      uint64_t semanticNodeId = 0;
      int sourceLine = 0;
      int sourceColumn = 0;
      uint64_t localsRevision = 0;
      SymbolId receiverTypeText = InvalidSymbolId;
      SymbolId methodName = InvalidSymbolId;

      bool operator==(const MethodTargetMemoKey &other) const {
        return semanticNodeId == other.semanticNodeId &&
               sourceLine == other.sourceLine &&
               sourceColumn == other.sourceColumn &&
               localsRevision == other.localsRevision &&
               receiverTypeText == other.receiverTypeText &&
               methodName == other.methodName;
      }
    };

    struct MethodTargetMemoKeyHash {
      std::size_t operator()(const MethodTargetMemoKey &key) const {
        std::size_t hash = std::hash<uint64_t>{}(key.semanticNodeId);
        hash ^= std::hash<int>{}(key.sourceLine) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<int>{}(key.sourceColumn) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<uint64_t>{}(key.localsRevision) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<SymbolId>{}(key.receiverTypeText) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        hash ^= std::hash<SymbolId>{}(key.methodName) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        return hash;
      }
    };

    struct SymbolIndexKey {
      SymbolId symbol = InvalidSymbolId;
      uint32_t index = 0;

      bool operator==(const SymbolIndexKey &other) const {
        return symbol == other.symbol && index == other.index;
      }
    };

    struct SymbolIndexKeyHash {
      std::size_t operator()(const SymbolIndexKey &key) const {
        std::size_t hash = std::hash<SymbolId>{}(key.symbol);
        hash ^= std::hash<uint32_t>{}(key.index) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
        return hash;
      }
    };

    using PmrBoolMap = std::pmr::unordered_map<SymbolId, bool>;
    using PmrSymbolStringMap = std::pmr::unordered_map<SymbolId, std::string>;
    using PmrPairStringMap = std::pmr::unordered_map<SymbolPairKey, std::string, SymbolPairKeyHash>;
    using PmrMethodMemoMap = std::pmr::unordered_map<MethodTargetMemoKey, std::string, MethodTargetMemoKeyHash>;
    using PmrIndexStringMap = std::pmr::unordered_map<SymbolIndexKey, std::string, SymbolIndexKeyHash>;
    using PmrStringVector = std::pmr::vector<std::string>;

    const Definition *definitionOwner = nullptr;
    const Execution *executionOwner = nullptr;
    SymbolInterner keyInterner;
    std::array<std::byte, 8192> inlineArenaBuffer{};
    std::pmr::monotonic_buffer_resource arenaResource{
        inlineArenaBuffer.data(),
        inlineArenaBuffer.size(),
        std::pmr::new_delete_resource()};
    PmrBoolMap definitionFamilyPathCache{&arenaResource};
    PmrBoolMap overloadFamilyPathCache{&arenaResource};
    PmrSymbolStringMap overloadFamilyPrefixCache{&arenaResource};
    PmrSymbolStringMap specializationPrefixCache{&arenaResource};
    PmrIndexStringMap overloadCandidatePathCache{&arenaResource};
    PmrSymbolStringMap rootedCallNamePathCache{&arenaResource};
    PmrSymbolStringMap normalizedNamespacePrefixCache{&arenaResource};
    PmrPairStringMap joinedCallPathCache{&arenaResource};
    PmrSymbolStringMap normalizedMethodNameCache{&arenaResource};
    PmrPairStringMap explicitRemovedMethodPathCache{&arenaResource};
    PmrMethodMemoMap methodTargetMemoCache{&arenaResource};
    PmrStringVector concreteCallBaseCandidates{&arenaResource};
    PmrStringVector methodReceiverResolutionCandidates{&arenaResource};
    PmrSymbolStringMap canonicalReceiverAliasPathCache{&arenaResource};

    void resetArena() {
      this->~CallTargetResolutionScratch();
      new (this) CallTargetResolutionScratch();
    }
  };

  struct ExprReturnKindMemoKey {
    const Expr *expr = nullptr;
    const Definition *definitionOwner = nullptr;
    const Execution *executionOwner = nullptr;
    const ParameterInfo *paramsData = nullptr;
    std::size_t paramsSize = 0;
    const void *localsIdentity = nullptr;
    std::size_t localsSize = 0;

    bool operator==(const ExprReturnKindMemoKey &other) const {
      return expr == other.expr &&
             definitionOwner == other.definitionOwner &&
             executionOwner == other.executionOwner &&
             paramsData == other.paramsData &&
             paramsSize == other.paramsSize &&
             localsIdentity == other.localsIdentity &&
             localsSize == other.localsSize;
    }
  };

  struct ExprReturnKindMemoKeyHash {
    std::size_t operator()(const ExprReturnKindMemoKey &key) const {
      std::size_t hash = std::hash<const Expr *>{}(key.expr);
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<const ParameterInfo *>{}(key.paramsData) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.paramsSize) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<const void *>{}(key.localsIdentity) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.localsSize) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  // The memo keys hold addresses of expressions, parameter vectors and local maps, and a temporary that is freed lets a
  // different expression reuse the address. The fingerprint (the expression's own fields and its direct arguments) is
  // checked on a hit so a recycled address cannot answer for another expression.
  static uint64_t exprMemoFingerprint(const Expr &expr);

  struct ExprReturnKindMemoValue {
    ReturnKind kind = ReturnKind::Unknown;
    uint64_t localsRevision = 0;
    uint64_t fingerprint = 0;
  };

  struct ExprStructReturnMemoKey {
    const Expr *expr = nullptr;
    const Definition *definitionOwner = nullptr;
    const Execution *executionOwner = nullptr;
    const ParameterInfo *paramsData = nullptr;
    std::size_t paramsSize = 0;
    const void *localsIdentity = nullptr;
    std::size_t localsSize = 0;

    bool operator==(const ExprStructReturnMemoKey &other) const {
      return expr == other.expr &&
             definitionOwner == other.definitionOwner &&
             executionOwner == other.executionOwner &&
             paramsData == other.paramsData &&
             paramsSize == other.paramsSize &&
             localsIdentity == other.localsIdentity &&
             localsSize == other.localsSize;
    }
  };

  struct ExprStructReturnMemoKeyHash {
    std::size_t operator()(const ExprStructReturnMemoKey &key) const {
      std::size_t hash = std::hash<const Expr *>{}(key.expr);
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<const ParameterInfo *>{}(key.paramsData) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.paramsSize) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<const void *>{}(key.localsIdentity) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.localsSize) + 0x9e3779b9 +
              (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  struct ExprStructReturnMemoValue {
    std::string structPath;
    uint64_t localsRevision = 0;
    uint64_t fingerprint = 0;
  };

  struct StructFieldReturnKindMemoKey {
    const Definition *structDefinition = nullptr;
    std::string fieldName;
    bool staticReceiver = false;

    bool operator==(const StructFieldReturnKindMemoKey &other) const {
      return structDefinition == other.structDefinition &&
             fieldName == other.fieldName &&
             staticReceiver == other.staticReceiver;
    }
  };

  struct StructFieldReturnKindMemoKeyHash {
    std::size_t operator()(const StructFieldReturnKindMemoKey &key) const {
      std::size_t hash = std::hash<const Definition *>{}(key.structDefinition);
      hash ^= std::hash<std::string>{}(key.fieldName) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<bool>{}(key.staticReceiver) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  const Program &program_;
  const std::string &entryPath_;
  std::string &error_;
  const std::vector<std::string> &defaultEffects_;
  const std::vector<std::string> &entryDefaultEffects_;
  std::shared_ptr<const SemanticValidationPlan> validationPlan_;
  SemanticValidationResultSink resultSink_;
  uint32_t benchmarkSemanticDefinitionValidationWorkerCount_ = 1;
  bool benchmarkSemanticPhaseCountersEnabled_ = false;
  bool methodTargetMemoizationEnabled_ = true;
  bool structReturnMemoizationEnabled_ = true;
  bool benchmarkGraphLocalAutoDependencyScratchPmrEnabled_ = true;
  ValidationCounters validationCounters_;
  bool allowRecursiveReturnInference_ = true;
  bool deferUnknownReturnInferenceErrors_ = false;

  std::unordered_set<std::string> defaultEffectSet_;
  std::unordered_set<std::string> entryDefaultEffectSet_;
  std::unordered_map<std::string, const Definition *> defMap_;
  mutable std::vector<std::pair<std::string, size_t>> definitionPathIndex_;
  mutable size_t definitionPathIndexSize_ = static_cast<size_t>(-1);
  std::unordered_map<std::string, ReturnKind> returnKinds_;
  std::unordered_map<std::string, std::string> returnStructs_;
  std::unordered_map<std::string, BindingInfo> returnBindings_;
  mutable SymbolInterner graphLocalAutoScopePathInterner_;
  std::unique_ptr<GraphLocalAutoBenchmarkShadow> graphLocalAutoBenchmarkShadow_;
  std::unordered_map<GraphLocalAutoKey, GraphLocalAutoFacts, GraphLocalAutoKeyHash> graphLocalAutoFacts_;
  std::unordered_set<std::string> structNames_;
  std::unordered_set<std::string> sumNames_;
  std::unordered_set<std::string> publicDefinitions_;
  std::unordered_map<std::string, std::vector<ParameterInfo>> paramsByDef_;
  // Which plain `Reference` parameters change their container structurally (see the class comment).
  ReferenceParameterEffects referenceParameterEffects_{
      defMap_,
      paramsByDef_,
      [this](const std::string &structTypeText,
             const std::string &namespacePrefix,
             const std::vector<std::string> &fields) {
        return fieldChainOwnsContainer(structTypeText, namespacePrefix, fields);
      }};
  // Lazily-built, sorted union of paramsByDef_ keys and program_.definitions
  // fullPaths, used by hasDefinitionFamilyPath() to answer prefix-existence
  // queries in O(log N) instead of a linear scan. Safe to cache: both
  // backing containers are fully populated by buildDefinitionMaps() and
  // never mutated afterward for the lifetime of a validation pass.
  mutable std::set<std::string> definitionFamilyPathIndex_;
  mutable bool definitionFamilyPathIndexValid_ = false;
  // Sorted program_.definitions fullPaths (namespaces included), for hasDeclaredDefinitionPath(); same lifetime
  // rule as the index above.
  mutable std::set<std::string> declaredDefinitionPathIndex_;
  mutable bool declaredDefinitionPathIndexValid_ = false;
  // hasDefinitionFamilyPath()'s answer for a given resolved path depends only
  // on defMap_/definitionFamilyPathIndex_, both immutable for the lifetime of
  // a validation pass (see the comment above) - so the answer is valid for
  // the whole pass, not just the current definition/execution being
  // validated. resolveCalleePath()'s per-owner CallTargetResolutionScratch
  // arena discards its own copy of this cache every time validation moves to
  // a different definition, which was rebuilding identical answers for every
  // definition in a program (measured: importing a large stdlib module like
  // /std/gfx/experimental/* or /std/image/* costs several seconds per
  // primec invocation purely from this - see docs/todo.md's TODO-4743).
  // This cache persists for the whole SemanticsValidator instance instead.
  // Safe under the opt-in parallel definition-validation worker path too:
  // each worker constructs its own separate SemanticsValidator instance
  // (SemanticsValidatorPassesDefinitions.cpp), so there is no shared mutable
  // state across threads.
  mutable std::unordered_map<std::string, bool> definitionFamilyPathAnswerCache_;
  // TODO-5382: preferredContainerErrorHelperTarget answers depend only on the
  // helper name and defMap_ (immutable for the pass, like the cache above).
  mutable std::unordered_map<std::string, std::string> containerErrorHelperTargetCache_;
  std::unordered_set<std::string> overloadFamilyBasePaths_;
  std::unordered_map<std::string, std::string> uniqueSpecializationPathByBase_;
  std::unordered_set<std::string> ambiguousSpecializationBasePaths_;
  ValidationState currentValidationState_;
  VectorElementPlaceSites vectorElementPlaceSites_;
  std::unordered_set<std::string> everyEffectName_;
  std::unordered_set<std::string> inferenceStack_;
  std::unordered_set<std::string> returnBindingInferenceStack_;
  // inside a CallSnapshotMemoScope (AST stable) the result of
  // inferDefinitionReturnBinding is a pure function of the definition, except
  // for an answer that was cut short by a cycle (inferenceCycleHits_ counts
  // those, and such an answer is not memoized).
  struct ReturnBindingMemoEntry {
    bool ok = false;
    BindingInfo binding;
  };
  std::unordered_map<const Definition *, ReturnBindingMemoEntry> returnBindingMemo_;
  uint64_t inferenceCycleHits_ = 0;
  struct QueryTextMemoKey {
    const Expr *expr = nullptr;
    const Definition *definitionOwner = nullptr;
    const Execution *executionOwner = nullptr;
    uint64_t environmentHash = 0;
    bool operator==(const QueryTextMemoKey &other) const {
      return expr == other.expr && definitionOwner == other.definitionOwner &&
             executionOwner == other.executionOwner && environmentHash == other.environmentHash;
    }
  };
  struct QueryTextMemoKeyHash {
    std::size_t operator()(const QueryTextMemoKey &key) const {
      std::size_t hash = std::hash<const Expr *>{}(key.expr);
      hash ^= std::hash<uint64_t>{}(key.environmentHash) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      return hash;
    }
  };
  struct QueryTextMemoEntry {
    bool ok = false;
    std::string typeText;
  };
  std::unordered_map<QueryTextMemoKey, QueryTextMemoEntry, QueryTextMemoKeyHash> queryTextMemo_;
  std::unordered_set<std::string> queryTypeInferenceDefinitionStack_;
  std::unordered_set<const Expr *> queryTypeInferenceExprStack_;
  std::unordered_map<std::string, std::string> directImportAliases_;
  std::unordered_map<std::string, std::string> transitiveImportAliases_;
  std::unordered_map<std::string, std::string> importAliases_;
  // Bare names that two or more imported modules export, with the sorted exporting paths.
  std::unordered_map<std::string, std::vector<std::string>> ambiguousImportAliases_;
  bool queryFactSnapshotCacheValid_ = false;
  std::vector<QueryFactSnapshotEntry> queryFactSnapshotCache_;
  bool tryValueSnapshotCacheValid_ = false;
  bool callBindingSnapshotCacheValid_ = false;
  std::vector<TryValueSnapshotEntry> tryValueSnapshotCache_;
  std::vector<CallBindingSnapshotEntry> callBindingSnapshotCache_;
  bool pilotRoutingSemanticCollectorsValid_ = false;
  bool skipLocalAwareCallRefinement_ = false;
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
  std::unordered_map<std::string, EffectFreeSummary> effectFreeDefCache_;
  std::unordered_set<std::string> effectFreeDefStack_;
  std::unordered_map<std::string, bool> effectFreeStructCache_;
  std::unordered_set<std::string> effectFreeStructStack_;
  bool mathImportAll_ = false;
  std::unordered_set<std::string> mathImports_;
  // TODO-5229: stdlib module-root keys the lazy-import closure scan treated
  // as lazy-managed for this compile (see CompilePipeline.cpp's
  // CompilePipelineImportStageState::lazyStdlibModuleKeys). A wildcard
  // import of one of these prefixes producing zero spliced definitions is
  // not necessarily an error - it can legitimately mean nothing from the
  // module was actually needed (e.g. a source-level name collides with an
  // unrelated compiler builtin of the same spelling), which default
  // whole-file splice never distinguishes from real usage since it always
  // includes the whole module regardless. Null (the default, used by every
  // caller outside the compile pipeline) means no such prefixes are known
  // and the check behaves exactly as before.
  const std::unordered_set<std::string> *lazyStdlibModuleKeys_ = nullptr;
  std::set<std::string> operatorRewriteDemand_;
  EffectDemandGraph effectDemands_;
  std::string entryArgsName_;
  bool allowEntryArgStringUse_ = false;
  const Expr *currentExprContext_ = nullptr;
  const Definition *currentDefinitionContext_ = nullptr;
  const Execution *currentExecutionContext_ = nullptr;
  std::vector<LocalBindingScope *> activeLocalBindingScopes_;
  std::unordered_map<const void *, uint64_t> localBindingMemoRevisionByIdentity_;
  std::unordered_map<ExprReturnKindMemoKey, ExprReturnKindMemoValue, ExprReturnKindMemoKeyHash>
      inferExprReturnKindMemo_;
  std::unordered_map<ExprStructReturnMemoKey, ExprStructReturnMemoValue, ExprStructReturnMemoKeyHash>
      inferStructReturnMemo_;
  std::unordered_map<StructFieldReturnKindMemoKey, ReturnKind, StructFieldReturnKindMemoKeyHash>
      structFieldReturnKindMemo_;
  mutable CallTargetResolutionScratch callTargetResolutionScratch_;

  // TODO-5382: memo for inferCallSnapshotData during semantic-product
  // publication. The AST is stable in that phase, so the answer is a pure
  // function of the expression, its definition/execution owner and the
  // environment (parameters and active locals), which is fingerprinted by
  // content. Enabled only while a CallSnapshotMemoScope is alive.
  struct CallSnapshotMemoKey {
    const Expr *expr = nullptr;
    const Definition *definitionOwner = nullptr;
    const Execution *executionOwner = nullptr;
    uint64_t environmentHash = 0;
    bool operator==(const CallSnapshotMemoKey &other) const {
      return expr == other.expr && definitionOwner == other.definitionOwner &&
             executionOwner == other.executionOwner && environmentHash == other.environmentHash;
    }
  };
  struct CallSnapshotMemoKeyHash {
    std::size_t operator()(const CallSnapshotMemoKey &key) const {
      std::size_t hash = std::hash<const Expr *>{}(key.expr);
      hash ^= std::hash<uint64_t>{}(key.environmentHash) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };
  struct CallSnapshotMemoEntry {
    bool ok = false;
    CallSnapshotData data;
  };
  std::unordered_map<CallSnapshotMemoKey, CallSnapshotMemoEntry, CallSnapshotMemoKeyHash> callSnapshotMemo_;
  int callSnapshotMemoDepth_ = 0;
  // Recursion bound of validateExprLateUnknownTargetFallbacks (TODO-4610/5383).
  int lateUnknownTargetRewriteDepth_ = 0;

  class CallSnapshotMemoScope {
  public:
    explicit CallSnapshotMemoScope(SemanticsValidator &validator) : validator_(validator) {
      ++validator_.callSnapshotMemoDepth_;
    }
    ~CallSnapshotMemoScope() {
      if (--validator_.callSnapshotMemoDepth_ == 0) {
        validator_.callSnapshotMemo_.clear();
        validator_.returnBindingMemo_.clear();
        validator_.queryTextMemo_.clear();
      }
    }
    CallSnapshotMemoScope(const CallSnapshotMemoScope &) = delete;
    CallSnapshotMemoScope &operator=(const CallSnapshotMemoScope &) = delete;

  private:
    SemanticsValidator &validator_;
  };

  void observeCallVisited();
  void observeLocalMapSize(std::size_t size);
};

} // namespace primec::semantics
