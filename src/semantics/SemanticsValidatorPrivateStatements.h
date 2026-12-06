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
  bool isMutableRootBinding(BindingReferenceContext &ctx, const std::string &borrowRoot);
  bool
  resolveBorrowRootExpr(BindingReferenceContext &ctx, const Expr &targetExpr, std::string &rootOut);
