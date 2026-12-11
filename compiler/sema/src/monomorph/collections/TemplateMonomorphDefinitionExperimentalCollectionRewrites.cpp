#include "monomorph/TemplateMonomorphAssignmentTargetResolution.h"
#include "monomorph/TemplateMonomorphBindingBlockInference.h"
#include "monomorph/TemplateMonomorphBindingCallInference.h"
#include "monomorph/TemplateMonomorphDefinitionBindingSetup.h"
#include "monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.h"
#include "monomorph/TemplateMonomorphDefinitionReturnOrchestration.h"
#include "monomorph/rewrites/TemplateMonomorphDefinitionRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExecutionRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.h"
#include "monomorph/rewrites/TemplateMonomorphExpressionRewrite.h"
#include "monomorph/TemplateMonomorphFallbackTypeInference.h"
#include "monomorph/TemplateMonomorphFinalOrchestration.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInference.h"
#include "monomorph/TemplateMonomorphMethodTargets.h"
#include "monomorph/TemplateMonomorphTemplateSpecialization.h"
#include "monomorph/TemplateMonomorphTypeResolution.h"
#include "helpers/SemanticsHelpers.h"
#include "inference/collections/SemanticsValidatorInferCollectionCompatibilityInternal.h"
#include "helpers/StdlibCollectionSurfaceHelpers.h"
#include "monomorph/TemplateMonomorphCoreUtilities.h"
#include "monomorph/TemplateMonomorphSetupUtilities.h"
#include "monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.h"
#include "monomorph/TemplateMonomorphSourceDefinitionSetup.h"
#include "monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.h"
#include "primec/support/CollectionSpellingClassifier.h"
#include "primec/support/StdlibSurfaceRegistry.h"

#include <sstream>


namespace primec {

void rewriteDefinitionExperimentalKeyValueConstructorValue(Expr &valueExpr,
                                                           LocalTypeMap &locals,
                                                           std::vector<semantics::ParameterInfo> &params,
                                                           const SubstMap &mapping,
                                                           const std::unordered_set<std::string> &allowedParams,
                                                           const std::string &namespacePrefix,
                                                           Context &ctx,
                                                           bool allowMathBare,
                                                           std::string &error) {
  (void)rewriteCanonicalExperimentalKeyValueConstructorExpr(
      valueExpr, locals, params, mapping, allowedParams, namespacePrefix, ctx, allowMathBare, error);
}

void rewriteDefinitionExperimentalVectorConstructorValue(Expr &valueExpr,
                                                         LocalTypeMap &locals,
                                                         std::vector<semantics::ParameterInfo> &params,
                                                         const SubstMap &mapping,
                                                         const std::unordered_set<std::string> &allowedParams,
                                                         const std::string &namespacePrefix,
                                                         Context &ctx,
                                                         bool allowMathBare,
                                                         std::string &error) {
  (void)rewriteCanonicalExperimentalVectorConstructorExpr(
      valueExpr, locals, params, mapping, allowedParams, namespacePrefix, ctx, allowMathBare, error);
}

void rewriteDefinitionExperimentalVectorReturnConstructors(Expr &candidate,
                                                           LocalTypeMap &locals,
                                                           std::vector<semantics::ParameterInfo> &params,
                                                           const SubstMap &mapping,
                                                           const std::unordered_set<std::string> &allowedParams,
                                                           const std::string &namespacePrefix,
                                                           Context &ctx,
                                                           bool allowMathBare,
                                                           std::string &error) {
  rewriteExperimentalConstructorReturnTree(candidate, [&](Expr &valueExpr) {
    rewriteDefinitionExperimentalVectorConstructorValue(
        valueExpr, locals, params, mapping, allowedParams, namespacePrefix, ctx, allowMathBare, error);
  });
}

void rewriteDefinitionExperimentalKeyValueReturnConstructors(Expr &candidate,
                                                             LocalTypeMap &locals,
                                                             std::vector<semantics::ParameterInfo> &params,
                                                             const SubstMap &mapping,
                                                             const std::unordered_set<std::string> &allowedParams,
                                                             const std::string &namespacePrefix,
                                                             Context &ctx,
                                                             bool allowMathBare,
                                                             std::string &error) {
  rewriteExperimentalConstructorReturnTree(candidate, [&](Expr &valueExpr) {
    rewriteDefinitionExperimentalKeyValueConstructorValue(
        valueExpr, locals, params, mapping, allowedParams, namespacePrefix, ctx, allowMathBare, error);
  });
}

bool rewriteDefinitionExperimentalReturnConstructors(Expr &expr,
                                                     const ExperimentalCollectionReturnRewritePlan &plan,
                                                     LocalTypeMap &locals,
                                                     std::vector<semantics::ParameterInfo> &params,
                                                     const SubstMap &mapping,
                                                     const std::unordered_set<std::string> &allowedParams,
                                                     const std::string &namespacePrefix,
                                                     Context &ctx,
                                                     bool allowMathBare,
                                                     std::string &error) {
  return rewriteDefinitionReturnConstructors(
      expr,
      plan,
      [&](Expr &candidate) {
        rewriteDefinitionExperimentalVectorReturnConstructors(
            candidate, locals, params, mapping, allowedParams, namespacePrefix, ctx, allowMathBare, error);
      },
      [&](Expr &candidate) {
        rewriteDefinitionExperimentalKeyValueReturnConstructors(
            candidate, locals, params, mapping, allowedParams, namespacePrefix, ctx, allowMathBare, error);
      },
      error);
}

} // namespace primec
