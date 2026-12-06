#pragma once

  bool validateStatement(const std::vector<ParameterInfo> &params,
                         std::unordered_map<std::string, BindingInfo> &locals,
                         const Expr &stmt,
                         ReturnKind returnKind,
                         bool allowReturn,
                         bool allowBindings,
                         bool *sawReturn,
                         const std::string &namespacePrefix,
                         const std::vector<Expr> *enclosingStatements = nullptr,
                         size_t statementIndex = 0,
                         bool allowCompileTimeTypeBindings = false);
  bool validateBindingStatement(const std::vector<ParameterInfo> &params,
                                std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &stmt,
                                bool allowBindings,
                                const std::string &namespacePrefix,
                                bool allowCompileTimeTypeBindings,
                                bool &handled);
  void insertLocalBinding(std::unordered_map<std::string, BindingInfo> &locals,
                          const std::string &name,
                          BindingInfo info);
  uint64_t currentLocalBindingMemoRevision(const void *localsIdentity) const;
  void bumpLocalBindingMemoRevision(const void *localsIdentity);
  bool validatePathSpaceComputeBuiltinStatement(const std::vector<ParameterInfo> &params,
                                                const std::unordered_map<std::string, BindingInfo> &locals,
                                                const Expr &stmt,
                                                bool &handled);
  bool validateControlFlowStatement(const std::vector<ParameterInfo> &params,
                                    std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &stmt,
                                    ReturnKind returnKind,
                                    bool allowReturn,
                                    bool allowBindings,
                                    bool *sawReturn,
                                    const std::string &namespacePrefix,
                                    const std::vector<Expr> *enclosingStatements,
                                    size_t statementIndex,
                                    bool &handled);
  bool validatePickStatement(const std::vector<ParameterInfo> &params,
                             std::unordered_map<std::string, BindingInfo> &locals,
                             const Expr &stmt,
                             ReturnKind returnKind,
                             bool allowReturn,
                             bool allowBindings,
                             bool *sawReturn,
                             const std::string &namespacePrefix,
                             const std::vector<Expr> *enclosingStatements,
                             size_t statementIndex,
                             bool &handled);
  bool validateReturnStatement(const std::vector<ParameterInfo> &params,
                               std::unordered_map<std::string, BindingInfo> &locals,
                               const Expr &stmt,
                               ReturnKind returnKind,
                               bool allowReturn,
                               bool *sawReturn,
                               const std::string &namespacePrefix);
  bool validateStatementBodyArguments(const std::vector<ParameterInfo> &params,
                                      std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &stmt,
                                      ReturnKind returnKind,
                                      const std::string &namespacePrefix,
                                      const std::vector<Expr> *enclosingStatements,
                                      size_t statementIndex,
                                      bool &handled);
  std::string preferVectorStdlibHelperPath(const std::string &path) const;
  bool statementAlwaysReturns(const Expr &stmt);
  bool blockAlwaysReturns(const std::vector<Expr> &statements);

  std::unordered_set<std::string> resolveEffects(const std::vector<Transform> &transforms, bool isEntry) const;
  bool validateCapabilitiesSubset(const std::vector<Transform> &transforms, const std::string &context);
  bool resolveExecutionEffects(const Expr &expr, std::unordered_set<std::string> &effectsOut);
  // Every effect a definition of the program names and every effect a builtin asks for: the active effects of a
  // place whose effects belong to another definition (a struct field's default initializer runs in whatever
  // constructs the struct).
  const std::unordered_set<std::string> &everyEffectName();
  bool validateCalleeEffects(const Expr &expr, const Definition &callee);
  bool validateFunctionBoxEffects(const Expr &expr, const Expr *diagnosticSite = nullptr);
  bool validateExprTreeFunctionBoxEffects(const Expr &expr, const Expr &diagnosticSite);
  // True when `effect` is active in the definition being validated; records the demand either way.
  bool requireEffect(const std::string &effect);
  // The definition the effect recording attributes to (a lambda body counts for the definition it is written in);
  // empty outside a definition.
  std::string effectRecordingOwner() const;
  bool exprUsesName(const Expr &expr, const std::string &name) const;
  bool statementsUseNameFrom(const std::vector<Expr> &statements, size_t startIndex, const std::string &name) const;
  struct BorrowLivenessRange {
    const std::vector<Expr> *statements = nullptr;
    size_t startIndex = 0;
  };
  void expireReferenceBorrowsForRanges(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const std::vector<BorrowLivenessRange> &ranges);
  void expireReferenceBorrowsForRemainder(const std::vector<ParameterInfo> &params,
                                          const std::unordered_map<std::string, BindingInfo> &locals,
                                          const std::vector<Expr> &statements,
                                          size_t nextIndex);
  bool hasActiveBorrowAfterCurrentPointerWrite(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &writeExpr,
      const std::string &rootName,
      const std::string &ignoreBorrowName) const;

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
    std::unordered_set<std::string> movedBindings;
    // Where each binding was moved into a `move` parameter (the argument node and its source
    // position); validating that argument again, also as a copy (return inference revalidates
    // calls), does not count as a second use.
    struct MoveArgumentSite {
      const Expr *node = nullptr;
      int line = 0;
      int column = 0;
      bool matches(const Expr &expr) const {
        return &expr == node ||
               (line > 0 && expr.sourceLine == line && expr.sourceColumn == column);
      }
    };
    std::unordered_map<std::string, MoveArgumentSite> moveArgumentSites;
    // Payload bindings of the `pick` arms being validated whose sum somebody else owns (a borrowed
    // parameter, a field, an element): they cannot be moved out or returned.
    std::unordered_set<std::string> lentPickPayloadBinders;
    std::unordered_set<std::string> endedReferenceBorrows;
    std::vector<BorrowLivenessRange> tailLivenessRanges;
    const Expr *currentBorrowStatement = nullptr;
    std::unordered_map<std::string, std::string> compileTimeTypeLocals;
    struct TaskHandleState {
      std::string resultType;
      bool live = false;
      bool waited = false;
      int waitLine = 0;
      int waitColumn = 0;
    };
    std::unordered_map<std::string, TaskHandleState> taskHandles;
    int taskHandleRecordingSuppressionDepth = 0;
  };

  struct SuppressTaskHandleRecordingScope {
    ValidationState &state;
    explicit SuppressTaskHandleRecordingScope(ValidationState &stateIn) : state(stateIn) {
      ++state.taskHandleRecordingSuppressionDepth;
    }
    ~SuppressTaskHandleRecordingScope() {
      --state.taskHandleRecordingSuppressionDepth;
    }
  };

  struct BorrowContinuationScope {
    ValidationState &state;
    size_t previousRangeCount = 0;
    const Expr *previousStatement = nullptr;
    BorrowContinuationScope(ValidationState &stateIn, const Expr *statementIn)
        : state(stateIn), previousRangeCount(stateIn.tailLivenessRanges.size()),
          previousStatement(stateIn.currentBorrowStatement) {
      state.currentBorrowStatement = statementIn;
    }
    void push(const std::vector<Expr> *statements, size_t startIndex) {
      if (statements != nullptr && startIndex < statements->size()) {
        state.tailLivenessRanges.push_back(BorrowLivenessRange{statements, startIndex});
      }
    }
    ~BorrowContinuationScope() {
      state.tailLivenessRanges.resize(previousRangeCount);
      state.currentBorrowStatement = previousStatement;
    }
  };

  bool exprHasExecutionTransform(const Expr &expr, std::string_view name) const;
  bool isTaskSpawnExpr(const Expr &expr) const;
  bool isTaskWaitExpr(const Expr &expr) const;
  bool isTaskTypeCarrierExpr(const Expr &expr) const;
  bool isTaskBinding(const BindingInfo &binding, std::string *resultTypeOut = nullptr) const;
  bool inferTaskSpawnCallBinding(const Expr &spawnedCall,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 BindingInfo &bindingOut);
  bool inferTaskSpawnBinding(const Expr &expr,
                             const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             BindingInfo &bindingOut);
  bool inferTaskWaitBinding(const Expr &expr,
                            const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            BindingInfo &bindingOut) const;
  ReturnKind taskResultReturnKind(std::string_view resultType,
                                  const std::string &namespacePrefix) const;
  bool validateTaskSpawnExpr(const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             const Expr &expr,
                             const std::vector<Expr> *enclosingStatements = nullptr,
                             size_t statementIndex = 0);
  bool validateTaskSpawnCall(const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             const Expr &diagnosticExpr,
                             const Expr &spawnedCall,
                             const std::vector<Expr> *enclosingStatements,
                             size_t statementIndex);
  // Every argument of a spawned call must be sendable (docs/MultithreadingPrototype.md, Sendable Values): checked on
  // the concrete parameter types of the callee instance that receive the arguments.
  bool validateTaskSpawnArgumentsSendable(const std::vector<ParameterInfo> &params,
                                          const std::unordered_map<std::string, BindingInfo> &locals,
                                          const Expr &spawnedCall);
  // A `Function` is sendable by construction: a closure converted to one (`/__fn_box(closure)`, explicit or at an
  // implicit site) must have only sendable captures, checked on the concrete closure struct of the box instance.
  bool validateFunctionBoxSendable(const Expr &expr);
  // The validator's struct, sum and field-type lookups for `sendableViolation`.
  SendableTypeLookup sendableTypeLookup();
  // A readable type for diagnostics: template instances as `Name<Args>`, struct paths by their leaf.
  std::string diagnosticTypeText(const std::string &typeText);
  // `/consume<Slice<i32>>` for a template instance, else the definition path.
  std::string diagnosticDefinitionText(const std::string &path);
  // ` (instantiated from /relay<Slice<i32>>, instantiated from /main)` for a template instance, else empty.
  std::string diagnosticInstantiationChain(const std::string &path);
  bool validateTaskWaitExpr(const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            const Expr &expr);
  bool validateTaskTypeCarrierExpr(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &expr,
                                   const std::vector<Expr> *enclosingStatements,
                                   size_t statementIndex);
  void recordTaskHandleBinding(const std::string &name, const BindingInfo &binding);
  bool validateTaskHandleEscapeExpr(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &expr,
                                    const Expr &diagnosticExpr);
  bool validateTaskHandleArgumentEscapes(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr);
  bool validateTaskHandleReturnEscape(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &returnExpr,
                                      const Expr &returnStmt);
  bool checkBranchLocalTaskHandles(
      const std::unordered_map<std::string, ValidationState::TaskHandleState> &taskHandlesBefore,
      const std::unordered_map<std::string, ValidationState::TaskHandleState> &branchTaskHandles,
      const Expr &branchExpr);
  void mergeIfTaskHandles(
      const std::unordered_map<std::string, ValidationState::TaskHandleState> &taskHandlesBefore,
      const std::unordered_map<std::string, ValidationState::TaskHandleState> &thenTaskHandles,
      bool thenReturns,
      const std::unordered_map<std::string, ValidationState::TaskHandleState> &elseTaskHandles,
      bool elseReturns);
  bool validateNoLiveTaskHandlesAtReturn(const Expr &returnStmt);
  bool validateNoLiveTaskHandlesAtDefinitionEnd();

  bool parseTransformArgumentExpr(const std::string &text, const std::string &namespacePrefix, Expr &out);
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
  bool errorTypesMatch(const std::string &left, const std::string &right, const std::string &namespacePrefix) const;
  bool resolveUninitializedStorageBinding(const std::vector<ParameterInfo> &params,
                                          const std::unordered_map<std::string, BindingInfo> &locals,
                                          const Expr &storage,
                                          BindingInfo &bindingOut,
                                          bool &resolvedOut);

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

  EffectFreeSummary effectFreeSummaryForDefinition(const Definition &def);
  std::string normalizeEffectFreeCollectionMethodName(const std::string &receiverPath,
                                                      std::string methodName) const;
  std::vector<std::string> effectFreeMethodPathCandidatesForReceiver(const std::string &receiverPath,
                                                                     const std::string &methodName) const;
  std::string preferEffectFreeCollectionHelperPath(const std::string &path) const;
  std::vector<std::string> effectFreeCollectionHelperPathCandidates(const std::string &path) const;
  std::string effectFreeCollectionPathFromType(const std::string &typeName,
                                               const std::string &typeTemplateArg) const;
  std::string effectFreeCollectionPathFromBinding(const BindingInfo &binding) const;
  std::string effectFreeCollectionPathFromCallExpr(const Expr &callExpr) const;
  std::string resolveEffectFreeBareMapCallPath(const Expr &callExpr, const EffectFreeContext &ctx) const;
  bool isOutsideEffectFreeStatement(const Expr &stmt, EffectFreeContext &ctx, bool &writesThis);
  bool isOutsideEffectFreeExpr(const Expr &expr, EffectFreeContext &ctx, bool &writesThis);

  // Validation of a binding statement: ordered rules over a BindingContext, with the lookups they
  // share as members that take it explicitly. Rules: SemanticsValidatorBinding*Rules.cpp; lookups:
  // SemanticsValidatorBindingHelpers.cpp.
  bool failBindingDiagnostic(BindingContext &ctx, std::string message);
  bool isStandaloneSoaFieldViewInitializer(BindingContext &ctx);
  std::optional<bool> validateAndRecordTargetTypedSumInitializer(BindingContext &ctx);
  bool isTargetTypedSumInitializerSyntax(BindingContext &ctx);
  const BindingInfo *resolveNamedBinding(BindingContext &ctx, const std::string &name);
  bool resolvePointerRoot(BindingContext &ctx, const Expr &expr, std::string &rootOut);
  bool resolveStorageRootExpr(BindingContext &ctx, const Expr &expr, std::string &rootOut);
  friend struct BindingContext;
  bool isEmptyBuiltinBlockInitializer(const Expr &candidate);
  PhaseStatus checkBindingForm(BindingContext &ctx);
  PhaseStatus parseBindingTypeAndInitializer(BindingContext &ctx);
  PhaseStatus validateBindingInitializer(BindingContext &ctx);
  PhaseStatus resolveBindingStorageRoots(BindingContext &ctx);
  PhaseStatus recordSoaFieldViewBinding(BindingContext &ctx);
  PhaseStatus recordBinding(BindingContext &ctx);

  // Validation of a `Reference<T>` binding: ordered rules over a context, with helpers that take it
  // explicitly. Rules: SemanticsValidatorBindingReferenceRules.cpp; helpers: ...ReferenceResolver.cpp.
  friend struct BindingReferenceContext;
  PhaseStatus validateBindingReference(BindingContext &ctx);
  PhaseStatus classifyReferenceInitializer(BindingReferenceContext &ctx);
  PhaseStatus bindReferenceRoot(BindingReferenceContext &ctx);
  bool resolveDirectBorrowStorageTargetType(BindingReferenceContext &ctx,
                                            const Expr &expr,
                                            std::string &targetOut);
  bool
  resolvePointerTargetType(BindingReferenceContext &ctx, const Expr &expr, std::string &targetOut);
  bool resolveBorrowRoot(BindingReferenceContext &ctx,
                         const std::string &targetName,
                         std::string &rootOut);
  bool appendCallSubstitutions(BindingReferenceContext &ctx,
                               const Expr &callExpr,
                               const ExprSubstitutions &baseSubstitutions,
                               ExprSubstitutions &extendedSubstitutions,
                               const Expr *&returnedValueExprOut);
  bool resolveConcreteCallPath(BindingReferenceContext &ctx,
                               const Expr &callExpr,
                               std::string &resolvedPathOut);
  bool resolveReceiverRootExpr(BindingReferenceContext &ctx,
                               const Expr &expr,
                               const ExprSubstitutions &substitutions,
                               std::string &rootOut);
  bool resolveStandaloneRefRootExpr(BindingReferenceContext &ctx,
                                    const Expr &expr,
                                    const ExprSubstitutions &substitutions,
                                    std::string &rootOut);
  bool isStandaloneRefCall(BindingReferenceContext &ctx, const Expr &expr);
  bool hasBorrowConflictForRoot(BindingReferenceContext &ctx,
                                const std::string &borrowRoot,
                                bool requestMutable);
  bool isMutableRootBinding(BindingReferenceContext &ctx, const std::string &borrowRoot);
  bool
  resolveBorrowRootExpr(BindingReferenceContext &ctx, const Expr &targetExpr, std::string &rootOut);
