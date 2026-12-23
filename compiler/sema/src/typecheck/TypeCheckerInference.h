#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "validator/SemanticDiagnostics.h"
#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"
#include "inference/SemanticsValidatorGraphLocalAuto.h"

namespace primec::semantics {

class BorrowChecker;
class EffectChecker;
class NameResolver;
struct TypeResolutionGraph;

struct BuiltinCollectionCountCapacityDispatchContext {
  bool isCountLike = false;
  bool isCapacityLike = false;
  std::string countHelperName = "count";
  std::function<bool(const std::string &, std::string &)> resolveMethodCallPath;
  std::function<std::string(const std::string &)> preferVectorStdlibHelperPath;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct BuiltinCollectionDirectCountCapacityContext {
  bool isDirectCountCall = false;
  bool isDirectCountSingleArg = false;
  bool isDirectCapacityCall = false;
  bool isDirectCapacitySingleArg = false;
  std::string countHelperName = "count";
  std::function<bool(const std::string &, std::string &)> resolveMethodCallPath;
  std::function<std::string(const std::string &)> preferVectorStdlibHelperPath;
  std::function<bool(const std::string &, ReturnKind &)> inferResolvedPathReturnKind;
  std::function<bool(const Expr &, std::string &)> resolveArgsPackCountTarget;
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveArrayTarget;
  std::function<bool(const Expr &)> resolveStringTarget;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct InferCollectionDispatchSetup {
  std::string builtinAccessName;
  bool hasBuiltinAccessSpelling = false;
  bool isBuiltinAccess = false;
  bool shouldDeferNamespacedVectorAccessCall = false;
  bool shouldDeferNamespacedKeyValueAccessCall = false;
  bool shouldDeferResolvedNamespacedCollectionHelperReturn = false;
  bool hasPreferredBuiltinAccessKind = false;
  ReturnKind preferredBuiltinAccessKind = ReturnKind::Unknown;
  bool isStdNamespacedVectorAccessSpelling = false;
  bool shouldAllowStdAccessCompatibilityFallback = false;
  bool isStdNamespacedKeyValueAccessSpelling = false;
  bool hasStdNamespacedKeyValueAccessDefinition = false;
  bool shouldInferBuiltinBareKeyValueContainsCall = true;
  bool shouldInferBuiltinBareKeyValueTryAtCall = true;
  bool shouldInferBuiltinBareKeyValueAccessCall = true;
  std::function<bool(const Expr &)> isIndexedArgsPackKeyValueReceiverTarget;
  BuiltinCollectionCountCapacityDispatchContext builtinCollectionCountCapacityDispatchContext;
  BuiltinCollectionDirectCountCapacityContext builtinCollectionDirectCountCapacityContext;
};

struct InferLateFallbackBuiltinContext {
  std::string resolved;
  const InferCollectionDispatchSetup *collectionDispatchSetup = nullptr;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
  std::function<bool(const std::string &, std::string &)> resolveMethodCallPath;
};

struct InferResolvedCallContext {
  std::string resolved;
  const InferCollectionDispatchSetup *collectionDispatchSetup = nullptr;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct InferPreDispatchCallContext {
  std::string resolved;
  const BuiltinCollectionDispatchResolverAdapters *dispatchResolverAdapters = nullptr;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct DefinitionReturnInferenceState {
  ReturnKind inferred = ReturnKind::Unknown;
  std::string inferredStructPath;
  BindingInfo inferredBinding;
  bool hasInferredBinding = false;
  bool sawReturn = false;
  bool sawUnresolvedReturnDependency = false;
};

struct TypeCheckerInferenceHost {
  std::function<ReturnKind(const Expr &,
                           const std::vector<ParameterInfo> &,
                           const std::unordered_map<std::string, BindingInfo> &)>
      inferPickExprReturnKind;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     std::string &)>
      inferPickExprTypeText;
  std::function<std::string(const Expr &,
                            const std::vector<ParameterInfo> &,
                            const std::unordered_map<std::string, BindingInfo> &)>
      inferPickExprStructReturnPath;
  std::function<const Definition *(const Expr &,
                                   const std::vector<ParameterInfo> &,
                                   const std::unordered_map<std::string, BindingInfo> &,
                                   const std::string &)>
      resolvePickSumDefinitionForExpr;
  std::function<bool(const Expr &, BindingInfo &)> inferExplicitSumConstructorBinding;
  std::function<bool(const Expr &)> isStructConstructorValueExpr;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const std::string &,
                     const Expr &,
                     const ExprSubstitutions &,
                     const Expr &,
                     std::string &)>
      resolveBindingReferencePointerTargetType;
};

class TypeCheckerInference {
public:
  TypeCheckerInference(SemanticValidatorState &state,
                       SemanticDiagnostics &diagnostics,
                       NameResolver &nameResolver,
                       EffectChecker &effectChecker,
                       BorrowChecker &borrowChecker,
                       TypeCheckerInferenceHost host);

  void resetForBuild();
  void releaseTransientCaches();
  void resetPostMutationCaches();
  void resetDefinitionCaches();
  void setGraphLocalAutoBenchmarkShadow(std::unique_ptr<GraphLocalAutoBenchmarkShadow> shadow);

  static uint64_t exprMemoFingerprint(const Expr &expr);
  static std::pair<int, int> graphLocalAutoSourceLocation(const Expr &expr);
  GraphLocalAutoKey
  graphLocalAutoBindingKey(std::string_view scopePath, int sourceLine, int sourceColumn) const;
  bool graphBindingIsUsable(const BindingInfo &binding) const;
  bool shouldBypassGraphBindingLookup(const Expr &candidate) const;
  bool lookupGraphLocalAutoBinding(const std::string &scopePath,
                                   const Expr &bindingExpr,
                                   BindingInfo &bindingOut) const;
  bool lookupGraphLocalAutoBinding(const Expr &bindingExpr, BindingInfo &bindingOut) const;
  bool lookupGraphLocalAutoDirectCallFact(const std::string &scopePath,
                                          const Expr &bindingExpr,
                                          std::string &resolvedPathOut,
                                          ReturnKind &returnKindOut) const;
  bool lookupGraphLocalAutoDirectCallFact(const Expr &bindingExpr,
                                          std::string &resolvedPathOut,
                                          ReturnKind &returnKindOut) const;
  bool lookupGraphLocalAutoMethodCallFact(const std::string &scopePath,
                                          const Expr &bindingExpr,
                                          std::string &resolvedPathOut,
                                          ReturnKind &returnKindOut) const;
  bool lookupGraphLocalAutoMethodCallFact(const Expr &bindingExpr,
                                          std::string &resolvedPathOut,
                                          ReturnKind &returnKindOut) const;

  bool resolveStructFieldBinding(const Definition &structDef,
                                 const Expr &fieldStmt,
                                 BindingInfo &bindingOut);
  bool validateSoaVectorElementFieldEnvelopes(const std::string &typeArg,
                                              const std::string &namespacePrefix);
  bool validateOmittedBindingInitializer(const Expr &binding,
                                         const BindingInfo &info,
                                         const std::string &namespacePrefix);
  bool hasStructZeroArgConstructor(const std::string &structPath) const;

  ReturnKind inferExprReturnKind(const Expr &expr,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals);
  ReturnKind inferExprReturnKindImpl(const Expr &expr,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals);
  ReturnKind
  inferControlFlowExprReturnKind(const Expr &expr,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 bool &handled);
  std::string inferStructReturnPath(const Expr &expr,
                                    const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals);
  std::string inferStructReturnPathImpl(const Expr &expr,
                                        const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals);
  bool ensureDefinitionReturnKindReady(const Definition &def);
  bool inferDefinitionReturnKind(const Definition &def);
  bool inferDefinitionReturnKindGraphStep(const Definition &def,
                                          bool finalize,
                                          bool componentHasCycle,
                                          bool &changed);
  bool
  recordDefinitionInferredReturn(const Definition &def,
                                 const Expr *valueExpr,
                                 const std::vector<ParameterInfo> &defParams,
                                 const std::unordered_map<std::string, BindingInfo> &activeLocals,
                                 DefinitionReturnInferenceState &state);
  bool inferDefinitionStatementReturns(const Definition &def,
                                       const std::vector<ParameterInfo> &defParams,
                                       const Expr &stmt,
                                       std::unordered_map<std::string, BindingInfo> &activeLocals,
                                       DefinitionReturnInferenceState &state);
  bool inferUnknownReturnKinds();
  bool inferUnknownReturnKindsGraph();
  void collectGraphLocalAutoBindings(const TypeResolutionGraph &graph);

  bool inferDefinitionReturnBinding(const Definition &def, BindingInfo &bindingOut);
  bool inferDefinitionReturnBindingUncached(const Definition &def, BindingInfo &bindingOut);
  bool inferQueryExprTypeText(const Expr &expr,
                              const std::vector<ParameterInfo> &params,
                              const std::unordered_map<std::string, BindingInfo> &locals,
                              std::string &typeTextOut);

  bool
  canonicalizeInferredCollectionBinding(const Expr *sourceExpr,
                                        const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        BindingInfo &bindingOut);
  bool inferBindingTypeFromInitializer(const Expr &initializer,
                                       const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       BindingInfo &bindingOut,
                                       const Expr *bindingExpr = nullptr);
  bool
  inferBindingTypeFromInitializerImpl(const Expr &initializer,
                                      const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      BindingInfo &bindingOut,
                                      const Expr *bindingExpr);
  bool inferCollectionBindingFromExpr(const Expr &expr,
                                      const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      BindingInfo &bindingOut);
  bool
  inferBuiltinCollectionValueBinding(const Expr &expr,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     BindingInfo &bindingOut);
  bool inferBuiltinPointerBinding(const Expr &expr,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  BindingInfo &bindingOut);
  bool inferCallInitializerBinding(const Expr &initializer,
                                   const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   BindingInfo &bindingOut,
                                   const Expr *bindingExpr = nullptr);
  bool inferResolvedDirectCallBindingType(const std::string &resolvedPath,
                                          BindingInfo &bindingOut) const;

  bool isInferStructTypeName(const std::string &typeName, const std::string &namespacePrefix) const;
  ReturnKind inferReferenceTargetKind(const std::string &templateArg,
                                      const std::string &namespacePrefix) const;
  ReturnKind inferUninitializedTargetKind(const std::string &templateArg,
                                          const std::string &namespacePrefix) const;

  std::string inferStructReturnCollectionPath(const std::string &typeName,
                                              const std::string &typeTemplateArg) const;
  std::string resolveInferStructTypePath(const std::string &typeName,
                                         const std::string &namespacePrefix) const;
  bool
  isInferStructReturnNumericScalarExpr(const Expr &expr,
                                       const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals);
  std::string inferStructReturnPointerTargetTypeText(
      const Expr &pointerExpr,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals);
  std::string normalizeInferStructReturnHelperPath(const std::string &path) const;
  std::vector<std::string>
  inferStructReturnCollectionHelperPathCandidates(const std::string &path) const;
  void pruneInferStructReturnBuiltinVectorAccessCandidates(
      const Expr &candidate,
      const std::string &path,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      std::vector<std::string> &candidates) const;
  std::string specializedExperimentalKeyValueStructReturnPath(
      const std::vector<std::string> &templateArgs) const;

  void prepareInferCollectionDispatchSetup(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const std::string &resolved,
      const std::function<bool(const std::string &, std::string &)> &resolveMethodCallPath,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackCountTarget,
      const std::function<bool(const std::string &, ReturnKind &)> &inferResolvedPathReturnKind,
      const BuiltinCollectionDispatchResolvers &builtinCollectionDispatchResolvers,
      InferCollectionDispatchSetup &setupOut);
  ReturnKind inferLateFallbackReturnKind(const Expr &expr,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const InferLateFallbackBuiltinContext &context,
                                         bool &handled);
  ReturnKind inferResolvedCallReturnKind(const Expr &expr,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const InferResolvedCallContext &context,
                                         bool &handled);
  ReturnKind
  inferPreDispatchCallReturnKind(const Expr &expr,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 InferPreDispatchCallContext &context,
                                 bool &handled);
  ReturnKind
  inferScalarBuiltinReturnKind(const Expr &expr,
                               const std::vector<ParameterInfo> &params,
                               const std::unordered_map<std::string, BindingInfo> &locals,
                               bool &handled);
  bool resolveBuiltinCollectionMethodReturnKind(const std::string &resolvedPath,
                                                const Expr &receiverExpr,
                                                const BuiltinCollectionDispatchResolvers &resolvers,
                                                ReturnKind &kindOut) const;
  bool
  resolveBuiltinCollectionAccessCallReturnKind(const Expr &callExpr,
                                               const BuiltinCollectionDispatchResolvers &resolvers,
                                               ReturnKind &kindOut) const;
  bool resolveBuiltinCollectionCountCapacityReturnKind(
      const Expr &callExpr,
      const BuiltinCollectionCountCapacityDispatchContext &context,
      ReturnKind &kindOut);
  ReturnKind inferBuiltinCollectionDirectCountCapacityReturnKind(
      const Expr &expr,
      const std::string &resolved,
      const BuiltinCollectionDirectCountCapacityContext &context,
      bool &handled);

  EffectFreeSummary effectFreeSummaryForDefinition(const Definition &def);
  bool isOutsideEffectFreeStructConstructor(const std::string &structPath);
  bool isOutsideEffectFreeStatement(const Expr &stmt, EffectFreeContext &ctx, bool &writesThis);
  bool isOutsideEffectFreeExpr(const Expr &expr, EffectFreeContext &ctx, bool &writesThis);
  std::string normalizeEffectFreeCollectionMethodName(const std::string &receiverPath,
                                                      std::string methodName) const;
  std::vector<std::string>
  effectFreeMethodPathCandidatesForReceiver(const std::string &receiverPath,
                                            const std::string &methodName) const;
  std::string preferEffectFreeCollectionHelperPath(const std::string &path) const;
  std::vector<std::string> effectFreeCollectionHelperPathCandidates(const std::string &path) const;
  std::string effectFreeCollectionPathFromType(const std::string &typeName,
                                               const std::string &typeTemplateArg) const;
  std::string effectFreeCollectionPathFromBinding(const BindingInfo &binding) const;
  std::string effectFreeCollectionPathFromCallExpr(const Expr &callExpr) const;
  std::string resolveEffectFreeBareMapCallPath(const Expr &callExpr,
                                               const EffectFreeContext &ctx) const;

  bool resolveResultTypeFromTypeName(const std::string &typeName, ResultTypeInfo &out) const;
  bool resolveResultTypeFromTemplateArg(const std::string &templateArg, ResultTypeInfo &out) const;
  bool resolveResultTypeForExpr(const Expr &expr,
                                const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                ResultTypeInfo &out);
  bool parseOnErrorTransform(const std::vector<Transform> &transforms,
                             const std::string &namespacePrefix,
                             const std::string &context,
                             std::optional<OnErrorHandler> &out);
  bool errorTypesMatch(const std::string &left,
                       const std::string &right,
                       const std::string &namespacePrefix) const;
  bool
  resolveUninitializedStorageBinding(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &storage,
                                     BindingInfo &bindingOut,
                                     bool &resolvedOut);
  bool makeDefinitionValidationContext(const Definition &def, ValidationContext &out);
  ValidationContext makeExecutionValidationContext(const Execution &exec) const;
  ValidationContext buildDefinitionValidationContext(const Definition &def) const;
  ValidationContext buildExecutionValidationContext(const Execution &exec) const;
  bool makeDefinitionValidationState(const Definition &def, ValidationState &out);
  ValidationState makeExecutionValidationState(const Execution &exec) const;
  ValidationState buildDefinitionValidationState(const Definition &def) const;
  ValidationState buildExecutionValidationState(const Execution &exec) const;

  void clearReturnBindingMemo() {
    returnBindingMemo_.clear();
  }
  void clearQueryTextMemo() {
    queryTextMemo_.clear();
  }
  bool queryTypeInferenceExprStackEmpty() const {
    return queryTypeInferenceExprStack_.empty();
  }
  int callSnapshotMemoDepth() const {
    return callSnapshotMemoDepth_;
  }
  void insertLocalBinding(std::unordered_map<std::string, BindingInfo> &locals,
                          const std::string &name,
                          BindingInfo info);

  class CallSnapshotMemoScope {
  public:
    explicit CallSnapshotMemoScope(TypeCheckerInference &inference) : inference_(inference) {
      ++inference_.callSnapshotMemoDepth_;
    }
    ~CallSnapshotMemoScope() {
      if (--inference_.callSnapshotMemoDepth_ == 0) {
        inference_.callSnapshotMemo_.clear();
        inference_.returnBindingMemo_.clear();
        inference_.queryTextMemo_.clear();
      }
    }
    CallSnapshotMemoScope(const CallSnapshotMemoScope &) = delete;
    CallSnapshotMemoScope &operator=(const CallSnapshotMemoScope &) = delete;

  private:
    TypeCheckerInference &inference_;
  };

  bool inferQuerySnapshotData(const std::vector<ParameterInfo> &defParams,
                              const std::unordered_map<std::string, BindingInfo> &activeLocals,
                              const Expr &expr,
                              QuerySnapshotData &out);
  uint64_t
  snapshotEnvironmentHash(const std::vector<ParameterInfo> &defParams,
                          const std::unordered_map<std::string, BindingInfo> &activeLocals) const;
  bool inferCallSnapshotData(const std::vector<ParameterInfo> &defParams,
                             const std::unordered_map<std::string, BindingInfo> &activeLocals,
                             const Expr &expr,
                             CallSnapshotData &out);
  bool
  inferCallSnapshotDataUncached(const std::vector<ParameterInfo> &defParams,
                                const std::unordered_map<std::string, BindingInfo> &activeLocals,
                                const Expr &expr,
                                CallSnapshotData &out);
  bool inferTrySnapshotData(const Definition &def,
                            const std::vector<ParameterInfo> &defParams,
                            const std::unordered_map<std::string, BindingInfo> &activeLocals,
                            const Expr &expr,
                            LocalAutoTrySnapshotData &out);

  const std::unordered_map<GraphLocalAutoKey, GraphLocalAutoFacts, GraphLocalAutoKeyHash> &
  graphLocalAutoFacts() const {
    return graphLocalAutoFacts_;
  }
  const GraphLocalAutoBenchmarkShadow *graphLocalAutoBenchmarkShadow() const {
    return graphLocalAutoBenchmarkShadow_.get();
  }
  std::size_t graphLocalAutoScopePathInternerSize() const {
    return graphLocalAutoScopePathInterner_.size();
  }
  std::size_t effectFreeDefCacheSize() const {
    return effectFreeDefCache_.size();
  }
  std::size_t effectFreeDefCacheBucketCount() const {
    return effectFreeDefCache_.bucket_count();
  }
  std::size_t effectFreeStructCacheSize() const {
    return effectFreeStructCache_.size();
  }
  std::size_t effectFreeStructCacheBucketCount() const {
    return effectFreeStructCache_.bucket_count();
  }
  std::size_t inferenceStackSize() const {
    return inferenceStack_.size();
  }
  std::size_t returnBindingInferenceStackSize() const {
    return returnBindingInferenceStack_.size();
  }
  std::size_t queryTypeInferenceDefinitionStackSize() const {
    return queryTypeInferenceDefinitionStack_.size();
  }
  std::size_t queryTypeInferenceExprStackSize() const {
    return queryTypeInferenceExprStack_.size();
  }
  std::size_t exprReturnMemoSize() const {
    return inferExprReturnKindMemo_.size();
  }
  std::size_t exprReturnMemoBucketCount() const {
    return inferExprReturnKindMemo_.bucket_count();
  }
  std::size_t structReturnMemoSize() const {
    return inferStructReturnMemo_.size();
  }
  std::size_t structReturnMemoBucketCount() const {
    return inferStructReturnMemo_.bucket_count();
  }

  void setAllowRecursiveReturnInference(bool value) {
    allowRecursiveReturnInference_ = value;
  }
  void setDeferUnknownReturnInferenceErrors(bool value) {
    deferUnknownReturnInferenceErrors_ = value;
  }

private:
  struct ExprReturnKindMemoKey {
    const Expr *expr = nullptr;
    const Definition *definitionOwner = nullptr;
    const Execution *executionOwner = nullptr;
    const ParameterInfo *paramsData = nullptr;
    std::size_t paramsSize = 0;
    const void *localsIdentity = nullptr;
    std::size_t localsSize = 0;

    bool operator==(const ExprReturnKindMemoKey &other) const {
      return expr == other.expr && definitionOwner == other.definitionOwner &&
             executionOwner == other.executionOwner && paramsData == other.paramsData &&
             paramsSize == other.paramsSize && localsIdentity == other.localsIdentity &&
             localsSize == other.localsSize;
    }
  };

  struct ExprReturnKindMemoKeyHash {
    std::size_t operator()(const ExprReturnKindMemoKey &key) const {
      std::size_t hash = std::hash<const Expr *>{}(key.expr);
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<const ParameterInfo *>{}(key.paramsData) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.paramsSize) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^=
          std::hash<const void *>{}(key.localsIdentity) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.localsSize) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };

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
      return expr == other.expr && definitionOwner == other.definitionOwner &&
             executionOwner == other.executionOwner && paramsData == other.paramsData &&
             paramsSize == other.paramsSize && localsIdentity == other.localsIdentity &&
             localsSize == other.localsSize;
    }
  };

  struct ExprStructReturnMemoKeyHash {
    std::size_t operator()(const ExprStructReturnMemoKey &key) const {
      std::size_t hash = std::hash<const Expr *>{}(key.expr);
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<const ParameterInfo *>{}(key.paramsData) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.paramsSize) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^=
          std::hash<const void *>{}(key.localsIdentity) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      hash ^= std::hash<std::size_t>{}(key.localsSize) + 0x9e3779b9 + (hash << 6) + (hash >> 2);
      return hash;
    }
  };

  struct ExprBindingMemoValue {
    bool ok = false;
    BindingInfo binding;
    uint64_t localsRevision = 0;
    uint64_t fingerprint = 0;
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
      return structDefinition == other.structDefinition && fieldName == other.fieldName &&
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

  struct ReturnBindingMemoEntry {
    bool ok = false;
    BindingInfo binding;
  };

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
      hash ^= std::hash<const Definition *>{}(key.definitionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      hash ^= std::hash<const Execution *>{}(key.executionOwner) + 0x9e3779b9 + (hash << 6) +
              (hash >> 2);
      return hash;
    }
  };

  struct CallSnapshotMemoEntry {
    bool ok = false;
    CallSnapshotData data;
  };

  SemanticValidatorState &state_;
  SemanticDiagnostics &diagnostics_;
  NameResolver &nameResolver_;
  EffectChecker &effectChecker_;
  BorrowChecker &borrowChecker_;
  TypeCheckerInferenceHost host_;

  bool allowRecursiveReturnInference_ = true;
  bool deferUnknownReturnInferenceErrors_ = false;
  mutable SymbolInterner graphLocalAutoScopePathInterner_;
  std::unique_ptr<GraphLocalAutoBenchmarkShadow> graphLocalAutoBenchmarkShadow_;
  std::unordered_map<GraphLocalAutoKey, GraphLocalAutoFacts, GraphLocalAutoKeyHash>
      graphLocalAutoFacts_;
  std::unordered_set<std::string> inferenceStack_;
  std::unordered_set<std::string> returnBindingInferenceStack_;
  std::unordered_map<const Definition *, ReturnBindingMemoEntry> returnBindingMemo_;
  uint64_t inferenceCycleHits_ = 0;
  std::unordered_map<QueryTextMemoKey, QueryTextMemoEntry, QueryTextMemoKeyHash> queryTextMemo_;
  std::unordered_set<std::string> queryTypeInferenceDefinitionStack_;
  std::unordered_set<const Expr *> queryTypeInferenceExprStack_;
  std::unordered_map<std::string, EffectFreeSummary> effectFreeDefCache_;
  std::unordered_set<std::string> effectFreeDefStack_;
  std::unordered_map<std::string, bool> effectFreeStructCache_;
  std::unordered_set<std::string> effectFreeStructStack_;
  std::unordered_map<ExprReturnKindMemoKey, ExprReturnKindMemoValue, ExprReturnKindMemoKeyHash>
      inferExprReturnKindMemo_;
  std::
      unordered_map<ExprStructReturnMemoKey, ExprStructReturnMemoValue, ExprStructReturnMemoKeyHash>
          inferStructReturnMemo_;
  std::unordered_map<StructFieldReturnKindMemoKey, ReturnKind, StructFieldReturnKindMemoKeyHash>
      structFieldReturnKindMemo_;
  std::unordered_map<const Expr *, BindingInfo> structFieldBindingMemo_;
  // The binding inferred from an initializer, by expression and scope (the same key as the return-kind memo): a
  // receiver chain `a.items[i].items[j]` asks for the binding of each prefix from several resolvers.
  std::unordered_map<ExprReturnKindMemoKey, ExprBindingMemoValue, ExprReturnKindMemoKeyHash>
      inferBindingTypeMemo_;
  std::unordered_map<CallSnapshotMemoKey, CallSnapshotMemoEntry, CallSnapshotMemoKeyHash>
      callSnapshotMemo_;
  int callSnapshotMemoDepth_ = 0;

public:
  bool inferQuerySnapshotFactsReady() const {
    return inferenceCycleHits_ == 0;
  }
};

} // namespace primec::semantics
