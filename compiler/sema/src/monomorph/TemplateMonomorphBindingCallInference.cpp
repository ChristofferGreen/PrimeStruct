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

bool inferCallBindingTypeForMonomorph(const Expr &initializer,
                                      const std::vector<semantics::ParameterInfo> &params,
                                      const LocalTypeMap &locals,
                                      bool allowMathBare,
                                      Context &ctx,
                                      semantics::BindingInfo &infoOut,
                                      bool &handledOut) {
  handledOut = false;
  if (initializer.kind() != Expr::Kind::Call) {
    return false;
  }

  if (initializer.isMethodCall && initializer.name() == "ok" && initializer.args().size() == 2 &&
      initializer.templateArgs().empty() && !initializer.hasBodyArguments &&
      initializer.bodyArguments().empty()) {
    const Expr &receiver = initializer.args().front();
    if (receiver.kind() == Expr::Kind::Name &&
        semantics::normalizeBindingTypeName(receiver.name()) == "Result") {
      semantics::BindingInfo payloadInfo;
      if (!inferBindingTypeForMonomorph(
              initializer.args().back(), params, locals, allowMathBare, ctx, payloadInfo)) {
        handledOut = true;
        return false;
      }
      const std::string payloadTypeText = bindingTypeToString(payloadInfo);
      if (payloadTypeText.empty()) {
        handledOut = true;
        return false;
      }
      infoOut.typeName = "Result";
      infoOut.typeTemplateArg = payloadTypeText + ", _";
      return true;
    }
  }
  if (semantics::isIfCall(initializer) && initializer.args().size() == 3) {
    semantics::BindingInfo thenInfo;
    semantics::BindingInfo elseInfo;
    if (!inferBindingTypeForMonomorph(
            initializer.args()[1], params, locals, allowMathBare, ctx, thenInfo) ||
        !inferBindingTypeForMonomorph(
            initializer.args()[2], params, locals, allowMathBare, ctx, elseInfo)) {
      handledOut = true;
      return false;
    }
    if (bindingTypeToString(thenInfo) != bindingTypeToString(elseInfo)) {
      handledOut = true;
      return false;
    }
    infoOut = thenInfo;
    return true;
  }

  std::string resolved;
  if (initializer.isMethodCall) {
    if (!resolveMethodCallTemplateTarget(initializer, locals, ctx, resolved)) {
      resolved.clear();
    }
  } else {
    resolved = resolveCalleePath(initializer, initializer.namespacePrefix(), ctx, &locals, &params);
  }

  if (!initializer.isMethodCall && initializer.templateArgs().size() == 1) {
    const std::string experimentalPath = experimentalVectorConstructorInferencePath(resolved);
    if (!experimentalPath.empty() && ctx.sourceDefs.count(experimentalPath) > 0) {
      handledOut = true;
      infoOut.typeName = semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
      infoOut.typeTemplateArg = semantics::joinTemplateArgs(initializer.templateArgs());
      return true;
    }
    if (isCollectionVectorConstructorHelperPath(resolved)) {
      handledOut = true;
      infoOut.typeName = semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
      infoOut.typeTemplateArg = semantics::joinTemplateArgs(initializer.templateArgs());
      return true;
    }
  }
  if (!initializer.isMethodCall && initializer.templateArgs().empty()) {
    const std::string experimentalVectorPath = experimentalVectorConstructorInferencePath(resolved);
    if (!experimentalVectorPath.empty() && ctx.sourceDefs.count(experimentalVectorPath) > 0) {
      auto defIt = ctx.sourceDefs.find(resolved);
      if (defIt != ctx.sourceDefs.end()) {
        std::vector<std::string> inferredArgs;
        std::string inferError;
        if (inferImplicitTemplateArgs(defIt->second,
                                      initializer,
                                      locals,
                                      params,
                                      SubstMap{},
                                      {},
                                      initializer.namespacePrefix(),
                                      ctx,
                                      allowMathBare,
                                      inferredArgs,
                                      inferError) &&
            inferredArgs.size() == 1) {
          infoOut.typeName = semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
          infoOut.typeTemplateArg = semantics::joinTemplateArgs(inferredArgs);
          return true;
        }
        if (!inferError.empty()) {
          handledOut = true;
          return false;
        }
        defIt = ctx.sourceDefs.find(resolved);
        if (defIt == ctx.sourceDefs.end()) {
          handledOut = true;
          return false;
        }
        for (const auto &transform : defIt->second.transforms) {
          if (transform.name != "return" || transform.templateArgs.size() != 1) {
            continue;
          }
          std::string valueType;
          if (extractCollectionVectorValueTypeFromTypeText(transform.templateArgs.front(), valueType)) {
            infoOut.typeName = semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
            infoOut.typeTemplateArg = valueType;
            return true;
          }
        }
      }
    }
    if (isCollectionVectorConstructorHelperPath(resolved)) {
      auto defIt = ctx.sourceDefs.find(resolved);
      if (defIt != ctx.sourceDefs.end()) {
        std::vector<std::string> inferredArgs;
        std::string inferError;
        if (inferImplicitTemplateArgs(defIt->second,
                                      initializer,
                                      locals,
                                      params,
                                      SubstMap{},
                                      {},
                                      initializer.namespacePrefix(),
                                      ctx,
                                      allowMathBare,
                                      inferredArgs,
                                      inferError) &&
            inferredArgs.size() == 1) {
          infoOut.typeName = semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
          infoOut.typeTemplateArg = semantics::joinTemplateArgs(inferredArgs);
          return true;
        }
        if (!inferError.empty()) {
          handledOut = true;
          return false;
        }
        defIt = ctx.sourceDefs.find(resolved);
        if (defIt == ctx.sourceDefs.end()) {
          handledOut = true;
          return false;
        }
        for (const auto &transform : defIt->second.transforms) {
          if (transform.name != "return" || transform.templateArgs.size() != 1) {
            continue;
          }
          std::string valueType;
          if (extractCollectionVectorValueTypeFromTypeText(transform.templateArgs.front(), valueType)) {
            infoOut.typeName = semantics::canonicalVectorTypeIdentityPrefix() + "Vector";
            infoOut.typeTemplateArg = valueType;
            return true;
          }
        }
      }
    }
  }
  if (resolved.empty()) {
    return false;
  }

  auto defIt = ctx.sourceDefs.find(resolved);
  if (defIt == ctx.sourceDefs.end()) {
    return false;
  }
  if (isStructDefinition(defIt->second)) {
    infoOut.typeName = resolved;
    infoOut.typeTemplateArg.clear();
    // A templated struct constructor keeps its explicit template arguments
    // so a consumer (such as an [auto] parameter) sees the concrete
    // specialization.
    if (!initializer.isMethodCall && !defIt->second.templateArgs.empty() &&
        initializer.templateArgs().size() == defIt->second.templateArgs.size()) {
      infoOut.typeTemplateArg = semantics::joinTemplateArgs(initializer.templateArgs());
    }
    return true;
  }

  std::vector<std::string> effectiveTemplateArgs = initializer.templateArgs();
  if (effectiveTemplateArgs.empty() && !defIt->second.templateArgs.empty()) {
    std::string inferError;
    if (!inferImplicitTemplateArgs(defIt->second,
                                   initializer,
                                   locals,
                                   params,
                                   SubstMap{},
                                   {},
                                   initializer.namespacePrefix(),
                                   ctx,
                                   allowMathBare,
                                   effectiveTemplateArgs,
                                   inferError)) {
      if (!inferError.empty()) {
        handledOut = true;
        return false;
      }
      effectiveTemplateArgs.clear();
    }
  }

  std::unordered_set<std::string> allowedParams(defIt->second.templateArgs.begin(), defIt->second.templateArgs.end());
  SubstMap returnTypeMapping;
  if (effectiveTemplateArgs.size() == defIt->second.templateArgs.size()) {
    returnTypeMapping.reserve(effectiveTemplateArgs.size());
    for (size_t i = 0; i < effectiveTemplateArgs.size(); ++i) {
      returnTypeMapping.emplace(defIt->second.templateArgs[i], effectiveTemplateArgs[i]);
    }
  }
  for (const auto &transform : defIt->second.transforms) {
    if (transform.name != "return" || transform.templateArgs.size() != 1) {
      continue;
    }
    const std::string &returnType = transform.templateArgs.front();
    if (returnType == "auto") {
      break;
    }
    std::string resolvedError;
    ResolvedType resolvedReturnType =
        resolveTypeString(returnType, returnTypeMapping, allowedParams, defIt->second.namespacePrefix, ctx,
                          resolvedError);
    if (!resolvedError.empty() || !resolvedReturnType.concrete || resolvedReturnType.text.empty()) {
      break;
    }
    std::string base;
    std::string argText;
    if (semantics::splitTemplateTypeName(resolvedReturnType.text, base, argText) && !base.empty()) {
      infoOut.typeName = base;
      infoOut.typeTemplateArg = argText;
    } else {
      infoOut.typeName = resolvedReturnType.text;
      infoOut.typeTemplateArg.clear();
    }
    return true;
  }
  return inferDefinitionReturnBindingForTemplatedFallback(defIt->second, allowMathBare, ctx, infoOut);
}

} // namespace primec
