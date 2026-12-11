#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "helpers/CallTargetResolutionScratch.h"
#include "validator/SemanticDiagnostics.h"
#include "helpers/SemanticsHelpers.h"
#include "validator/SemanticsValidationTypes.h"

namespace primec::semantics {

struct NameResolverHost {
  std::function<ReturnKind(const Expr &,
                           const std::vector<ParameterInfo> &,
                           const std::unordered_map<std::string, BindingInfo> &)>
      inferExprReturnKind;
  std::function<std::string(const Expr &,
                            const std::vector<ParameterInfo> &,
                            const std::unordered_map<std::string, BindingInfo> &)>
      inferStructReturnPath;
  std::function<bool(const Definition &, BindingInfo &)> inferDefinitionReturnBinding;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     std::string &)>
      inferQueryExprTypeText;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     BindingInfo &,
                     const Expr *)>
      inferBindingTypeFromInitializer;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     BindingInfo &,
                     const Expr *)>
      inferCallInitializerBinding;
  std::function<bool(const std::string &, BindingInfo &)> inferResolvedDirectCallBindingType;
  std::function<bool(const Definition &)> ensureDefinitionReturnKindReady;
  std::function<bool()> queryTypeInferenceActive;
  std::function<bool(const Definition &, const Expr &, BindingInfo &)>
      resolveStructFieldDefinitionBinding;
  std::function<bool(const Expr &,
                     const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     ResultTypeInfo &)>
      resolveResultTypeForExpr;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const Expr &,
                     BindingInfo &,
                     bool &)>
      resolveUninitializedStorageBinding;
  std::function<bool(const Expr &, BindingInfo &)> inferExplicitSumConstructorBinding;
  std::function<bool(const Expr &)> isStructConstructorValueExpr;
  std::function<bool(const std::string &)> isEntryArgsName;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const Expr &,
                     const std::string &,
                     std::string &)>
      resolveReflectedStructEqualityHelperPath;
  std::function<bool(const std::vector<ParameterInfo> &,
                     const std::unordered_map<std::string, BindingInfo> &,
                     const Expr &)>
      validateExpr;
};

class NameResolver {
public:
  NameResolver(SemanticValidatorState &state,
               SemanticDiagnostics &diagnostics,
               NameResolverHost host);

  void registerMathImport(const std::string &importPath);
  bool buildImportAliases();
  bool reportAmbiguousImportUses(
      const std::function<bool(const std::string &, const Definition *)> &addDiagnostic);
  const std::unordered_map<std::string, std::string> &importAliases() const {
    return importAliases_;
  }
  const std::unordered_map<std::string, std::string> &directImportAliases() const {
    return directImportAliases_;
  }
  const std::unordered_map<std::string, std::string> &transitiveImportAliases() const {
    return transitiveImportAliases_;
  }
  bool allowMathBareName(const std::string &name) const;
  bool hasAnyMathImport() const;
  bool isMathBuiltinImport(const std::string &name) const {
    return mathImportAll_ || mathImports_.count(name) > 0;
  }
  const std::unordered_map<std::string, std::string> &uniqueSpecializationPathByBase() const {
    return uniqueSpecializationPathByBase_;
  }
  const std::unordered_set<std::string> &ambiguousSpecializationBasePaths() const {
    return ambiguousSpecializationBasePaths_;
  }

  void invalidateDefinitionIndexes();
  void resetCallTargetResolutionScratch();
  void rebuildCallResolutionFamilyIndexes();
  const CallTargetResolutionScratch &callTargetResolutionScratch() const {
    return callTargetResolutionScratch_;
  }
  size_t overloadFamilyBasePathCount() const {
    return overloadFamilyBasePaths_.size();
  }
  size_t overloadFamilyBasePathBucketCount() const {
    return overloadFamilyBasePaths_.bucket_count();
  }
  size_t uniqueSpecializationPathCount() const {
    return uniqueSpecializationPathByBase_.size();
  }
  size_t uniqueSpecializationPathBucketCount() const {
    return uniqueSpecializationPathByBase_.bucket_count();
  }
  size_t ambiguousSpecializationPathCount() const {
    return ambiguousSpecializationBasePaths_.size();
  }
  size_t ambiguousSpecializationPathBucketCount() const {
    return ambiguousSpecializationBasePaths_.bucket_count();
  }

  std::vector<const Definition *>
  definitionsMatchingPathOrSpecialization(const std::string &path) const;
  bool hasDefinitionPath(const std::string &path) const;
  bool hasImportedDefinitionPath(const std::string &path) const;
  // Whether a definition is declared at `path` or at one of its `<` or `__` continuations (no canonicalization).
  bool declaredDefinitionPathFamilyExists(const std::string &path) const;
  const std::set<std::string> &declaredDefinitionPathIndex() const;
  bool hasDeclaredDefinitionPath(const std::string &path) const;
  bool hasDefinitionFamilyPath(std::string_view path) const;
  const std::set<std::string> &definitionFamilyPathIndex() const;
  bool anyDefinitionFamilyPathStartsWith(const std::string &prefix) const;
  bool isStaticHelperDefinition(const Definition &def) const;
  bool isBuiltinBlockCall(const Expr &expr) const;
  bool isEnvelopeValueExpr(const Expr &expr, bool allowAnyName) const;
  const Expr *getEnvelopeValueExpr(const Expr &expr, bool allowAnyName) const;

  std::string resolveCalleePath(const Expr &expr) const;
  std::string
  resolveExprConcreteCallPath(const std::vector<ParameterInfo> &params,
                              const std::unordered_map<std::string, BindingInfo> &locals,
                              const Expr &expr,
                              const std::string &candidatePath) const;
  std::string formatUnknownCallTarget(const Expr &expr) const;
  std::string diagnosticCallTargetPath(const std::string &path) const;

  const Definition *resolveSumDefinitionForTypeText(const std::string &typeText,
                                                    const std::string &namespacePrefix) const;
  std::string resolveSumTypePath(const std::string &typeText,
                                 const std::string &namespacePrefix) const;
  bool resolveStructFieldReceiverPath(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &receiver,
                                      std::string &structPathOut);
  bool checkPrivateFieldAccess(const std::vector<ParameterInfo> &params,
                               const std::unordered_map<std::string, BindingInfo> &locals,
                               const Expr &receiver,
                               const std::string &fieldName,
                               const Expr &diagnosticExpr);
  bool isTypeNamespaceFieldReceiver(const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals,
                                    const Expr &receiver,
                                    std::string &structPathOut);
  bool resolveStructFieldBinding(const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const Expr &receiver,
                                 const std::string &fieldName,
                                 BindingInfo &bindingOut);
  bool isTypeNamespaceMethodCall(const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const Expr &callExpr,
                                 const std::string &resolvedPath) const;
  std::string
  describeMethodReflectionTarget(const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const Expr &callExpr) const;

  std::string normalizeCollectionMethodName(const std::string &methodName) const;
  std::string normalizeCollectionTypePath(const std::string &typePath) const;
  bool typeHasCollectionCategoryTrait(const std::string &typeName,
                                      const std::string &namespacePrefix,
                                      std::string_view traitName) const;
  std::string
  inferPointerLikeCallReturnType(const Expr &receiverExpr,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals) const;
  bool resolvePointerLikeMethodTarget(const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const Expr &receiverExpr,
                                      const std::string &methodName,
                                      std::string &resolvedOut);

  bool resolveMethodTarget(const std::vector<ParameterInfo> &params,
                           const std::unordered_map<std::string, BindingInfo> &locals,
                           const std::string &callNamespacePrefix,
                           const Expr &receiver,
                           const std::string &methodName,
                           std::string &resolvedOut,
                           bool &isBuiltinOut);
  bool resolveInferMethodCallPath(const Expr &expr,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals,
                                  const std::string &methodName,
                                  std::string &resolvedOut);
  std::string inferMethodCollectionTypePathFromTypeText(const std::string &typeText) const;
  std::string resolveMethodStructTypePath(const std::string &typeName,
                                          const std::string &namespacePrefix) const;

  std::string preferredFileHelperTarget(std::string_view helperName,
                                        std::string_view currentDefinitionPath) const;
  std::string preferredFileErrorHelperTarget(std::string_view helperName) const;
  std::string preferredImageErrorHelperTarget(std::string_view helperName) const;
  std::string preferredContainerErrorHelperTarget(std::string_view helperName) const;
  std::string preferredGfxErrorHelperTarget(std::string_view helperName,
                                            const std::string &resolvedStructPath) const;
  std::string
  preferredKeyValueMethodTargetForCall(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const Expr &receiverExpr,
                                       const std::string &helperName);
  std::string
  preferredBufferMethodTargetForCall(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &receiverExpr,
                                     const std::string &helperName);
  std::string preferVectorStdlibHelperPath(const std::string &path) const;

  bool hasVisibleDefinitionPathForCurrentImports(std::string_view path) const;
  std::string preferredSoaHelperTargetForCurrentImports(std::string_view helperName) const;
  bool usesSamePathSoaHelperTargetForCurrentImports(std::string_view helperName) const;
  bool hasVisibleSoaHelperTargetForCurrentImports(std::string_view helperName) const;
  std::string preferredSoaHelperTargetForCollectionType(std::string_view helperName,
                                                        std::string_view collectionTypePath) const;
  bool usesSamePathSoaHelperTargetForCollectionType(std::string_view helperName,
                                                    std::string_view collectionTypePath) const;
  bool hasDirectExperimentalVectorImport() const;
  std::string preferredCollectionHelperResolvedPath(const Expr &initializerCall) const;
  std::optional<std::string>
  builtinSoaAccessHelperName(const Expr &expr,
                             const std::vector<ParameterInfo> &params,
                             const std::unordered_map<std::string, BindingInfo> &locals) const;
  bool isBuiltinSoaFieldViewExpr(const Expr &expr,
                                 const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 std::string *fieldNameOut = nullptr) const;
  std::optional<std::string> builtinSoaDirectPendingHelperPath(
      const Expr &expr,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals) const;

  std::string preferredExperimentalKeyValueHelperTarget(std::string_view helperName) const;
  std::string preferredCanonicalExperimentalKeyValueHelperTarget(std::string_view helperName) const;
  bool canonicalExperimentalKeyValueHelperPath(const std::string &resolvedPath,
                                               std::string &canonicalPathOut,
                                               std::string &helperNameOut) const;
  bool canonicalizeExperimentalKeyValueHelperResolvedPath(const std::string &resolvedPath,
                                                          std::string &canonicalPathOut) const;
  bool shouldLogicalCanonicalizeDefinedExperimentalKeyValueHelperPath(
      const std::string &resolvedPath) const;
  bool shouldBuiltinValidateCurrentMapWrapperHelper(std::string_view helperName) const;
  std::string keyValueNamespacedMethodCompatibilityPath(
      const Expr &candidate,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const BuiltinCollectionDispatchResolverAdapters &adapters = {});
  std::string directKeyValueHelperCompatibilityPath(
      const Expr &candidate,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const BuiltinCollectionDispatchResolverAdapters &adapters = {});
  std::string methodRemovedCollectionCompatibilityPath(
      const Expr &candidate,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const BuiltinCollectionDispatchResolverAdapters &adapters = {});
  bool getVectorMutatorHelperName(const Expr &candidate, std::string &helperNameOut) const;
  std::string getRemovedRootedVectorDirectCallPath(const Expr &candidate) const;
  std::string getRemovedRootedVectorDirectCallDiagnostic(const Expr &candidate) const;
  std::string explicitRemovedCollectionMethodPath(std::string_view rawMethodName,
                                                  std::string_view namespacePrefix) const;
  bool shouldPreserveRemovedCollectionHelperPath(const std::string &path) const;
  bool isUnnamespacedMapCountBuiltinFallbackCall(
      const Expr &candidate,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const BuiltinCollectionDispatchResolverAdapters &adapters = {});
  bool
  resolveRemovedMapBodyArgumentTarget(const Expr &candidate,
                                      const std::string &resolvedPath,
                                      const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      const BuiltinCollectionDispatchResolverAdapters &adapters,
                                      std::string &targetPathOut);

  BuiltinCollectionDispatchResolvers makeBuiltinCollectionDispatchResolvers(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const BuiltinCollectionDispatchResolverAdapters &adapters = {});
  void populateBuiltinCollectionDispatchBufferAndMapResolvers(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::shared_ptr<BuiltinCollectionDispatchResolvers> &state,
      const std::function<bool(const Expr &, BindingInfo &)> &resolveBindingTarget,
      const std::function<bool(const Expr &, BindingInfo &)> &inferCallBinding,
      const std::function<bool(const BindingInfo &, std::string &, std::string &)>
          &resolveKeyValueBinding,
      const std::function<bool(const BindingInfo &, std::string &, std::string &)>
          &extractExperimentalKeyValueFieldTypesFn,
      const std::function<bool(const Expr &)> &isDirectKeyValueConstructorCall);
  void populateBuiltinCollectionDispatchStringResolver(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::shared_ptr<BuiltinCollectionDispatchResolvers> &state,
      const std::function<bool(const Expr &, BindingInfo &)> &resolveBindingTarget,
      const std::function<bool(const Expr &, size_t &)>
          &isDirectCanonicalVectorAccessCallOnBuiltinReceiver);

  size_t
  keyValueHelperReceiverIndex(const Expr &candidate,
                              const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;
  bool bareKeyValueHelperOperandIndices(const Expr &candidate,
                                        const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                        size_t &receiverIndexOut,
                                        size_t &keyIndexOut) const;
  std::string preferredBareKeyValueHelperTarget(std::string_view helperName) const;
  std::string specializedExperimentalKeyValueHelperTarget(std::string_view helperName,
                                                          const std::string &keyType,
                                                          const std::string &valueType) const;
  std::string preferredCanonicalExperimentalVectorHelperTarget(std::string_view helperName) const;
  std::string specializedExperimentalVectorHelperTarget(std::string_view helperName,
                                                        const std::string &elemType) const;
  std::string categoryCollectionVectorHelperTarget(std::string_view helperName,
                                                   const std::string &elemType) const;
  std::string_view rootedVectorHelperPrefix() const;
  std::string_view unrootedVectorHelperPrefix() const;
  std::string rootedVectorHelperPath(std::string_view helperName) const;
  bool isRootedVectorHelperPath(std::string_view path) const;
  bool isUnrootedVectorHelperPath(std::string_view path) const;
  std::string_view stripRootedVectorHelperPrefix(std::string_view path) const;
  std::string_view stripUnrootedVectorHelperPrefix(std::string_view path) const;
  bool canonicalExperimentalVectorHelperPath(const std::string &resolvedPath,
                                             std::string &canonicalPathOut,
                                             std::string &helperNameOut) const;
  std::string preferredBareVectorHelperTarget(std::string_view helperName) const;
  bool tryRewriteBareKeyValueHelperCall(const Expr &candidate,
                                        std::string_view helperName,
                                        const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                        Expr &rewrittenOut) const;
  bool tryRewriteBareVectorHelperCall(const Expr &candidate,
                                      std::string_view helperName,
                                      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                      Expr &rewrittenOut) const;
  bool tryRewriteCanonicalExperimentalKeyValueHelperCall(
      const Expr &candidate,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      Expr &rewrittenOut) const;
  bool tryRewriteCanonicalExperimentalVectorHelperCall(
      const Expr &candidate,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      Expr &rewrittenOut) const;
  bool explicitCanonicalExperimentalKeyValueBorrowedHelperPath(
      const Expr &candidate,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      std::string &resolvedPathOut) const;
  bool hasResolvableKeyValueHelperPath(const std::string &path) const;
  bool resolveKeyValueKeyType(const Expr &target,
                              const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                              std::string &keyTypeOut) const;
  bool resolveKeyValueValueType(const Expr &target,
                                const BuiltinCollectionDispatchResolvers &dispatchResolvers,
                                std::string &valueTypeOut) const;
  bool deriveKeyValueTypesFromEntryPackCall(const Expr &target,
                                            std::string &keyTypeOut,
                                            std::string &valueTypeOut) const;

  const Expr *resolveBuiltinAccessReceiverExpr(const Expr &accessExpr) const;
  bool isNamedArgsPackMethodAccessCall(
      const Expr &target, const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;
  bool isNamedArgsPackWrappedFileBuiltinAccessCall(
      const Expr &target, const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;
  bool isMapLikeBareAccessReceiver(const Expr &candidate,
                                   const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const BuiltinCollectionDispatchResolvers &dispatchResolvers);
  bool isArrayNamespacedVectorCountCompatibilityCall(
      const Expr &candidate, const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;
  bool isArrayNamespacedVectorAccessCompatibilityCall(
      const Expr &candidate, const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;
  bool isIndexedArgsPackKeyValueReceiverTarget(
      const Expr &receiverExpr, const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;

  bool resolveNonCollectionAccessHelperPathFromTypeText(const std::string &typeText,
                                                        const std::string &typeNamespace,
                                                        std::string_view helperName,
                                                        std::string &pathOut) const;
  bool resolveLeadingNonCollectionAccessReceiverPath(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &receiverExpr,
      std::string_view helperName,
      const BuiltinCollectionDispatchResolvers &dispatchResolvers,
      std::string &pathOut);
  bool resolveDirectCallTemporaryAccessReceiverPath(const Expr &receiverExpr,
                                                    std::string_view helperName,
                                                    std::string &pathOut);
  bool resolveUserStructOwnAccessHelperCallPath(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &expr,
      std::string &pathOut);

  bool isBuiltinCollectionLiteralExpr(const Expr &candidate) const;
  bool isStringExprForArgumentValidation(
      const Expr &arg, const BuiltinCollectionDispatchResolvers &dispatchResolvers) const;
  bool
  extractExperimentalKeyValueFieldTypesFromStructPath(const std::string &structPath,
                                                      std::string &keyTypeOut,
                                                      std::string &valueTypeOut,
                                                      bool includeCanonicalMapValue = false) const;
  bool extractCollectionVectorElementTypeFromStructPath(const std::string &structPath,
                                                        std::string &elemTypeOut) const;
  bool extractCollectionVectorElementType(const BindingInfo &binding,
                                          std::string &elemTypeOut) const;
  bool extractExperimentalSoaColumnElementTypeFromStructPath(const std::string &structPath,
                                                             std::string &elemTypeOut) const;
  bool extractExperimentalSoaVectorElementTypeFromStructPath(const std::string &structPath,
                                                             std::string &elemTypeOut) const;
  bool extractExperimentalSoaVectorElementType(const BindingInfo &binding,
                                               std::string &elemTypeOut) const;
  bool resolveExperimentalBorrowedSoaTypeText(const std::string &typeText,
                                              std::string &elemTypeOut) const;
  bool resolveDirectSoaVectorOrExperimentalBorrowedReceiver(
      const Expr &target,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveDirectReceiver,
      std::string &elemTypeOut);
  bool resolveSoaVectorOrExperimentalBorrowedReceiver(
      const Expr &target,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveDirectReceiver,
      std::string &elemTypeOut);

  bool resolveCallCollectionTypePath(const Expr &target,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     std::string &typePathOut);
  bool resolveCallCollectionTemplateArgs(const Expr &target,
                                         const std::string &expectedBase,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         std::vector<std::string> &argsOut);
  bool resolveInferArgsPackCountTarget(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const Expr &target,
                                       std::string &elemType) const;
  bool extractInferExperimentalKeyValueFieldTypes(const BindingInfo &binding,
                                                  std::string &keyTypeOut,
                                                  std::string &valueTypeOut) const;
  bool
  resolveInferExperimentalKeyValueTarget(const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         const Expr &target,
                                         std::string &keyTypeOut,
                                         std::string &valueTypeOut);
  bool resolveInferExperimentalKeyValueValueTarget(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const Expr &target,
      std::string &keyTypeOut,
      std::string &valueTypeOut);

  bool isUnqualifiedCollectionBuiltinName(const Expr &candidate, const char *helper) const;
  bool resolveVectorHelperMethodTarget(const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals,
                                       const Expr &receiver,
                                       const std::string &helperName,
                                       std::string &resolvedOut);
  bool resolveExprVectorHelperCall(const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals,
                                   const Expr &expr,
                                   bool allowStatementOnlyMutator,
                                   bool &hasResolutionOut,
                                   std::string &resolvedPathOut,
                                   size_t &receiverIndexOut);

  bool resolveDeclaredSumMethodTarget(const std::string &sumPath,
                                      const std::string &normalizedMethodName,
                                      std::string &resolvedOut,
                                      bool &isBuiltinOut) const;
  bool resolveExplicitOrCanonicalCollectionMethodTarget(
      const std::string &path,
      const std::string &explicitRemovedMethodPath,
      const std::string &normalizedMethodName,
      const Expr &receiver,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      std::string &resolvedOut,
      bool &isBuiltinOut);
  std::string classifyVectorCompatHelperParamFamily(const BindingInfo &binding) const;
  bool explicitVectorCompatHelperFamilyHasCompatibleReceiver(std::string_view path,
                                                             std::string_view receiverFamily) const;
  std::string
  classifyExplicitVectorHelperReceiver(const Expr &receiverExpr,
                                       const std::vector<ParameterInfo> &params,
                                       const std::unordered_map<std::string, BindingInfo> &locals);
  bool hasReceiverCompatibleExplicitVectorHelperPath(
      const std::string &path,
      const Expr &receiverExpr,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals);
  bool preferExplicitCanonicalVectorHelperForReceiver(
      const Expr &receiverExpr,
      const std::string &explicitVectorHelperPath,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals);
  std::optional<bool> tryResolveExplicitCanonicalVectorCountMethodTarget(
      const Expr &receiverExpr,
      const std::string &explicitVectorHelperPath,
      const std::string &normalizedMethodName,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      std::string &resolvedOut,
      bool &isBuiltinOut);
  bool withPreservedError(const std::function<bool()> &fn);
  void inferMethodTargetReceiverType(const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals,
                                     const Expr &receiver,
                                     std::string &typeNameOut,
                                     std::string &typeTemplateArgOut);
  bool maybeFailRetiredMaybeMutableHelperForType(const std::string &typeName,
                                                 const std::string &typeTemplateArg,
                                                 const std::string &normalizedMethodName,
                                                 const Expr &receiver,
                                                 bool &handledOut);
  bool resolveRetiredMaybeMutableHelperMethodTarget(
      const Expr &receiver,
      const std::string &normalizedMethodName,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      bool &handledOut);
  std::string resolveMethodTargetStructTypePath(const std::string &typeName,
                                                const std::string &namespacePrefix) const;
  std::string preferredBorrowedSoaHelperTargetForCollectionMethod(std::string helperName) const;
  bool resolveFieldBindingTarget(const std::vector<ParameterInfo> &params,
                                 const std::unordered_map<std::string, BindingInfo> &locals,
                                 const Expr &target,
                                 BindingInfo &bindingOut);
  bool extractWrappedPointeeType(const std::string &typeText, std::string &pointeeTypeOut) const;
  bool extractExperimentalKeyValueFieldTypes(const BindingInfo &binding,
                                             std::string &keyTypeOut,
                                             std::string &valueTypeOut) const;
  bool isWrappedKeyValueTypeText(const std::string &typeText) const;
  bool extractAnyKeyValueTypes(const BindingInfo &binding,
                               std::string &keyTypeOut,
                               std::string &valueTypeOut) const;
  bool resolveCurrentDefinitionParamBinding(const std::string &name, BindingInfo &bindingOut) const;
  bool resolveArgsPackCountTarget(const Expr &target,
                                  std::string &elemType,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals) const;
  bool
  resolveArgsPackAccessTarget(const Expr &target,
                              std::string &elemType,
                              const std::vector<ParameterInfo> &params,
                              const std::unordered_map<std::string, BindingInfo> &locals) const;
  bool resolveIndexedArgsPackElementType(
      const Expr &target,
      std::string &elemTypeOut,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn) const;
  bool resolveDereferencedIndexedArgsPackElementType(
      const Expr &target,
      std::string &elemTypeOut,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn) const;
  bool resolveWrappedIndexedArgsPackElementType(
      const Expr &target,
      std::string &elemTypeOut,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn) const;
  bool isWrappedKeyValueReceiver(
      const Expr &receiverExpr,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool isCanonicalKeyValueReceiver(const Expr &receiverExpr,
                                   const std::vector<ParameterInfo> &params,
                                   const std::unordered_map<std::string, BindingInfo> &locals);
  bool
  resolveExperimentalKeyValueTarget(const Expr &target,
                                    std::string &keyTypeOut,
                                    std::string &valueTypeOut,
                                    const std::vector<ParameterInfo> &params,
                                    const std::unordered_map<std::string, BindingInfo> &locals);
  std::string borrowedKeyValueHelperNameForReceiver(
      const Expr &receiverExpr,
      const std::string &helperName,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  std::string preferredKeyValueMethodTarget(
      const Expr &receiverExpr,
      const std::string &helperName,
      const std::string &explicitKeyValueHelperPath,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool setPreferredKeyValueMethodTarget(const Expr &receiverExpr,
                                        const std::string &helperName,
                                        const std::string &explicitKeyValueHelperPath,
                                        const Expr &receiver,
                                        const std::string &explicitRemovedMethodPath,
                                        const std::string &normalizedMethodName,
                                        const std::vector<ParameterInfo> &params,
                                        const std::unordered_map<std::string, BindingInfo> &locals,
                                        std::string &resolvedOut,
                                        bool &isBuiltinOut);
  bool extractCollectionElementType(const std::string &typeText,
                                    const std::string &expectedBase,
                                    std::string &elemTypeOut) const;
  bool resolveArrayTarget(
      const Expr &target,
      std::string &elemType,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool resolveBorrowedVectorReceiver(const Expr &candidate,
                                     std::string &elemTypeOut,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals);
  bool resolveVectorTarget(
      const Expr &target,
      std::string &elemType,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool resolveSoaVectorTarget(
      const Expr &target,
      std::string &elemType,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  std::optional<std::string>
  noImportSoaHelperCallDiagnostic(const Expr &expr,
                                  const std::vector<ParameterInfo> &params,
                                  const std::unordered_map<std::string, BindingInfo> &locals);
  bool resolveStringTarget(
      const Expr &target,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool resolveArgsPackElementMethodTarget(
      const std::string &elementTypeText,
      const Expr &receiverExpr,
      const std::string &normalizedMethodName,
      const std::function<bool(const std::string &)> &setCollectionMethodTarget,
      const std::function<bool(const Expr &, const std::string &)>
          &setPreferredKeyValueMethodTargetFn,
      std::string &resolvedOut,
      bool &isBuiltinOut);
  std::string
  explicitRemovedCollectionMethodPathForCallNamespace(const std::string &rawMethodName,
                                                      const std::string &callNamespacePrefix) const;
  bool
  resolveCollectionVectorValueTarget(const Expr &target,
                                     std::string &elemTypeOut,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals);
  bool resolveKeyValueTarget(
      const Expr &target,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool resolveMethodTargetKeyValueValueType(
      const Expr &target,
      std::string &valueTypeOut,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  std::string preferredBorrowedSoaAccessHelperTarget(std::string_view helperName) const;
  bool tryRedirectConcreteExperimentalSoaMethodTarget(
      const std::string &resolvedType,
      const std::string &canonicalCollectionHelperName,
      const Expr &receiver,
      const std::string &explicitRemovedMethodPath,
      const std::string &normalizedMethodName,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      std::string &resolvedOut,
      bool &isBuiltinOut);
  bool resolveExplicitDirectCallReturnMethodTarget(
      const Expr &receiverExpr,
      const std::string &canonicalCollectionHelperName,
      const std::string &normalizedMethodName,
      const Expr &receiver,
      const std::string &explicitRemovedMethodPath,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      std::string &resolvedOut,
      bool &isBuiltinOut);
  bool isValueSurfaceAccessMethodName(std::string_view helperName) const;
  bool isCanonicalKeyValueAccessMethodName(std::string_view helperName) const;
  std::string preferredBufferMethodTarget(const std::string &helperName) const;
  bool
  resolveCollectionMethodFromTypePath(const std::string &collectionTypePath,
                                      const std::string &normalizedMethodName,
                                      const Expr &receiver,
                                      const std::string &explicitVectorHelperPath,
                                      const std::string &explicitKeyValueHelperPath,
                                      const std::string &explicitRemovedMethodPath,
                                      const std::vector<ParameterInfo> &params,
                                      const std::unordered_map<std::string, BindingInfo> &locals,
                                      std::string &resolvedOut,
                                      bool &isBuiltinOut);
  std::string getDirectKeyValueHelperCompatibilityPath(
      const Expr &candidate,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::function<bool(const Expr &, std::string &)> &resolveArgsPackAccessTargetFn);
  bool resolveCollectionVectorMetadataMethodTarget(
      const std::string &normalizedMethodName,
      const Expr &receiver,
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      std::string &resolvedOut,
      bool &isBuiltinOut);
  std::string explicitVectorMethodPath(const std::string &rawMethodName,
                                       const std::string &callNamespacePrefix) const;
  std::string explicitKeyValueMethodPath(const std::string &rawMethodName,
                                         const std::string &callNamespacePrefix) const;
  bool
  setIndexedArgsPackKeyValueMethodTarget(const Expr &receiverExpr,
                                         const std::string &helperName,
                                         const std::string &explicitKeyValueHelperPath,
                                         const Expr &receiver,
                                         const std::string &explicitRemovedMethodPath,
                                         const std::string &normalizedMethodName,
                                         const std::vector<ParameterInfo> &params,
                                         const std::unordered_map<std::string, BindingInfo> &locals,
                                         std::string &resolvedOut,
                                         bool &isBuiltinOut);
  bool resolveExplicitRootKeyValueMethodPath(const std::string &explicitKeyValueHelperPath,
                                             const Expr &receiver,
                                             std::string &resolvedOut,
                                             bool &isBuiltinOut);
  bool resolveMethodTargetGenericFallback(
      const std::vector<ParameterInfo> &params,
      const std::unordered_map<std::string, BindingInfo> &locals,
      const std::string &callNamespacePrefix,
      const Expr &receiver,
      const std::string &normalizedMethodName,
      const std::string &canonicalCollectionHelperName,
      const std::string &explicitVectorHelperPath,
      const std::string &explicitKeyValueHelperPath,
      const std::string &explicitRemovedMethodPath,
      bool traceFileErrorResult,
      const std::function<bool(std::string)> &failMethodTargetResolutionDiagnostic,
      const std::function<void(std::string_view, std::string_view, std::string_view)>
          &stampFileErrorResultFailure,
      std::string &resolvedOut,
      bool &isBuiltinOut);

private:
  SemanticValidatorState &state_;
  SemanticDiagnostics &diagnostics_;
  NameResolverHost host_;

  std::unordered_map<std::string, std::string> directImportAliases_;
  std::unordered_map<std::string, std::string> transitiveImportAliases_;
  std::unordered_map<std::string, std::string> importAliases_;
  // Bare names that two or more imported modules export, with the sorted exporting paths.
  std::unordered_map<std::string, std::vector<std::string>> ambiguousImportAliases_;
  bool mathImportAll_ = false;
  std::unordered_set<std::string> mathImports_;

  mutable std::vector<std::pair<std::string, size_t>> definitionPathIndex_;
  mutable size_t definitionPathIndexSize_ = static_cast<size_t>(-1);
  mutable std::set<std::string> definitionFamilyPathIndex_;
  mutable bool definitionFamilyPathIndexValid_ = false;
  mutable std::set<std::string> declaredDefinitionPathIndex_;
  mutable bool declaredDefinitionPathIndexValid_ = false;
  mutable std::unordered_map<std::string, bool> definitionFamilyPathAnswerCache_;
  struct ImportedPathAnswer {
    bool byMainImports = false;
    std::optional<bool> byProgramImports;
  };
  mutable std::unordered_map<std::string, ImportedPathAnswer> importedPathCache_;
  mutable const std::vector<std::string> *importedPathCacheSourceImports_ = nullptr;
  mutable const std::vector<std::string> *importedPathCacheImports_ = nullptr;
  mutable size_t importedPathCacheSourceImportCount_ = 0;
  mutable size_t importedPathCacheImportCount_ = 0;
  mutable std::unordered_map<std::string, std::string> caseInsensitiveRootStructCache_;
  mutable size_t caseInsensitiveRootStructCacheSize_ = static_cast<size_t>(-1);
  mutable std::unordered_map<std::string, std::string> containerErrorHelperTargetCache_;
  std::unordered_set<std::string> overloadFamilyBasePaths_;
  std::unordered_map<std::string, std::string> uniqueSpecializationPathByBase_;
  std::unordered_set<std::string> ambiguousSpecializationBasePaths_;
  mutable CallTargetResolutionScratch callTargetResolutionScratch_;
};

} // namespace primec::semantics
