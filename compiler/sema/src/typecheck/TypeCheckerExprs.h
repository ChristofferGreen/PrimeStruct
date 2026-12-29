#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "ownership/BorrowChecker.h"
#include "effects/EffectChecker.h"
#include "effects/ReferenceParameterEffects.h"
#include "validator/SemanticDiagnostics.h"
#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"
#include "typecheck/TypeCheckerExprContexts.h"

namespace primec::semantics {

class NameResolver;
class TypeCheckerInference;
struct ExprCallContext;

struct TypeCheckerExprHost {
  std::function<bool(const std::vector<ParameterInfo> &,
                     std::unordered_map<std::string, BindingInfo> &,
                     const Expr &,
                     ReturnKind,
                     bool,
                     bool,
                     bool *,
                     const std::string &,
                     const std::vector<Expr> *,
                     size_t,
                     bool)>
      validateStatement;
  std::function<bool(const std::vector<ParameterInfo> &,
                     std::unordered_map<std::string, BindingInfo> &,
                     const Expr &,
                     bool,
                     const std::string &,
                     bool,
                     bool &)>
      validateBindingStatement;
  std::function<bool(const std::string &,
                     const std::string &,
                     const std::vector<std::string> *,
                     std::unordered_set<std::string> &)>
      isRelocationTrivialContainerElementType;
  std::function<bool(const BindingInfo &,
                     const std::string &,
                     const std::string &,
                     const std::vector<std::string> *)>
      validateVectorIndexedRemovalHelperElementType;
  std::function<bool(const BindingInfo &,
                     const std::string &,
                     const std::string &,
                     const std::vector<std::string> *)>
      validateVectorRelocationHelperElementType;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &)>
      isStringStatementExpr;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &)>
      isPrintableStatementExpr;
  std::function<bool(const std::string &)> isEntryArgsName;
  std::function<bool(const Expr &)> isEntryArgsAccess;
  std::function<bool(const std::unordered_map<std::string, BindingInfo> &, const Expr &)>
      isEntryArgStringBinding;
};

class TypeCheckerExprs {
public:
  TypeCheckerExprs(SemanticValidatorState &state,
                   SemanticDiagnostics &diagnostics,
                   NameResolver &nameResolver,
                   TypeCheckerInference &inference,
                   EffectChecker &effectChecker,
                   BorrowChecker &borrowChecker,
                   TypeCheckerExprHost host);

  bool validateExpr(const std::vector<ParameterInfo> &params,
                    const std::unordered_map<std::string, BindingInfo> &locals,
                    const Expr &expr,
                    const std::vector<Expr> *enclosingStatements = nullptr,
                    size_t statementIndex = 0,
                    bool expressionIsStatementContext = false);
  // Exclusivity of `Reference<T> mut`: a place (`name` or `name.field`) read, written or moved while a live
  // `mut` reference borrows an overlapping place is `borrowed binding: ...`.
  bool checkMutBorrowedPlaceAccess(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &expr);
  // Set just before validating the one expression that is the target of `location(...)` or the receiver of
  // a place path: the enclosing form already checks the whole place, or creates the borrow itself.
  bool skipMutBorrowPlaceCheck_ = false;
  bool skipFieldPlaceCheck_ = false;
  bool validateExprFieldAccess(const std::vector<ParameterInfo> &params,
                               const std::unordered_map<std::string, BindingInfo> &locals,
                               const Expr &expr);
  bool validateIfExpr(const std::vector<ParameterInfo> &params,
                      const std::unordered_map<std::string, BindingInfo> &locals,
                      const Expr &expr);
  bool validatePickExpr(const std::vector<ParameterInfo> &params,
                        const std::unordered_map<std::string, BindingInfo> &locals,
                        const Expr &expr);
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
  bool validateBlockExpr(const std::vector<ParameterInfo> &params,
                         const std::unordered_map<std::string, BindingInfo> &locals,
                         const Expr &expr);
  bool validateLambdaExpr(const std::vector<ParameterInfo> &params,
                          const std::unordered_map<std::string, BindingInfo> &locals,
                          const Expr &expr,
                          const std::vector<Expr> *enclosingStatements,
                          size_t statementIndex);

  bool isNumericExpr(const std::vector<ParameterInfo> &params,
                     const std::unordered_map<std::string, BindingInfo> &locals,
                     const Expr &expr);
  bool isFloatExpr(const std::vector<ParameterInfo> &params,
                   const std::unordered_map<std::string, BindingInfo> &locals,
                   const Expr &expr);
  bool isComparisonOperand(const std::vector<ParameterInfo> &params,
                           const std::unordered_map<std::string, BindingInfo> &locals,
                           const Expr &expr);
  std::string
  inferMatrixQuaternionTypePath(const Expr &expr,
                                const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals);
  std::string inferVectorTypePath(const Expr &expr,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals);
  bool isImplicitMatrixQuaternionConversion(const std::string &expectedTypePath,
                                            const std::string &actualTypePath) const;
  std::string implicitMatrixQuaternionConversionDiagnostic(const std::string &expectedTypePath,
                                                           const std::string &actualTypePath) const;
  bool resolveReflectedStructEqualityHelperPath(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const std::string &builtinName,
      std::string &helperPathOut) const;
  bool validateNumericBuiltinExpr(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const Expr &expr,
                                  bool &handled);
  bool isStructConstructorValueExpr(const Expr &expr);

  const Definition *
  resolvePickSumDefinitionForExpr(const Expr &expr,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const std::string &namespacePrefix);
  std::vector<std::pair<std::string, BindingInfo>>
  pickArmPayloadBindings(const Expr &pickExpr,
                         const std::vector<ParameterInfo> &params,
                         const std::unordered_map<std::string, BindingInfo> &locals,
                         const std::string &namespacePrefix);
  bool resolveStatusOnlyResultTypeTextForPickTarget(
      const Expr &expr,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      std::string &typeTextOut);
  bool isMutableBindingExpr(const std::vector<ParameterInfo> &params,
                            const std::unordered_map<std::string, BindingInfo> &locals,
                            const Expr &expr) const;
  ReturnKind inferPickExprReturnKind(const Expr &expr,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals);
  bool inferPickExprTypeText(const Expr &expr,
                             const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals,
                             std::string &typeTextOut);
  std::string
  inferPickExprStructReturnPath(const Expr &expr,
                                const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals);
  bool
  validateExplicitSumConstructorExpr(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &expr,
                                     bool &handledOut);
  bool validateTargetTypedSumInitializer(const std::string &targetTypeText,
                                         const Expr &initializer,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const std::string &namespacePrefix,
                                         bool &handledOut);
  bool inferExplicitSumConstructorBinding(const Expr &initializer, BindingInfo &bindingOut) const;

  std::string valueTypeMismatch(const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &value,
                                const std::string &expectedTypeText);
  bool checkIndexedAssignmentTarget(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &expr);
  bool
  validateAssignedMapConstructorValue(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &expr,
                                      const BindingInfo *targetBinding);
  bool validateAssignmentValueType(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &expr,
                                   const std::string &explicitTargetTypeText,
                                   ReturnKind referenceFieldKind,
                                   const Expr *soaFieldViewReceiver = nullptr,
                                   const std::string &soaFieldViewName = {});

  std::string argumentStructMismatchDiagnostic(std::string_view diagnosticResolved,
                                               std::string_view paramName,
                                               const std::string &expectedTypePath,
                                               const std::string &actualTypePath) const;
  // Whether two spellings of a vector element type name the same type. A vector instance keeps the spelling of the
  // element type it was first instantiated with (`/std/text/String`), the argument's binding the spelling it was
  // written with (`String`), so the texts are resolved to struct paths when they differ.
  bool vectorElementTypesMatch(const std::string &expectedElemType,
                               const std::string &actualElemType,
                               const std::string &namespacePrefix) const;
  bool validateCollectionElementType(const Expr &arg,
                                     const std::string &typeName,
                                     const std::string &errorPrefix,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const BuiltinCollectionDispatchResolvers &dispatchResolvers);
  bool validateArgumentTypeAgainstParam(const Expr &arg,
                                        const ParameterInfo &param,
                                        const std::string &expectedTypeName,
                                        const std::string &expectedTypeText,
                                        const ExprArgumentValidationContext &context);
  bool validateSpreadArgumentTypeAgainstParam(const Expr &arg,
                                              const ParameterInfo &param,
                                              const std::string &expectedTypeName,
                                              const std::string &expectedTypeText,
                                              const ExprArgumentValidationContext &context);
  bool validateArgumentsForParameter(const ParameterInfo &param,
                                     const std::string &expectedTypeName,
                                     const std::string &expectedTypeText,
                                     const std::vector<const Expr *> &argsToValidate,
                                     const ExprArgumentValidationContext &context);

  void prepareExprDispatchBootstrap(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    ExprDispatchBootstrap &bootstrapOut);
  bool validateExprEarlyPointerBuiltin(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const Expr &expr,
                                       const ExprDispatchBootstrap &dispatchBootstrap,
                                       bool &handledOut);
  bool
  validateExprPreDispatchDirectCalls(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &expr,
                                     const ExprPreDispatchDirectCallContext &context,
                                     std::string &resolvedOut,
                                     std::optional<Expr> &rewrittenExprOut,
                                     bool &handledOut);
  bool
  prepareExprMethodCompatibilitySetup(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &expr,
                                      const ExprDispatchBootstrap &dispatchBootstrap,
                                      bool hasVectorHelperCallResolution,
                                      const std::string &vectorHelperCallResolvedPath,
                                      size_t vectorHelperCallReceiverIndex,
                                      std::string &resolved,
                                      ExprMethodCompatibilitySetup &setupOut);
  bool prepareExprCollectionDispatchSetup(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
      std::string &resolved,
      ExprCollectionDispatchSetup &setupOut);
  void prepareExprCollectionAccessDispatchContext(
      const ExprCollectionDispatchSetup &dispatchSetup,
      bool shouldBuiltinValidateBareKeyValueContainsCall,
      bool shouldBuiltinValidateBareKeyValueAccessCall,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      const std::function<bool(const Expr &)> &resolveMapTarget,
      ExprCollectionAccessDispatchContext &contextOut);
  bool
  validateExprDirectCollectionFallbacks(const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        const Expr &expr,
                                        const std::string &resolved,
                                        const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                        std::optional<Expr> &rewrittenExprOut);
  bool resolveExprCollectionAccessTarget(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         const ExprCollectionAccessDispatchContext &context,
                                         bool &handledOut,
                                         std::string &resolved,
                                         bool &resolvedMethod,
                                         bool &usedMethodTarget,
                                         bool &hasMethodReceiverIndex,
                                         size_t &methodReceiverIndex);
  bool resolveExprCollectionCountCapacityTarget(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const ExprCollectionCountCapacityDispatchContext &context,
      bool &handledOut,
      std::optional<Expr> &rewrittenExprOut,
      std::string &resolved,
      bool &resolvedMethod,
      bool &usedMethodTarget,
      bool &hasMethodReceiverIndex,
      size_t &methodReceiverIndex);
  bool validateExprPostAccessPrechecks(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      std::string &resolved,
      bool &resolvedMethod,
      bool usedMethodTarget,
      const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
      const std::vector<Expr> *enclosingStatements,
      size_t statementIndex,
      bool &handledOut);
  bool validateExprMethodCallTarget(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const ExprMethodResolutionContext &context,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
      std::string &resolved,
      bool &resolvedMethod,
      bool &usedMethodTarget,
      bool &hasMethodReceiverIndex,
      size_t &methodReceiverIndex);
  bool validateExprBodyArguments(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      std::string &resolved,
      bool &resolvedMethod,
      const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
      const std::vector<Expr> *enclosingStatements,
      size_t statementIndex);
  void prepareExprLateBuiltinContext(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const BuiltinCollectionDispatchResolverAdapters &dispatchResolverAdapters,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      ExprLateBuiltinContext &contextOut);
  bool validateExprResultFileBuiltins(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &expr,
                                      const std::string &resolved,
                                      bool resolvedMethod,
                                      const ExprResultFileBuiltinContext &context,
                                      bool &handledOut);
  bool validateExprTryBuiltin(const std::vector<ParameterInfo> &params,
                              const std::unordered_map<std::string, BindingInfo> &locals,
                              const Expr &expr,
                              const ExprTryBuiltinContext &context,
                              bool &handledOut);
  bool validateExprLateBuiltins(const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &expr,
                                const std::string &resolved,
                                bool resolvedMethod,
                                const ExprLateBuiltinContext &context,
                                bool &handledOut);
  void prepareExprCountCapacityBuiltinContext(
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      ExprCountCapacityBuiltinContext &contextOut);
  bool validateExprCountCapacityBuiltins(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         const std::string &resolved,
                                         bool resolvedMethod,
                                         const ExprCountCapacityBuiltinContext &context,
                                         bool &handledOut);
  void prepareExprNamedArgumentBuiltinContext(
      bool hasVectorHelperCallResolution,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      ExprNamedArgumentBuiltinContext &contextOut);
  bool validateExprNamedArguments(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const Expr &expr,
                                  const std::string &resolved,
                                  bool resolvedMethod,
                                  const ExprNamedArgumentBuiltinContext &context);
  bool validateExprNamedArgumentBuiltins(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         const std::string &resolved,
                                         bool resolvedMethod,
                                         const ExprNamedArgumentBuiltinContext &context);
  bool validateExprGpuBufferBuiltins(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &expr,
                                     bool &handledOut);
  bool validateExprMapSoaBuiltins(const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const Expr &expr,
                                  const std::string &resolved,
                                  bool resolvedMethod,
                                  const ExprMapSoaBuiltinContext &context,
                                  bool &handledOut);
  void
  prepareExprLateMapSoaBuiltinContext(bool shouldBuiltinValidateBareKeyValueContainsCall,
                                      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                      ExprLateMapSoaBuiltinContext &contextOut);
  bool validateExprLateMapSoaBuiltins(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &expr,
                                      const std::string &resolved,
                                      bool resolvedMethod,
                                      const ExprLateMapSoaBuiltinContext &context,
                                      bool &handledOut);
  bool
  validateExprCollectionAccessFallbacks(const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        const Expr &expr,
                                        const std::string &resolved,
                                        bool resolvedMethod,
                                        const ExprCollectionAccessValidationContext &context,
                                        bool &handledOut);
  void
  prepareExprLateFallbackBuiltinContext(bool isStdNamespacedVectorAccessCall,
                                        bool shouldAllowStdAccessCompatibilityFallback,
                                        bool hasStdNamespacedVectorAccessDefinition,
                                        bool isStdNamespacedMapAccessCall,
                                        bool hasStdNamespacedKeyValueAccessDefinition,
                                        bool shouldBuiltinValidateBareKeyValueAccessCall,
                                        const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                        ExprLateFallbackBuiltinContext &contextOut);
  bool validateExprLateCollectionAccessFallbacks(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const std::string &resolved,
      bool resolvedMethod,
      const ExprLateCollectionAccessFallbackContext &context,
      bool &handledOut);
  bool validateExprLateFallbackBuiltins(const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        const Expr &expr,
                                        const std::string &resolved,
                                        bool resolvedMethod,
                                        const ExprLateFallbackBuiltinContext &context,
                                        bool &handledOut);
  bool
  validateExprMutationBorrowBuiltins(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &expr,
                                     bool &handledOut);
  void prepareExprLateCallCompatibilityContext(
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      ExprLateCallCompatibilityContext &contextOut);
  bool validateExprLateCallCompatibility(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         const std::string &resolved,
                                         const ExprLateCallCompatibilityContext &context,
                                         bool &handledOut);
  bool validateExprScalarPointerMemoryBuiltins(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      bool &handledOut);
  bool validateExprSimdBuiltins(const std::vector<ParameterInfo> &params,
                                const std::unordered_map<std::string, BindingInfo> &locals,
                                const Expr &expr,
                                bool &handledOut);
  bool
  validateExprCollectionLiteralBuiltins(const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        const Expr &expr,
                                        bool &handledOut);
  bool
  validateExprLateUnknownTargetFallbacks(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         const ExprLateUnknownTargetFallbackContext &context,
                                         bool &handledOut);
  void prepareExprResolvedCallSetup(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &expr,
                                    const std::string &resolved,
                                    const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                    const Definition &resolvedDefinition,
                                    const std::vector<ParameterInfo> &calleeParams,
                                    bool hasMethodReceiverIndex,
                                    size_t methodReceiverIndex,
                                    ExprResolvedCallSetup &contextOut);
  bool validateExprResolvedStructConstructorCall(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      const std::string &resolved,
      const ExprResolvedStructConstructorContext &context,
      bool &handledOut);
  bool validateExprResolvedCallArguments(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &expr,
                                         const std::string &resolved,
                                         const ExprResolvedCallArgumentContext &context,
                                         bool &handledOut);

  friend struct ExprCallContext;
  std::optional<std::string> pendingFieldViewNameFromRewrittenHelper(ExprCallContext &cc);
  bool matchesResolvedFamilyPath(ExprCallContext &cc,
                                 std::string_view candidate,
                                 std::string_view familyPath);
  PhaseStatus checkCallFormAndTasks(ExprCallContext &cc);
  PhaseStatus checkNamedArgumentsAndControlFlow(ExprCallContext &cc);
  PhaseStatus rewriteVectorAndFieldAccessCalls(ExprCallContext &cc);
  PhaseStatus resolveVectorHelperCalls(ExprCallContext &cc);
  PhaseStatus resolveCollectionMethodTargets(ExprCallContext &cc);
  PhaseStatus resolveCollectionTargets(ExprCallContext &cc);
  PhaseStatus resolveCallee(ExprCallContext &cc);
  PhaseStatus validateResolvedCall(ExprCallContext &cc);

private:
  SemanticValidatorState &state_;
  SemanticDiagnostics &diagnostics_;
  NameResolver &nameResolver_;
  TypeCheckerInference &inference_;
  EffectChecker &effectChecker_;
  BorrowChecker &borrowChecker_;
  TypeCheckerExprHost host_;
  ReferenceParameterEffects referenceParameterEffects_;
  int lateUnknownTargetRewriteDepth_ = 0;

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
