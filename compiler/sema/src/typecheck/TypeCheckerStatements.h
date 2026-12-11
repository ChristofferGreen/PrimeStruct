#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ownership/BorrowChecker.h"
#include "effects/EffectChecker.h"
#include "validator/SemanticDiagnostics.h"
#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"

namespace primec::semantics {

class NameResolver;
class TypeCheckerExprs;
class TypeCheckerInference;
struct BindingContext;
struct BindingReferenceContext;

class TypeCheckerStatements {
public:
  TypeCheckerStatements(SemanticValidatorState &state,
                        SemanticDiagnostics &diagnostics,
                        NameResolver &nameResolver,
                        TypeCheckerInference &inference,
                        TypeCheckerExprs &exprs,
                        EffectChecker &effectChecker,
                        BorrowChecker &borrowChecker);

  bool isEntryArgsName(const std::string &name) const;
  bool isEntryArgsAccess(const Expr &expr) const;
  bool isEntryArgStringBinding(const std::unordered_map<std::string, BindingInfo> &locals,
                               const Expr &expr) const;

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
  // Compares the element type a rewritten range `for` declares with the type of its elements.
  bool validateRangeForElementType(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &loop);
  bool validateBindingStatement(const std::vector<ParameterInfo> &params,
                                std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &stmt,
                                bool allowBindings,
                                const std::string &namespacePrefix,
                                bool allowCompileTimeTypeBindings,
                                bool &handled);
  bool validatePathSpaceComputeBuiltinStatement(
      const std::vector<ParameterInfo> &params,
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

  bool statementAlwaysReturns(const Expr &stmt);
  bool blockAlwaysReturns(const std::vector<Expr> &statements);

  bool isDropTrivialContainerElementType(const std::string &typeName,
                                         const std::string &namespacePrefix,
                                         const std::vector<std::string> *definitionTemplateArgs,
                                         std::unordered_set<std::string> &visitingStructs);
  bool
  isRelocationTrivialContainerElementType(const std::string &typeName,
                                          const std::string &namespacePrefix,
                                          const std::vector<std::string> *definitionTemplateArgs,
                                          std::unordered_set<std::string> &visitingStructs);
  bool validateVectorIndexedRemovalHelperElementType(
      const BindingInfo &binding,
      const std::string &helperName,
      const std::string &namespacePrefix,
      const std::vector<std::string> *definitionTemplateArgs);
  bool
  validateVectorRelocationHelperElementType(const BindingInfo &binding,
                                            const std::string &helperName,
                                            const std::string &namespacePrefix,
                                            const std::vector<std::string> *definitionTemplateArgs);

  bool isStringStatementExpr(const Expr &arg,
                             const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals);
  bool isPrintableStatementExpr(const Expr &arg,
                                const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals);

  bool failBindingDiagnostic(BindingContext &ctx, std::string message);
  bool isStandaloneSoaFieldViewInitializer(BindingContext &ctx);
  std::optional<bool> validateAndRecordTargetTypedSumInitializer(BindingContext &ctx);
  bool isTargetTypedSumInitializerSyntax(BindingContext &ctx);
  const BindingInfo *resolveNamedBinding(BindingContext &ctx, const std::string &name);
  bool resolvePointerRoot(BindingContext &ctx, const Expr &expr, std::string &rootOut);
  bool resolveStorageRootExpr(BindingContext &ctx, const Expr &expr, std::string &rootOut);
  bool isEmptyBuiltinBlockInitializer(const Expr &candidate);
  PhaseStatus checkBindingForm(BindingContext &ctx);
  PhaseStatus parseBindingTypeAndInitializer(BindingContext &ctx);
  PhaseStatus validateBindingInitializer(BindingContext &ctx);
  PhaseStatus resolveBindingStorageRoots(BindingContext &ctx);
  PhaseStatus requireArrayCopyHeapAlloc(BindingContext &ctx);
  PhaseStatus recordSoaFieldViewBinding(BindingContext &ctx);
  PhaseStatus recordBinding(BindingContext &ctx);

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

private:
  SemanticValidatorState &state_;
  SemanticDiagnostics &diagnostics_;
  NameResolver &nameResolver_;
  TypeCheckerInference &inference_;
  TypeCheckerExprs &exprs_;
  EffectChecker &effectChecker_;
  BorrowChecker &borrowChecker_;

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
};

} // namespace primec::semantics
