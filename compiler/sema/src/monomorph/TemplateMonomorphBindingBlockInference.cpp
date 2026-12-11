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

bool inferBlockBodyBindingTypeForMonomorph(const Expr &initializer,
                                           const std::vector<semantics::ParameterInfo> &params,
                                           const LocalTypeMap &locals,
                                           bool allowMathBare,
                                           Context &ctx,
                                           semantics::BindingInfo &infoOut) {
  if (initializer.kind() != Expr::Kind::Call ||
      (!initializer.hasBodyArguments && initializer.bodyArguments().empty())) {
    return false;
  }
  const std::string resolved = resolveCalleePath(initializer, initializer.namespacePrefix(), ctx);
  if (ctx.sourceDefs.count(resolved) > 0) {
    return false;
  }
  if (!initializer.args().empty() || !initializer.templateArgs().empty() ||
      semantics::hasNamedArguments(initializer.argNames())) {
    return false;
  }
  if (initializer.bodyArguments().empty()) {
    return false;
  }

  LocalTypeMap blockLocals = locals;
  const Expr *valueExpr = nullptr;
  bool sawReturn = false;
  for (const auto &bodyExpr : initializer.bodyArguments()) {
    if (bodyExpr.isBinding) {
      semantics::BindingInfo binding;
      if (extractExplicitBindingType(bodyExpr, binding)) {
        if (binding.typeName == "auto" && bodyExpr.args().size() == 1 &&
            inferBindingTypeForMonomorph(
                bodyExpr.args().front(), params, blockLocals, allowMathBare, ctx, binding)) {
          blockLocals[bodyExpr.name()] = binding;
        } else {
          blockLocals[bodyExpr.name()] = binding;
        }
      } else if (bodyExpr.args().size() == 1) {
        if (inferBindingTypeForMonomorph(
                bodyExpr.args().front(), params, blockLocals, allowMathBare, ctx, binding)) {
          blockLocals[bodyExpr.name()] = binding;
        }
      }
      continue;
    }
    if (semantics::isReturnCall(bodyExpr)) {
      if (bodyExpr.args().size() != 1) {
        return false;
      }
      valueExpr = &bodyExpr.args().front();
      sawReturn = true;
      continue;
    }
    if (!sawReturn) {
      valueExpr = &bodyExpr;
    }
  }
  if (!valueExpr) {
    return false;
  }
  return inferBindingTypeForMonomorph(*valueExpr, params, blockLocals, allowMathBare, ctx, infoOut);
}

} // namespace primec
