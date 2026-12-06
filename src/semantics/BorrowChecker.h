#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "SemanticsHelpers.h"
#include "SemanticsSendable.h"
#include "primec/ast/Ast.h"
#include "primec/semantics/Semantics.h"

namespace primec::semantics {

struct BorrowLivenessRange {
  const std::vector<Expr> *statements = nullptr;
  size_t startIndex = 0;
};

struct MoveArgumentSite {
  const Expr *node = nullptr;
  int line = 0;
  int column = 0;

  bool matches(const Expr &expr) const {
    return &expr == node || (line > 0 && expr.sourceLine == line && expr.sourceColumn == column);
  }
};

struct TaskHandleState {
  std::string resultType;
  bool live = false;
  bool waited = false;
  int waitLine = 0;
  int waitColumn = 0;
};

// Who owns what a `pick` arm's payload binding stands for (docs/spec/value-lifecycle.md).
enum class PickPayloadOwner { Untracked, Binding, Lent };

struct BorrowCheckerState {
  std::unordered_set<std::string> movedBindings;
  std::unordered_map<std::string, MoveArgumentSite> moveArgumentSites;
  std::unordered_set<std::string> lentPickPayloadBinders;
  std::unordered_set<std::string> endedReferenceBorrows;
  std::vector<BorrowLivenessRange> tailLivenessRanges;
  const Expr *currentBorrowStatement = nullptr;
  std::unordered_map<std::string, TaskHandleState> taskHandles;
  int taskHandleRecordingSuppressionDepth = 0;
};

struct MovedScope {
  BorrowCheckerState &state;
  std::unordered_set<std::string> previous;

  MovedScope(BorrowCheckerState &stateIn, std::unordered_set<std::string> nextIn)
      : state(stateIn), previous(std::move(stateIn.movedBindings)) {
    state.movedBindings = std::move(nextIn);
  }

  ~MovedScope() {
    state.movedBindings = std::move(previous);
  }
};

struct BorrowEndScope {
  BorrowCheckerState &state;
  std::unordered_set<std::string> previous;

  BorrowEndScope(BorrowCheckerState &stateIn, std::unordered_set<std::string> nextIn)
      : state(stateIn), previous(std::move(stateIn.endedReferenceBorrows)) {
    state.endedReferenceBorrows = std::move(nextIn);
  }

  ~BorrowEndScope() {
    state.endedReferenceBorrows = std::move(previous);
  }
};

struct SuppressTaskHandleRecordingScope {
  BorrowCheckerState &state;

  explicit SuppressTaskHandleRecordingScope(BorrowCheckerState &stateIn) : state(stateIn) {
    ++state.taskHandleRecordingSuppressionDepth;
  }

  ~SuppressTaskHandleRecordingScope() {
    --state.taskHandleRecordingSuppressionDepth;
  }
};

struct BorrowContinuationScope {
  BorrowCheckerState &state;
  size_t previousRangeCount = 0;
  const Expr *previousStatement = nullptr;

  BorrowContinuationScope(BorrowCheckerState &stateIn, const Expr *statementIn)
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

struct BorrowContext {
  BorrowCheckerState &state;
  std::string_view definitionPath;
  bool definitionIsUnsafe = false;
  const Definition *currentDefinition = nullptr;
};

struct BorrowReadContext {
  const BorrowCheckerState &state;
  std::string_view definitionPath;
  bool definitionIsUnsafe = false;
  const Definition *currentDefinition = nullptr;

  BorrowReadContext(const BorrowContext &ctx)
      : state(ctx.state), definitionPath(ctx.definitionPath),
        definitionIsUnsafe(ctx.definitionIsUnsafe), currentDefinition(ctx.currentDefinition) {
  }

  BorrowReadContext(const BorrowCheckerState &stateIn,
                    std::string_view definitionPathIn,
                    bool definitionIsUnsafeIn = false,
                    const Definition *currentDefinitionIn = nullptr)
      : state(stateIn), definitionPath(definitionPathIn), definitionIsUnsafe(definitionIsUnsafeIn),
        currentDefinition(currentDefinitionIn) {
  }
};

struct BorrowCheckerHost {
  const std::unordered_map<std::string, const Definition *> &defMap;
  const std::unordered_map<std::string, std::vector<ParameterInfo>> &paramsByDef;
  const std::unordered_set<std::string> &structNames;
  const std::unordered_set<std::string> &sumNames;
  const std::unordered_map<std::string, std::string> &importAliases;
  std::function<std::string(const Expr &)> resolveCalleePath;
  std::function<std::string(const std::vector<ParameterInfo> &,
                            const std::unordered_map<std::string, BindingInfo> &,
                            const Expr &,
                            const std::string &)>
      resolveExprConcreteCallPath;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const std::string &,
                     const Expr &,
                     const std::string &,
                     std::string &,
                     bool &)>
      resolveMethodTarget;
  std::function<bool(std::string_view)> hasDefinitionFamilyPath;
  std::function<bool(const Definition &, const Expr &, BindingInfo &)> resolveStructFieldBinding;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const Expr &,
                     const std::string &,
                     BindingInfo &)>
      resolveExprStructFieldBinding;
  std::function<const Definition *(const std::string &, const std::string &)>
      resolveSumDefinitionForTypeText;
  std::function<std::string(const Expr &,
                            const std::vector<ParameterInfo> &,
                            const std::unordered_map<std::string, BindingInfo> &)>
      inferStructReturnPath;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     std::string &)>
      inferQueryExprTypeText;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     BindingInfo &)>
      inferCallInitializerBinding;
  std::function<bool(const Definition &, BindingInfo &)> inferDefinitionReturnBinding;
  std::function<ReturnKind(const Expr &,
                           const std::vector<ParameterInfo> &,
                           const std::unordered_map<std::string, BindingInfo> &)>
      inferExprReturnKind;
  std::function<std::string(ReturnKind)> typeNameForReturnKind;
  std::function<std::string(const BindingInfo &)> expectedBindingTypeText;
  std::function<std::string(const std::vector<ParameterInfo> &,
                            const std::unordered_map<std::string, BindingInfo> &,
                            const Expr &,
                            const std::string &)>
      valueTypeMismatch;
  std::function<std::string(const std::string &)> normalizeCollectionTypePath;
  std::function<bool(const std::string &, const std::string &, const std::string &)>
      errorTypesMatch;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const Expr &,
                     const std::vector<Expr> *,
                     size_t)>
      validateExpr;
  std::function<bool(const Expr &, std::string &)> getVectorMutatorHelperName;
  std::function<const Expr *(const Expr &, bool)> getEnvelopeValueExpr;
  std::function<const Expr *(const Expr &)> getIfBlockEnvelopeValueExpr;
  std::function<size_t(const std::unordered_map<std::string, BindingInfo> &, const std::string &)>
      localDeclarationDepth;
  std::function<bool(const std::function<bool()> &)> runWithPreservedDiagnostic;
  std::function<bool(const std::string &)> requireEffect;
  std::function<void(std::string_view, const Expr &, bool)> noteVectorElementPlaces;
  std::function<bool(const Expr &, std::string)> failExprDiagnostic;
  std::function<bool(const Definition &, std::string)> failDefinitionDiagnostic;
  std::function<bool(std::string)> failUncontextualizedDiagnostic;
};

// Standalone borrow, liveness, move-only, escape, and task-handle checker.
class BorrowChecker {
public:
  explicit BorrowChecker(BorrowCheckerHost host);

  // Borrow expiry and active-borrow queries.
  static bool isBorrowTrackedBindingType(const BindingInfo &binding);
  static std::string referenceRootForBorrowBinding(const std::string &bindingName,
                                                   const BindingInfo &binding);
  static const Expr *containerPlaceRoot(const Expr &place);
  static void forgetMovedBinding(const std::string &name, BorrowCheckerState &state);
  static void resetTransientState(BorrowCheckerState &state);

  bool exprUsesName(const Expr &expr, const std::string &name) const;
  bool statementsUseNameFrom(const std::vector<Expr> &statements,
                             size_t startIndex,
                             const std::string &name) const;
  void expireReferenceBorrowsForRanges(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const std::vector<BorrowLivenessRange> &ranges,
                                       BorrowCheckerState &state) const;
  void
  expireReferenceBorrowsForRemainder(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const std::vector<Expr> &statements,
                                     size_t nextIndex,
                                     BorrowCheckerState &state) const;
  bool hasActiveBorrowAfterCurrentPointerWrite(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &writeExpr,
      const std::string &rootName,
      const std::string &ignoreBorrowName,
      const BorrowReadContext &ctx) const;
  std::string activeBorrowSinkOf(const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const std::string &name,
                                 const std::string &ignoreBorrowName,
                                 bool includePointers,
                                 const BorrowReadContext &ctx) const;
  bool hasBorrowConflictForRoot(const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                const std::string &borrowRoot,
                                bool requestMutable,
                                const BorrowReadContext &ctx) const;
  bool hasActiveBorrowForRoot(const std::vector<ParameterInfo> &params,
                              const std::unordered_map<std::string, BindingInfo> &locals,
                              const std::string &borrowRoot,
                              const std::string &ignoreBorrowName,
                              const BorrowReadContext &ctx) const;

  // Container views, resource ownership, move-only, and builtin vector mutation checks.
  bool isOwningBorrowedParameter(const std::vector<ParameterInfo> &params,
                                 const Expr &expr,
                                 const std::string &namespacePrefix,
                                 const BorrowReadContext &ctx) const;
  PickPayloadOwner pickPayloadOwner(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &subject,
                                    const BindingInfo &payloadBinding,
                                    const std::string &namespacePrefix,
                                    const BorrowReadContext &ctx) const;
  void markContainerViewBinding(const std::vector<ParameterInfo> &params,
                                std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &bindingStmt,
                                std::string_view definitionPath) const;
  std::string liveContainerViewOf(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const std::string &rootName,
                                  const BorrowReadContext &ctx) const;
  bool bindingOwnsResources(const BindingInfo &binding,
                            const std::string &namespacePrefix,
                            std::string_view definitionPath) const;
  bool fieldChainOwnsContainer(const std::string &structTypeText,
                               const std::string &namespacePrefix,
                               const std::vector<std::string> &fields,
                               std::string_view definitionPath) const;
  std::string moveOnlyPlaceType(const Expr &value,
                                const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                const BorrowReadContext &ctx) const;
  bool failIfMoveOnlyCopy(const Expr &diagnosticExpr,
                          const Expr &value,
                          const std::vector<ParameterInfo> &params,
                          const std::unordered_map<std::string, BindingInfo> &locals,
                          const BorrowReadContext &ctx) const;
  std::string useAfterMoveMessage(const std::string &name,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const BorrowReadContext &ctx) const;
  bool
  recordMovedBinding(const Expr &site, const std::string &name, BorrowCheckerState &state) const;
  bool movedAtOtherSite(const std::string &name,
                        const Expr &site,
                        const BorrowCheckerState &state) const;
  std::string stdlibVectorElementTypeText(const std::string &vectorStructPath) const;
  bool checkBuiltinVectorMutation(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const Expr &expr,
                                  const BorrowContext &ctx) const;

  // Reference and pointer escape analysis.
  bool isUnsafeReferenceExpr(const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             const Expr &expr) const;
  bool resolveEscapingReferenceRoot(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &expr,
                                    std::string &rootOut) const;
  bool reportReferenceAssignmentEscape(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const std::string &sinkName,
                                       const Expr &rhsExpr,
                                       bool definitionIsUnsafe) const;
  bool resolveEscapingLocalPointerRoot(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const Expr &expr,
                                       std::string &rootOut) const;
  bool
  resolveParameterRootedAssignmentSink(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const Expr &target,
                                       std::string &sinkOut) const;
  bool resolveOutlivingLocalSink(const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const Expr &target,
                                 const std::string &localRoot,
                                 bool includeParameters,
                                 std::string &sinkOut) const;
  bool reportVectorMutatorPointerEscape(const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        const Expr &expr,
                                        bool definitionIsUnsafe) const;
  bool reportAssignmentValueEscape(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &assignExpr,
                                   const BorrowReadContext &ctx) const;
  bool resolveReferenceEscapeSink(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const std::string &targetName,
                                  std::string &sinkOut) const;

  // Task handles and sendability checks.
  bool exprHasExecutionTransform(const Expr &expr, std::string_view name) const;
  bool isTaskSpawnExpr(const Expr &expr) const;
  bool isTaskWaitExpr(const Expr &expr) const;
  bool isTaskTypeCarrierExpr(const Expr &expr) const;
  bool isTaskBinding(const BindingInfo &binding, std::string *resultTypeOut = nullptr) const;
  ReturnKind taskResultReturnKind(std::string_view resultType,
                                  const std::string &namespacePrefix) const;
  bool inferTaskSpawnCallBinding(const Expr &spawnedCall,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 BindingInfo &bindingOut) const;
  bool inferTaskSpawnBinding(const Expr &expr,
                             const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             BindingInfo &bindingOut) const;
  bool inferTaskWaitBinding(const Expr &expr,
                            const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            BindingInfo &bindingOut) const;
  bool validateTaskSpawnExpr(const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             const Expr &expr,
                             const std::vector<Expr> *enclosingStatements = nullptr,
                             size_t statementIndex = 0) const;
  bool validateTaskSpawnCall(const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             const Expr &diagnosticExpr,
                             const Expr &spawnedCall,
                             const std::vector<Expr> *enclosingStatements,
                             size_t statementIndex) const;
  bool
  validateTaskSpawnArgumentsSendable(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &spawnedCall) const;
  bool validateFunctionBoxSendable(const Expr &expr) const;
  SendableTypeLookup sendableTypeLookup() const;
  std::string diagnosticTypeText(const std::string &typeText) const;
  std::string diagnosticDefinitionText(const std::string &path) const;
  std::string diagnosticInstantiationChain(const std::string &path) const;
  bool validateTaskWaitExpr(const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            const Expr &expr,
                            BorrowCheckerState &state) const;
  bool validateTaskTypeCarrierExpr(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &expr,
                                   const std::vector<Expr> *enclosingStatements,
                                   size_t statementIndex) const;
  void recordTaskHandleBinding(const std::string &name,
                               const BindingInfo &binding,
                               BorrowCheckerState &state) const;
  bool validateTaskHandleEscapeExpr(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &expr,
                                    const Expr &diagnosticExpr) const;
  bool validateTaskHandleArgumentEscapes(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         BorrowCheckerState &state) const;
  bool validateTaskHandleReturnEscape(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &returnExpr,
                                      const Expr &returnStmt) const;
  bool checkBranchLocalTaskHandles(
      const std::unordered_map<std::string, TaskHandleState> &taskHandlesBefore,
      const std::unordered_map<std::string, TaskHandleState> &branchTaskHandles,
      const Expr &branchExpr) const;
  void mergeIfTaskHandles(const std::unordered_map<std::string, TaskHandleState> &taskHandlesBefore,
                          const std::unordered_map<std::string, TaskHandleState> &thenTaskHandles,
                          bool thenReturns,
                          const std::unordered_map<std::string, TaskHandleState> &elseTaskHandles,
                          bool elseReturns,
                          BorrowCheckerState &state) const;
  bool validateNoLiveTaskHandlesAtReturn(const Expr &returnStmt,
                                         const BorrowCheckerState &state) const;
  bool validateNoLiveTaskHandlesAtDefinitionEnd(const BorrowReadContext &ctx) const;

private:
  BorrowCheckerHost host_;
};

} // namespace primec::semantics
