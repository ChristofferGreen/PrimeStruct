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
#include "monomorph/TemplateMonomorphImplicitTemplateInferencePacks.h"
#include "monomorph/TemplateMonomorphImplicitTemplateInferenceLambdas.h"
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

#include "primec/support/CollectionHelperNames.h"

namespace primec {

bool extractSpecializedSumTemplateArgsFromTypeText(std::string typeText, std::string paramBaseType, const std::vector<std::string> &paramNames, std::vector<std::string> &templateArgsOut, Context &ctx) {
  templateArgsOut.clear();
  if (paramNames.size() != 1) {
    return false;
  }
  typeText = semantics::normalizeBindingTypeName(typeText);
  paramBaseType = semantics::normalizeBindingTypeName(paramBaseType);
  if (typeText.empty() || paramBaseType.empty()) {
    return false;
  }
  if (typeText.front() != '/') {
    typeText.insert(typeText.begin(), '/');
  }
  if (paramBaseType.front() != '/') {
    paramBaseType.insert(paramBaseType.begin(), '/');
  }
  const size_t paramLeafStart = paramBaseType.find_last_of('/');
  const size_t paramSearchStart =
      paramLeafStart == std::string::npos ? 0 : paramLeafStart + 1;
  if (const size_t generatedSuffix = paramBaseType.find("__", paramSearchStart);
      generatedSuffix != std::string::npos) {
    paramBaseType.erase(generatedSuffix);
  }
  if (typeText.rfind(paramBaseType + "__t", 0) != 0) {
    const size_t typeLeafStart = typeText.find_last_of('/');
    const std::string typeLeaf =
        typeLeafStart == std::string::npos
            ? typeText
            : typeText.substr(typeLeafStart + 1);
    const size_t paramLeafStartForMatch = paramBaseType.find_last_of('/');
    const std::string paramLeaf =
        paramLeafStartForMatch == std::string::npos
            ? paramBaseType
            : paramBaseType.substr(paramLeafStartForMatch + 1);
    if (typeLeaf.rfind(paramLeaf + "__t", 0) != 0) {
      return false;
    }
  }
  auto defIt = ctx.sourceDefs.find(typeText);
  if (defIt == ctx.sourceDefs.end() || !isSumDefinitionForMonomorphRefresh(defIt->second)) {
    return false;
  }
  std::string payloadType;
  for (const SumVariant &variant : defIt->second.sumVariants) {
    if (!variant.hasPayload) {
      continue;
    }
    std::string candidate = !variant.payloadTypeText.empty()
                                ? variant.payloadTypeText
                                : [&]() {
                                    semantics::BindingInfo payloadBinding;
                                    payloadBinding.typeName = variant.payloadType;
                                    payloadBinding.typeTemplateArg =
                                        semantics::joinTemplateArgs(variant.payloadTemplateArgs);
                                    return bindingTypeToString(payloadBinding);
                                  }();
    candidate = semantics::normalizeBindingTypeName(candidate);
    if (candidate.empty()) {
      continue;
    }
    if (!payloadType.empty() && payloadType != candidate) {
      return false;
    }
    payloadType = std::move(candidate);
  }
  if (payloadType.empty()) {
    return false;
  }
  templateArgsOut.push_back(payloadType);
  return true;
}

namespace {

std::string specializationLeafForTypeText(std::string typeText) {
  typeText = semantics::normalizeBindingTypeName(typeText);
  const size_t angle = typeText.find('<');
  if (angle != std::string::npos) {
    typeText.erase(angle);
  }
  const size_t slash = typeText.find_last_of('/');
  return slash == std::string::npos ? typeText : typeText.substr(slash + 1);
}

const Definition *specializedStructDefinitionOfParamType(std::string typeText,
                                                         const std::string &paramBaseType,
                                                         const Context &ctx) {
  typeText = semantics::normalizeBindingTypeName(typeText);
  if (typeText.empty()) {
    return nullptr;
  }
  if (typeText.front() != '/') {
    typeText.insert(typeText.begin(), '/');
  }
  const std::string paramLeaf = specializationLeafForTypeText(paramBaseType);
  if (paramLeaf.empty() || specializationLeafForTypeText(typeText).rfind(paramLeaf + "__t", 0) != 0) {
    return nullptr;
  }
  const auto defIt = ctx.sourceDefs.find(typeText);
  if (defIt == ctx.sourceDefs.end() || defIt->second.instanceOfTemplate.empty() ||
      specializationLeafForTypeText(defIt->second.instanceOfTemplate) != paramLeaf) {
    return nullptr;
  }
  return &defIt->second;
}

} // namespace

bool isSpecializedStructOfParamType(std::string typeText, std::string paramBaseType, const Context &ctx) {
  return specializedStructDefinitionOfParamType(std::move(typeText), paramBaseType, ctx) != nullptr;
}

bool extractSpecializedStructTemplateArgsFromTypeText(std::string typeText,
                                                      std::string paramBaseType,
                                                      size_t paramCount,
                                                      std::vector<std::string> &templateArgsOut,
                                                      const Context &ctx) {
  templateArgsOut.clear();
  const Definition *specialization = specializedStructDefinitionOfParamType(std::move(typeText), paramBaseType, ctx);
  if (specialization == nullptr || specialization->instanceTemplateArgs.size() != paramCount) {
    return false;
  }
  templateArgsOut = specialization->instanceTemplateArgs;
  return true;
}

bool buildTypePackOrderedArguments(const Definition &def,
                                   const std::vector<semantics::ParameterInfo> &callParams,
                                   const std::vector<Expr> *orderedCallArgs,
                                   const std::vector<std::optional<std::string>> *orderedCallArgNames,
                                   size_t typePackParamIndex,
                                   std::vector<const Expr *> &orderedArgs,
                                   std::vector<const Expr *> &packedArgs,
                                   size_t &packedParamIndex,
                                   std::string &error) {
  orderedArgs.assign(callParams.size(), nullptr);
  packedArgs.clear();
  packedParamIndex = typePackParamIndex;
  size_t positionalIndex = 0;
  for (size_t i = 0; i < orderedCallArgs->size(); ++i) {
    const Expr &arg = (*orderedCallArgs)[i];
    if (i < orderedCallArgNames->size() && (*orderedCallArgNames)[i].has_value()) {
      const std::string &name = *(*orderedCallArgNames)[i];
      size_t namedIndex = callParams.size();
      for (size_t paramIndex = 0; paramIndex < callParams.size(); ++paramIndex) {
        if (callParams[paramIndex].name == name) {
          namedIndex = paramIndex;
          break;
        }
      }
      if (namedIndex >= callParams.size()) {
        error = "unknown named argument: " + name;
        return false;
      }
      if (namedIndex == typePackParamIndex) {
        error = "named arguments cannot bind heterogeneous value-pack parameter: " +
                name;
        return false;
      }
      if (orderedArgs[namedIndex] != nullptr) {
        error = "named argument duplicates parameter: " + name;
        return false;
      }
      orderedArgs[namedIndex] = &arg;
      continue;
    }
    if (arg.isSpread) {
      error = "heterogeneous value-pack inference does not support spread forwarding on " +
              def.fullPath;
      return false;
    }
    while (positionalIndex < typePackParamIndex &&
           orderedArgs[positionalIndex] != nullptr) {
      ++positionalIndex;
    }
    if (positionalIndex >= typePackParamIndex) {
      packedArgs.push_back(&arg);
      continue;
    }
    orderedArgs[positionalIndex] = &arg;
    ++positionalIndex;
  }
  for (size_t i = 0; i < typePackParamIndex; ++i) {
    if (orderedArgs[i] != nullptr) {
      continue;
    }
    if (callParams[i].defaultExpr != nullptr) {
      orderedArgs[i] = callParams[i].defaultExpr;
      continue;
    }
    error = "argument count mismatch for " + def.fullPath;
    return false;
  }
  return true;
}

} // namespace primec
