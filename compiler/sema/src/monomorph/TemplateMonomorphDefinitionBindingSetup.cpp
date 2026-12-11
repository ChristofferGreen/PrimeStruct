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

bool tryAppendDefinitionParameterBinding(Expr &param,
                                         bool allowMathBare,
                                         Context &ctx,
                                         LocalTypeMap &locals,
                                         std::vector<semantics::ParameterInfo> &paramsOut) {
  semantics::BindingInfo info;
  if (semantics::isCompileTimeTypeBinding(param)) {
    return false;
  }
  if (extractExplicitBindingType(param, info)) {
    if (info.typeName == "auto" && param.args().size() == 1 &&
        inferBindingTypeForMonomorph(param.args().front(), {}, {}, allowMathBare, ctx, info)) {
      locals[param.name()] = info;
    } else {
      locals[param.name()] = info;
    }
    semantics::ParameterInfo paramInfo;
    paramInfo.name = param.name();
    paramInfo.binding = info;
    if (param.args().size() == 1) {
      paramInfo.defaultExpr = &param.mutableArgs().front();
    }
    paramsOut.push_back(std::move(paramInfo));
    return true;
  }
  if (!param.isBinding || param.args().size() != 1) {
    return false;
  }
  if (!inferBindingTypeForMonomorph(param.args().front(), {}, {}, allowMathBare, ctx, info)) {
    return false;
  }
  locals[param.name()] = info;
  semantics::ParameterInfo paramInfo;
  paramInfo.name = param.name();
  paramInfo.binding = info;
  paramInfo.defaultExpr = &param.mutableArgs().front();
  paramsOut.push_back(std::move(paramInfo));
  return true;
}

bool rewriteDefinitionParameters(std::vector<Expr> &parameters,
                                 const SubstMap &mapping,
                                 const std::unordered_set<std::string> &allowedParams,
                                 const std::string &namespacePrefix,
                                 Context &ctx,
                                 std::string &error,
                                 LocalTypeMap &locals,
                                 std::vector<semantics::ParameterInfo> &paramsOut,
                                 bool allowMathBare) {
  for (auto &param : parameters) {
    if (!rewriteExpr(param, mapping, allowedParams, namespacePrefix, ctx, error, locals, paramsOut, allowMathBare)) {
      return false;
    }
    tryAppendDefinitionParameterBinding(param, allowMathBare, ctx, locals, paramsOut);
  }
  return true;
}

void recordDefinitionStatementBindingLocal(Expr &stmt,
                                           const std::vector<semantics::ParameterInfo> &params,
                                           const LocalTypeMap &locals,
                                           bool allowMathBare,
                                           Context &ctx,
                                           LocalTypeMap &localsOut) {
  semantics::BindingInfo info;
  if (semantics::isCompileTimeTypeBinding(stmt)) {
    info.typeName = "type";
    localsOut[stmt.name()] = info;
    return;
  }
  if (extractExplicitBindingType(stmt, info)) {
    if (info.typeName == "auto" && stmt.args().size() == 1 &&
        inferBindingTypeForMonomorph(
            stmt.args().front(), params, locals, allowMathBare, ctx, info)) {
      localsOut[stmt.name()] = info;
    } else {
      localsOut[stmt.name()] = info;
    }
    return;
  }
  if (!stmt.isBinding || stmt.args().size() != 1) {
    return;
  }
  if (inferBindingTypeForMonomorph(stmt.args().front(), params, locals, allowMathBare, ctx, info)) {
    localsOut[stmt.name()] = info;
  }
}

} // namespace primec
