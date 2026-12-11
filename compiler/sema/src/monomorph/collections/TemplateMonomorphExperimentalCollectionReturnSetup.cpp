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

ExperimentalCollectionReturnRewritePlan inferExperimentalCollectionReturnRewritePlan(
    const Definition &def,
    const SubstMap &mapping,
    const std::unordered_set<std::string> &allowedParams,
    bool allowMathBare,
    Context &ctx) {
  ExperimentalCollectionReturnRewritePlan plan;
  for (const auto &transform : def.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    if (transform.templateArgs.front() != "auto") {
      plan.hasExplicitNonAutoReturn = true;
    }
    if (resolvesCollectionVectorValueTypeText(transform.templateArgs.front())) {
      plan.expectedCollectionVectorReturn = true;
    }
    if (resolvesExperimentalKeyValueTypeText(
            transform.templateArgs.front(), mapping, allowedParams, def.namespacePrefix, ctx)) {
      plan.expectedExperimentalKeyValueReturn = true;
    }
  }

  if (!plan.expectedCollectionVectorReturn && !plan.expectedExperimentalKeyValueReturn &&
      !plan.hasExplicitNonAutoReturn) {
    semantics::BindingInfo inferredReturnInfo;
    if (inferDefinitionReturnBindingForTemplatedFallback(def, allowMathBare, ctx, inferredReturnInfo)) {
      std::string inferredReturnType = inferredReturnInfo.typeName;
      if (!inferredReturnInfo.typeTemplateArg.empty()) {
        inferredReturnType += "<" + inferredReturnInfo.typeTemplateArg + ">";
      }
      plan.expectedCollectionVectorReturn = resolvesCollectionVectorValueTypeText(inferredReturnType);
      plan.expectedExperimentalKeyValueReturn = resolvesExperimentalKeyValueTypeText(
          inferredReturnType, mapping, allowedParams, def.namespacePrefix, ctx);
    }
  }

  return plan;
}

DefinitionReturnStatementSelection determineDefinitionReturnStatementSelection(const Definition &def) {
  DefinitionReturnStatementSelection selection;
  selection.implicitReturnStmtIndex = def.statements.size();
  for (size_t stmtIndex = 0; stmtIndex < def.statements.size(); ++stmtIndex) {
    if (semantics::isReturnCall(def.statements[stmtIndex])) {
      selection.sawExplicitReturn = true;
      break;
    }
    if (!def.statements[stmtIndex].isBinding) {
      selection.implicitReturnStmtIndex = stmtIndex;
    }
  }
  return selection;
}

} // namespace primec
