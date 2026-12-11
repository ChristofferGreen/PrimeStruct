#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"

namespace primec::semantics {

struct ExprArgumentValidationContext {
  const Expr *callExpr = nullptr;
  const std::string *resolved = nullptr;
  const std::string *diagnosticResolved = nullptr;
  const std::vector<ParameterInfo> *params = nullptr;
  const std::unordered_map<std::string, BindingInfo> *locals = nullptr;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct ExprResolvedStructConstructorContext {
  bool isResolvedStructConstructorCall = false;
  const Definition *resolvedDefinition = nullptr;
  const ExprArgumentValidationContext *argumentValidationContext = nullptr;
  const std::string *diagnosticResolved = nullptr;
  const std::string *zeroArgDiagnostic = nullptr;
};

struct ExprResolvedCallArgumentContext {
  const Definition *resolvedDefinition = nullptr;
  const std::vector<ParameterInfo> *calleeParams = nullptr;
  const ExprArgumentValidationContext *argumentValidationContext = nullptr;
  const std::string *diagnosticResolved = nullptr;
  bool hasMethodReceiverIndex = false;
  size_t methodReceiverIndex = 0;
};

struct ExprResolvedCallSetup {
  std::string diagnosticResolved;
  ExprArgumentValidationContext argumentValidationContext;
  std::string resolvedStructConstructorZeroArgDiagnostic;
  ExprResolvedStructConstructorContext resolvedStructConstructorContext;
  ExprResolvedCallArgumentContext resolvedCallArgumentContext;
};

struct ExprDispatchBootstrap {
  BuiltinCollectionDispatchResolverAdapters dispatchResolverAdapters;
  BuiltinCollectionDispatchResolvers dispatchResolvers;
  std::function<bool(const Expr &)> isDeclaredPointerLikeCall;
  std::function<bool(const Expr &)> resolveMapTarget;
};

struct ExprPreDispatchDirectCallContext {
  const ExprDispatchBootstrap *dispatchBootstrap = nullptr;
};

struct ExprMethodCompatibilitySetup {
  bool resolvedMethod = false;
  bool usedMethodTarget = false;
  bool hasMethodReceiverIndex = false;
  size_t methodReceiverIndex = 0;
  std::function<void(const Expr &, std::string &, bool &, bool)> promoteCapacityToBuiltinValidation;
  std::function<bool(const std::string &)> isNonCollectionStructCapacityTarget;
  std::function<std::string(const std::string &)> unavailableMethodDiagnostic;
};

struct ExprCollectionDispatchSetup {
  bool isNamespacedVectorHelperCall = false;
  bool isNamespacedMapHelperCall = false;
  std::string namespacedHelper;
  bool isNamespacedVectorCapacityCall = false;
  bool isDirectStdNamespacedVectorCountWrapperKeyValueTarget = false;
  bool isStdNamespacedVectorAccessCall = false;
  bool hasStdNamespacedVectorAccessDefinition = false;
  bool isStdNamespacedMapAccessCall = false;
  bool hasStdNamespacedKeyValueAccessDefinition = false;
  bool shouldAllowStdAccessCompatibilityFallback = false;
};

struct ExprCollectionAccessDispatchContext {
  bool isNamespacedVectorHelperCall = false;
  bool isNamespacedMapHelperCall = false;
  std::string namespacedHelper;
  bool shouldBuiltinValidateBareKeyValueContainsCall = false;
  bool shouldBuiltinValidateBareKeyValueAccessCall = false;
  std::function<bool(const Expr &, std::string &)> resolveArrayTarget;
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveSoaVectorTarget;
  std::function<bool(const Expr &)> resolveStringTarget;
  std::function<bool(const Expr &)> resolveMapTarget;
  std::function<bool(const std::string &)> hasResolvableKeyValueHelperPath;
  std::function<bool(const Expr &)> isIndexedArgsPackKeyValueReceiverTarget;
};

struct ExprCollectionCountCapacityDispatchContext {
  bool isNamespacedVectorHelperCall = false;
  std::string namespacedHelper;
  bool isNamespacedVectorCapacityCall = false;
  bool isDirectStdNamespacedVectorCountWrapperKeyValueTarget = false;
  std::function<bool(const Expr &)> resolveMapTarget;
  std::function<bool(const Expr &)> isArrayNamespacedVectorCountCompatibilityCall;
  std::function<bool(const std::string &, Expr &)> tryRewriteBareVectorHelperCall;
  std::function<void(const Expr &, std::string &, bool &, bool)> promoteCapacityToBuiltinValidation;
  std::function<bool(const std::string &)> isNonCollectionStructCapacityTarget;
};

struct ExprResultFileBuiltinContext {
  std::function<bool(const Expr &)> isNamedArgsPackWrappedFileBuiltinAccessCall;
  std::function<bool(const Expr &)> isStringExpr;
};

struct ExprTryBuiltinContext {
  std::function<std::string(const Expr &)> getDirectKeyValueHelperCompatibilityPath;
  std::function<bool(const Expr &)> isIndexedArgsPackKeyValueReceiverTarget;
};

struct ExprLateBuiltinContext {
  ExprTryBuiltinContext tryBuiltinContext;
  ExprResultFileBuiltinContext resultFileBuiltinContext;
};

struct ExprCountCapacityBuiltinContext {
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct ExprNamedArgumentBuiltinContext {
  bool hasVectorHelperCallResolution = false;
  std::function<bool(const Expr &)> isNamedArgsPackMethodAccessCall;
  std::function<bool(const Expr &)> isNamedArgsPackWrappedFileBuiltinAccessCall;
  std::function<bool(const Expr &)> isArrayNamespacedVectorCountCompatibilityCall;
};

struct ExprMapSoaBuiltinContext {
  bool shouldBuiltinValidateBareKeyValueContainsCall = false;
  std::function<bool(const Expr &, std::string &)> resolveKeyValueKeyType;
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveSoaVectorTarget;
  std::function<bool(const Expr &)> resolveStringTarget;
  std::function<bool(const Expr &, size_t &, size_t &)> bareKeyValueHelperOperandIndices;
  std::function<bool(const Expr &)> isNamedArgsPackMethodAccessCall;
  std::function<bool(const Expr &)> isNamedArgsPackWrappedFileBuiltinAccessCall;
};

struct ExprLateMapSoaBuiltinContext {
  bool shouldBuiltinValidateBareKeyValueContainsCall = false;
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveSoaVectorTarget;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct ExprLateCollectionAccessFallbackContext {
  bool isStdNamespacedVectorAccessCall = false;
  bool shouldAllowStdAccessCompatibilityFallback = false;
  bool hasStdNamespacedVectorAccessDefinition = false;
  bool isStdNamespacedMapAccessCall = false;
  bool hasStdNamespacedKeyValueAccessDefinition = false;
  bool shouldBuiltinValidateBareKeyValueAccessCall = false;
  std::function<bool(const std::string &)> isNonCollectionStructAccessTarget;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct ExprLateFallbackBuiltinContext {
  ExprLateCollectionAccessFallbackContext collectionAccessFallbackContext;
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct ExprLateCallCompatibilityContext {
  const BuiltinCollectionDispatchResolvers *dispatchResolvers = nullptr;
};

struct ExprMethodResolutionContext {
  bool hasVectorHelperCallResolution = false;
  std::function<void(const Expr &, std::string &, bool &, bool)> promoteCapacityToBuiltinValidation;
  std::function<std::string(const std::string &)> unavailableMethodDiagnostic;
};

struct ExprLateUnknownTargetFallbackContext {
  std::function<bool(const Expr &)> resolveMapTarget;
  std::function<bool(const Expr &)> isIndexedArgsPackKeyValueReceiverTarget;
};

struct ExprCollectionAccessValidationContext {
  bool isStdNamespacedVectorAccessCall = false;
  bool shouldAllowStdAccessCompatibilityFallback = false;
  bool hasStdNamespacedVectorAccessDefinition = false;
  bool isStdNamespacedMapAccessCall = false;
  bool hasStdNamespacedKeyValueAccessDefinition = false;
  bool shouldBuiltinValidateBareKeyValueAccessCall = false;
  std::function<bool(const Expr &, std::string &)> resolveArgsPackAccessTarget;
  std::function<bool(const Expr &, std::string &)> resolveVectorTarget;
  std::function<bool(const Expr &, std::string &)> resolveCollectionVectorValueTarget;
  std::function<bool(const Expr &, std::string &)> resolveArrayTarget;
  std::function<bool(const Expr &)> resolveStringTarget;
  std::function<bool(const Expr &, std::string &)> resolveKeyValueKeyType;
  std::function<bool(const Expr &, std::string &, std::string &)> resolveKeyValueTarget;
  std::function<bool(const Expr &)> isIndexedArgsPackKeyValueReceiverTarget;
  std::function<bool(const Expr &)> isNamedArgsPackMethodAccessCall;
  std::function<bool(const Expr &)> isNamedArgsPackWrappedFileBuiltinAccessCall;
  std::function<bool(const Expr &)> isKeyValueLikeBareAccessReceiverTarget;
  std::function<bool(const std::string &)> isNonCollectionStructAccessTarget;
  std::function<bool(const Expr &, const std::string &, Expr &)> tryRewriteBareKeyValueHelperCall;
};

} // namespace primec::semantics
