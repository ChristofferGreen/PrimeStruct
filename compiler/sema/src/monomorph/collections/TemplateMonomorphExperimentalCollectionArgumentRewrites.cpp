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

std::vector<semantics::ParameterInfo> buildExperimentalConstructorRewriteParams(const Definition &targetDef,
                                                                     bool allowMathBare,
                                                                     Context &ctx) {
  std::vector<semantics::ParameterInfo> callParams;
  if (!targetDef.parameters.empty()) {
    callParams.reserve(targetDef.parameters.size());
    for (const auto &paramExpr : targetDef.parameters) {
      semantics::ParameterInfo paramInfo;
      paramInfo.name = paramExpr.name();
      inferCallTargetBinding(paramExpr, allowMathBare, ctx, paramInfo.binding);
      if (paramExpr.args().size() == 1) {
        paramInfo.defaultExpr = &paramExpr.args().front();
      }
      callParams.push_back(std::move(paramInfo));
    }
    return callParams;
  }
  if (!isStructDefinition(targetDef)) {
    return callParams;
  }
  for (const auto &fieldExpr : targetDef.statements) {
    if (!fieldExpr.isBinding) {
      continue;
    }
    semantics::ParameterInfo fieldInfo;
    fieldInfo.name = fieldExpr.name();
    inferCallTargetBinding(fieldExpr, allowMathBare, ctx, fieldInfo.binding);
    if (fieldExpr.args().size() == 1) {
      fieldInfo.defaultExpr = &fieldExpr.args().front();
    }
    callParams.push_back(std::move(fieldInfo));
  }
  return callParams;
}

} // namespace primec
