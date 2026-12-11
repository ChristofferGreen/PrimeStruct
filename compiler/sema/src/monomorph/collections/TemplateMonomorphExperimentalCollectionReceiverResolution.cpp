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

#include "primec/support/CollectionHelperNames.h"

namespace primec {

std::string experimentalCollectionValueBindingTypeText(const semantics::BindingInfo &binding) {
  const std::string normalizedType = semantics::normalizeBindingTypeName(binding.typeName);
  if (normalizedType == "Reference" || normalizedType == "Pointer") {
    return {};
  }
  return bindingTypeToString(binding);
}

std::string experimentalCollectionBorrowedBindingTypeText(const semantics::BindingInfo &binding) {
  const std::string normalizedType = semantics::normalizeBindingTypeName(binding.typeName);
  if ((normalizedType != "Reference" && normalizedType != "Pointer") || binding.typeTemplateArg.empty()) {
    return {};
  }
  return binding.typeTemplateArg;
}

std::string experimentalKeyValueBackingLeafForReceiverResolution(std::string typeName) {
  typeName = semantics::normalizeBindingTypeName(std::move(typeName));
  if (!typeName.empty() && typeName.front() == '/') {
    typeName.erase(typeName.begin());
  }
  const size_t leafStart = typeName.find_last_of('/');
  return leafStart == std::string::npos ? typeName : typeName.substr(leafStart + 1);
}

bool isUnspecializedExperimentalKeyValueBackingTypeForReceiverResolution(
    std::string typeName) {
  typeName = semantics::normalizeBindingTypeName(std::move(typeName));
  if (!typeName.empty() && typeName.front() == '/') {
    typeName.erase(typeName.begin());
  }
  return experimentalKeyValueBackingLeafForReceiverResolution(typeName) == "Map" &&
         isExperimentalCollectionBackingTypeName("map", "Map", typeName);
}

bool isSpecializedExperimentalKeyValueBackingTypeForReceiverResolution(
    std::string typeName) {
  typeName = semantics::normalizeBindingTypeName(std::move(typeName));
  if (!typeName.empty() && typeName.front() == '/') {
    typeName.erase(typeName.begin());
  }
  return experimentalKeyValueBackingLeafForReceiverResolution(typeName) != "Map" &&
         isExperimentalCollectionBackingTypeName("map", "Map", typeName);
}

bool isSpecializedCanonicalKeyValueBackingTypeForReceiverResolution(
    std::string typeName) {
  typeName = semantics::normalizeBindingTypeName(std::move(typeName));
  if (!typeName.empty() && typeName.front() == '/') {
    typeName.erase(typeName.begin());
  }
  std::string backingRoot = keyValueBackingTypePathLocal();
  if (!backingRoot.empty() && backingRoot.front() == '/') {
    backingRoot.erase(backingRoot.begin());
  }
  if (!backingRoot.empty() && typeName.rfind(backingRoot + "__", 0) == 0) {
    return true;
  }
  const primec::StdlibSurfaceMetadata *metadata =
      keyValueHelperSurfaceMetadataLocal();
  return metadata != nullptr && !metadata->backingTypeName.empty() &&
         typeName.rfind(std::string(metadata->backingTypeName) + "__", 0) == 0;
}

bool isRootMapConstructorReceiverExpr(const Expr *receiverExpr) {
  if (receiverExpr == nullptr || receiverExpr->kind() != Expr::Kind::Call ||
      receiverExpr->isMethodCall || receiverExpr->name().empty()) {
    return false;
  }
  std::string normalizedName = receiverExpr->name();
  if (!receiverExpr->namespacePrefix().empty() && normalizedName.find('/') == std::string::npos) {
    std::string normalizedPrefix = receiverExpr->namespacePrefix();
    if (!normalizedPrefix.empty() && normalizedPrefix.front() == '/') {
      normalizedPrefix.erase(normalizedPrefix.begin());
    }
    if (!normalizedPrefix.empty()) {
      normalizedName = normalizedPrefix + "/" + normalizedName;
    }
  }
  if (!normalizedName.empty() && normalizedName.front() == '/') {
    normalizedName.erase(normalizedName.begin());
  }
  return normalizedName == "map" || normalizedName.rfind("map__", 0) == 0;
}

bool isPublishedMapConstructorReceiverExpr(const Expr *receiverExpr,
                                           const std::string &namespacePrefix,
                                           Context &ctx) {
  if (receiverExpr == nullptr || receiverExpr->kind() != Expr::Kind::Call ||
      receiverExpr->isMethodCall || receiverExpr->isBinding) {
    return false;
  }
  return isResolvedPublishedKeyValueConstructorPath(
      resolveCalleePath(*receiverExpr, namespacePrefix, ctx));
}

bool inferPublishedMapConstructorReceiverTemplateArgs(
    const Expr *receiverExpr,
    const std::vector<semantics::ParameterInfo> &params,
    const LocalTypeMap &locals,
    bool allowMathBare,
    const std::string &namespacePrefix,
    Context &ctx,
    std::vector<std::string> &templateArgsOut) {
  templateArgsOut.clear();
  if (!isPublishedMapConstructorReceiverExpr(receiverExpr, namespacePrefix, ctx)) {
    return false;
  }
  if (receiverExpr->templateArgs().size() == 2) {
    templateArgsOut = receiverExpr->templateArgs();
    return true;
  }
  if (!receiverExpr->templateArgs().empty() || receiverExpr->args().empty() ||
      receiverExpr->args().size() % 2 != 0) {
    return false;
  }
  {
    // Entry-pack constructor receivers: derive K/V from the first entry's
    // template args instead of peeking at argument types pairwise.
    const auto isEntryConstructorArg = [&](const Expr &argExpr) {
      if (argExpr.kind() != Expr::Kind::Call || argExpr.isMethodCall || argExpr.name().empty()) {
        return false;
      }
      std::string path = argExpr.name();
      if (path.front() != '/') {
        std::string prefix = argExpr.namespacePrefix();
        if (!prefix.empty() && prefix.front() != '/') {
          prefix.insert(prefix.begin(), '/');
        }
        path = prefix.empty() ? "/" + path : prefix + "/" + path;
      }
      return isTemplateMonomorphMapEntryConstructorPath(path);
    };
    if (std::all_of(
            receiverExpr->args().begin(), receiverExpr->args().end(), isEntryConstructorArg)) {
      const Expr &firstEntry = receiverExpr->args().front();
      if (firstEntry.templateArgs().size() == 2) {
        templateArgsOut = firstEntry.templateArgs();
        return true;
      }
      return false;
    }
  }
  auto inferArgType = [&](const Expr &arg, std::string &typeTextOut) {
    semantics::BindingInfo binding;
    if (!inferBindingTypeForMonomorph(arg, params, locals, allowMathBare, ctx, binding)) {
      return false;
    }
    typeTextOut = bindingTypeToString(binding);
    return !typeTextOut.empty();
  };
  std::string keyType;
  std::string valueType;
  if (!inferArgType(receiverExpr->args()[0], keyType) ||
      !inferArgType(receiverExpr->args()[1], valueType)) {
    return false;
  }
  for (size_t i = 2; i + 1 < receiverExpr->args().size(); i += 2) {
    std::string nextKeyType;
    std::string nextValueType;
    if (!inferArgType(receiverExpr->args()[i], nextKeyType) ||
        !inferArgType(receiverExpr->args()[i + 1], nextValueType) ||
        semantics::normalizeBindingTypeName(nextKeyType) !=
            semantics::normalizeBindingTypeName(keyType) ||
        semantics::normalizeBindingTypeName(nextValueType) !=
            semantics::normalizeBindingTypeName(valueType)) {
      return false;
    }
  }
  templateArgsOut = {keyType, valueType};
  return true;
}

bool extractCollectionVectorElementTypeFromTypeText(const std::string &typeText,
                                                      const Context &ctx,
                                                      std::string &valueTypeOut) {
  valueTypeOut.clear();
  std::string normalizedType = semantics::normalizeBindingTypeName(typeText);
  while (true) {
    std::string base;
    std::string argText;
    if (semantics::splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
      std::string normalizedBase = semantics::normalizeBindingTypeName(base);
      if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
        std::vector<std::string> args;
        if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
          return false;
        }
        normalizedType = semantics::normalizeBindingTypeName(args.front());
        continue;
      }
      if (!normalizedBase.empty() && normalizedBase.front() == '/') {
        normalizedBase.erase(normalizedBase.begin());
      }
      if ((normalizedBase == "Vector" ||
           semantics::isLegacyExperimentalVectorCompatibilityPath("/" + normalizedBase)) &&
          !argText.empty()) {
        std::vector<std::string> args;
        if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
          return false;
        }
        valueTypeOut = args.front();
        return true;
      }
    }

    std::string resolvedPath = normalizedType;
    if (!resolvedPath.empty() && resolvedPath.front() != '/') {
      resolvedPath.insert(resolvedPath.begin(), '/');
    }
    std::string normalizedResolvedPath = semantics::normalizeBindingTypeName(resolvedPath);
    if (!normalizedResolvedPath.empty() && normalizedResolvedPath.front() == '/') {
      normalizedResolvedPath.erase(normalizedResolvedPath.begin());
    }
    if (!semantics::isLegacyExperimentalVectorCompatibilitySpecializedTypePath(
            "/" + normalizedResolvedPath)) {
      return false;
    }
    auto defIt = ctx.sourceDefs.find(resolvedPath);
    if (defIt == ctx.sourceDefs.end()) {
      return false;
    }
    for (const auto &fieldExpr : defIt->second.statements) {
      if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
        continue;
      }
      semantics::BindingInfo fieldBinding;
      if (!extractExplicitBindingType(fieldExpr, fieldBinding)) {
        continue;
      }
      if (semantics::normalizeBindingTypeName(fieldBinding.typeName) != "Pointer" || fieldBinding.typeTemplateArg.empty()) {
        continue;
      }
      std::string pointeeBase;
      std::string pointeeArgText;
      if (!semantics::splitTemplateTypeName(semantics::normalizeBindingTypeName(fieldBinding.typeTemplateArg), pointeeBase, pointeeArgText) ||
          semantics::normalizeBindingTypeName(pointeeBase) != "uninitialized") {
        continue;
      }
      std::vector<std::string> pointeeArgs;
      if (!semantics::splitTopLevelTemplateArgs(pointeeArgText, pointeeArgs) || pointeeArgs.size() != 1) {
        continue;
      }
      valueTypeOut = pointeeArgs.front();
      return true;
    }
    return false;
  }
}

bool extractExperimentalKeyValueReceiverTemplateArgsFromTypeText(const std::string &typeText,
                                                                 const Context &ctx,
                                                                 std::vector<std::string> &templateArgsOut) {
  std::string normalizedType = semantics::normalizeBindingTypeName(typeText);
  while (true) {
    std::string base;
    std::string argText;
    if (!semantics::splitTemplateTypeName(normalizedType, base, argText)) {
      break;
    }
    std::string normalizedBase = semantics::normalizeBindingTypeName(base);
    if (!normalizedBase.empty() && normalizedBase.front() == '/') {
      normalizedBase.erase(normalizedBase.begin());
    }
    if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
      std::vector<std::string> args;
      if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
        return false;
      }
      normalizedType = semantics::normalizeBindingTypeName(args.front());
      continue;
    }
    if (isUnspecializedExperimentalKeyValueBackingTypeForReceiverResolution(
            normalizedBase) ||
        semantics::isKeyValueCollectionTypeName(normalizedBase)) {
      return semantics::splitTopLevelTemplateArgs(argText, templateArgsOut) && templateArgsOut.size() == 2;
    }
    break;
  }
  std::string resolvedPath = normalizedType;
  if (!resolvedPath.empty() && resolvedPath.front() != '/') {
    resolvedPath.insert(resolvedPath.begin(), '/');
  }
  std::string normalizedResolvedPath = semantics::normalizeBindingTypeName(resolvedPath);
  if (!normalizedResolvedPath.empty() && normalizedResolvedPath.front() == '/') {
    normalizedResolvedPath.erase(normalizedResolvedPath.begin());
  }
  if (!isSpecializedExperimentalKeyValueBackingTypeForReceiverResolution(
          normalizedResolvedPath) &&
      !isSpecializedCanonicalKeyValueBackingTypeForReceiverResolution(
          normalizedResolvedPath)) {
    return false;
  }
  auto defIt = ctx.sourceDefs.find(resolvedPath);
  if (defIt == ctx.sourceDefs.end()) {
    return false;
  }
  std::string keyType;
  std::string valueType;
  for (const auto &fieldExpr : defIt->second.statements) {
    if (!fieldExpr.isBinding) {
      continue;
    }
    semantics::BindingInfo fieldBinding;
    if (!extractExplicitBindingType(fieldExpr, fieldBinding)) {
      continue;
    }
    std::string fieldValueType;
    if (!extractCollectionVectorElementTypeFromTypeText(bindingTypeToString(fieldBinding), ctx, fieldValueType)) {
      continue;
    }
    if (fieldExpr.name() == "keys") {
      keyType = fieldValueType;
    } else if (fieldExpr.name() == "payloads") {
      valueType = fieldValueType;
    }
  }
  if (keyType.empty() || valueType.empty()) {
    return false;
  }
  templateArgsOut = {keyType, valueType};
  return true;
}

bool extractCollectionVectorValueReceiverTemplateArgsFromTypeText(const std::string &typeText,
                                                                    const Context &ctx,
                                                                    std::vector<std::string> &templateArgsOut) {
  std::string normalizedType = semantics::normalizeBindingTypeName(typeText);
  std::string base;
  std::string argText;
  if (semantics::splitTemplateTypeName(normalizedType, base, argText)) {
    std::string normalizedBase = semantics::normalizeBindingTypeName(base);
    if (!normalizedBase.empty() && normalizedBase.front() == '/') {
      normalizedBase.erase(normalizedBase.begin());
    }
    if ((normalizedBase == "Vector" ||
         semantics::isLegacyExperimentalVectorCompatibilityPath("/" + normalizedBase)) &&
        !argText.empty()) {
      return semantics::splitTopLevelTemplateArgs(argText, templateArgsOut) && templateArgsOut.size() == 1;
    }
  }
  std::string resolvedPath = normalizedType;
  if (!resolvedPath.empty() && resolvedPath.front() != '/') {
    resolvedPath.insert(resolvedPath.begin(), '/');
  }
  std::string normalizedResolvedPath = semantics::normalizeBindingTypeName(resolvedPath);
  if (!normalizedResolvedPath.empty() && normalizedResolvedPath.front() == '/') {
    normalizedResolvedPath.erase(normalizedResolvedPath.begin());
  }
  if (!semantics::isLegacyExperimentalVectorCompatibilitySpecializedTypePath(
          "/" + normalizedResolvedPath)) {
    return false;
  }
  auto defIt = ctx.sourceDefs.find(resolvedPath);
  if (defIt == ctx.sourceDefs.end()) {
    return false;
  }
  for (const auto &fieldExpr : defIt->second.statements) {
    if (!fieldExpr.isBinding || fieldExpr.name() != "data") {
      continue;
    }
    semantics::BindingInfo fieldBinding;
    if (!extractExplicitBindingType(fieldExpr, fieldBinding)) {
      continue;
    }
    if (semantics::normalizeBindingTypeName(fieldBinding.typeName) != "Pointer" || fieldBinding.typeTemplateArg.empty()) {
      continue;
    }
    std::string pointeeBase;
    std::string pointeeArgText;
    if (!semantics::splitTemplateTypeName(semantics::normalizeBindingTypeName(fieldBinding.typeTemplateArg), pointeeBase, pointeeArgText) ||
        semantics::normalizeBindingTypeName(pointeeBase) != "uninitialized") {
      continue;
    }
    return semantics::splitTopLevelTemplateArgs(pointeeArgText, templateArgsOut) && templateArgsOut.size() == 1;
  }
  return false;
}

bool extractExperimentalSoaVectorValueReceiverTemplateArgsFromTypeText(const std::string &typeText,
                                                                       const Context &ctx,
                                                                       std::vector<std::string> &templateArgsOut) {
  std::string normalizedType = semantics::normalizeBindingTypeName(typeText);
  while (true) {
    std::string base;
    std::string argText;
    if (semantics::splitTemplateTypeName(normalizedType, base, argText) && !base.empty()) {
      const std::string normalizedBase = normalizeCollectionReceiverTypeName(base);
      if (normalizedBase == "Reference" || normalizedBase == "Pointer") {
        std::vector<std::string> args;
        if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
          return false;
        }
        normalizedType = semantics::normalizeBindingTypeName(args.front());
        continue;
      }
      if (isTemplateMonomorphSoaReceiverType(normalizedBase) &&
          !argText.empty()) {
        return semantics::splitTopLevelTemplateArgs(argText, templateArgsOut) && templateArgsOut.size() == 1;
      }
    }
    break;
  }
  std::string resolvedPath = normalizedType;
  if (!resolvedPath.empty() && resolvedPath.front() != '/') {
    resolvedPath.insert(resolvedPath.begin(), '/');
  }
  const std::string normalizedResolvedPath = semantics::normalizeBindingTypeName(resolvedPath);
  if (!semantics::isExperimentalSoaVectorSpecializedTypePath(normalizedResolvedPath)) {
    return false;
  }
  for (const auto &[cacheKey, specializedPath] : ctx.specializationCache) {
    if (semantics::normalizeBindingTypeName(specializedPath) != semantics::normalizeBindingTypeName(resolvedPath)) {
      continue;
    }
    std::string base;
    std::string argText;
    if (!semantics::splitTemplateTypeName(cacheKey, base, argText) || base.empty()) {
      continue;
    }
    if (!isTemplateMonomorphSoaReceiverType(
            normalizeCollectionReceiverTypeName(base))) {
      continue;
    }
    if (!semantics::splitTopLevelTemplateArgs(argText, templateArgsOut) ||
        templateArgsOut.size() != 1) {
      return false;
    }
    for (std::string &arg : templateArgsOut) {
      arg = stripMangledTemplateArgKindPrefix(std::move(arg));
    }
    return true;
  }
  auto defIt = ctx.sourceDefs.find(resolvedPath);
  if (defIt == ctx.sourceDefs.end()) {
    return false;
  }
  for (const auto &fieldExpr : defIt->second.statements) {
    if (!fieldExpr.isBinding || fieldExpr.name() != "storage") {
      continue;
    }
    semantics::BindingInfo fieldBinding;
    if (!extractExplicitBindingType(fieldExpr, fieldBinding)) {
      continue;
    }
    std::string normalizedFieldType = semantics::normalizeBindingTypeName(fieldBinding.typeName);
    if (!normalizedFieldType.empty() && normalizedFieldType.front() == '/') {
      normalizedFieldType.erase(normalizedFieldType.begin());
    }
    if (fieldBinding.typeTemplateArg.empty() ||
        (normalizedFieldType != "SoaColumn" &&
         normalizedFieldType != collection_paths::memberPathBare(collection_paths::kInternalSoaStorageFolder, collection_paths::kSoaColumnTypeName))) {
      continue;
    }
    return semantics::splitTopLevelTemplateArgs(fieldBinding.typeTemplateArg, templateArgsOut) &&
           templateArgsOut.size() == 1;
  }
  return false;
}

bool resolvesExperimentalKeyValueReceiver(const Expr *receiverExpr,
                                          const std::vector<semantics::ParameterInfo> &params,
                                          const LocalTypeMap &locals,
                                          bool allowMathBare,
                                          const SubstMap &mapping,
                                          const std::unordered_set<std::string> &allowedParams,
                                          const std::string &namespacePrefix,
                                          Context &ctx) {
  if (receiverExpr == nullptr) {
    return false;
  }
  if (isRootMapConstructorReceiverExpr(receiverExpr)) {
    return false;
  }
  std::vector<std::string> constructorTemplateArgs;
  if (inferPublishedMapConstructorReceiverTemplateArgs(receiverExpr,
                                                      params,
                                                      locals,
                                                      allowMathBare,
                                                      namespacePrefix,
                                                      ctx,
                                                      constructorTemplateArgs)) {
    return true;
  }
  semantics::BindingInfo receiverInfo;
  if (inferBindingTypeForMonomorph(*receiverExpr, params, locals, allowMathBare, ctx, receiverInfo) &&
      resolvesExperimentalKeyValueTypeText(experimentalCollectionValueBindingTypeText(receiverInfo),
                                           mapping,
                                           allowedParams,
                                           namespacePrefix,
                                           ctx)) {
    return true;
  }
  const std::string inferredReceiverType =
      inferExprTypeTextForTemplatedVectorFallback(*receiverExpr, locals, namespacePrefix, ctx, allowMathBare);
  return resolvesExperimentalKeyValueTypeText(inferredReceiverType, mapping, allowedParams, namespacePrefix, ctx);
}

bool resolvesExperimentalKeyValueBorrowedReceiver(const Expr *receiverExpr,
                                                  const std::vector<semantics::ParameterInfo> &params,
                                                  const LocalTypeMap &locals,
                                                  bool allowMathBare,
                                                  const SubstMap &mapping,
                                                  const std::unordered_set<std::string> &allowedParams,
                                                  const std::string &namespacePrefix,
                                                  Context &ctx) {
  if (receiverExpr == nullptr) {
    return false;
  }
  if (isRootMapConstructorReceiverExpr(receiverExpr)) {
    return false;
  }
  semantics::BindingInfo receiverInfo;
  if (inferBindingTypeForMonomorph(*receiverExpr, params, locals, allowMathBare, ctx, receiverInfo) &&
      resolvesExperimentalKeyValueTypeText(experimentalCollectionBorrowedBindingTypeText(receiverInfo),
                                           mapping,
                                           allowedParams,
                                           namespacePrefix,
                                           ctx)) {
    return true;
  }
  std::string inferredReceiverType =
      inferExprTypeTextForTemplatedVectorFallback(*receiverExpr, locals, namespacePrefix, ctx, allowMathBare);
  std::string base;
  std::string argText;
  if (!semantics::splitTemplateTypeName(inferredReceiverType, base, argText)) {
    return false;
  }
  base = semantics::normalizeBindingTypeName(base);
  if (base != "Reference" && base != "Pointer") {
    return false;
  }
  std::vector<std::string> args;
  if (!semantics::splitTopLevelTemplateArgs(argText, args) || args.size() != 1) {
    return false;
  }
  return resolvesExperimentalKeyValueTypeText(args.front(), mapping, allowedParams, namespacePrefix, ctx);
}

bool resolvesCollectionVectorValueReceiver(const Expr *receiverExpr,
                                             const std::vector<semantics::ParameterInfo> &params,
                                             const LocalTypeMap &locals,
                                             bool allowMathBare,
                                             const std::string &namespacePrefix,
                                             Context &ctx) {
  if (receiverExpr == nullptr) {
    return false;
  }
  if (receiverExpr->kind() == Expr::Kind::Name) {
    if (auto localIt = locals.find(receiverExpr->name()); localIt != locals.end()) {
      if (resolvesCollectionVectorValueTypeText(bindingTypeToString(localIt->second))) {
        return true;
      }
    }
    for (const auto &param : params) {
      if (param.name == receiverExpr->name() &&
          resolvesCollectionVectorValueTypeText(bindingTypeToString(param.binding))) {
        return true;
      }
    }
  }
  semantics::BindingInfo receiverInfo;
  if (inferBindingTypeForMonomorph(*receiverExpr, params, locals, allowMathBare, ctx, receiverInfo) &&
      resolvesCollectionVectorValueTypeText(experimentalCollectionValueBindingTypeText(receiverInfo))) {
    return true;
  }
  const std::string inferredReceiverType =
      inferExprTypeTextForTemplatedVectorFallback(*receiverExpr, locals, namespacePrefix, ctx, allowMathBare);
  return resolvesCollectionVectorValueTypeText(inferredReceiverType);
}

const StdlibSurfaceMetadata *templateMonomorphKeyValueHelperSurfaceMetadata() {
  return keyValueHelperSurfaceMetadataLocal();
}

bool resolveTemplateMonomorphKeyValueHelperName(
    std::string path,
    std::string &helperNameOut) {
  helperNameOut.clear();
  const StdlibSurfaceMetadata *metadata =
      templateMonomorphKeyValueHelperSurfaceMetadata();
  if (metadata == nullptr || path.empty()) {
    return false;
  }
  if (path.find('/') != std::string::npos && path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  if (path.find('/') != std::string::npos) {
    const StdlibSurfaceMetadata *pathMetadata =
        primec::findStdlibSurfaceMetadataByResolvedPath(path);
    if (pathMetadata == nullptr || pathMetadata->id != metadata->id) {
      return false;
    }
  }
  const std::string_view helperName =
      primec::resolveStdlibSurfaceMemberName(*metadata, path);
  if (helperName.empty()) {
    return false;
  }
  helperNameOut.assign(helperName);
  return true;
}

bool isTemplateMonomorphMapImportAliasHelperPath(std::string_view path) {
  const StdlibSurfaceMetadata *metadata =
      templateMonomorphKeyValueHelperSurfaceMetadata();
  if (metadata == nullptr || path.empty() || path.front() != '/') {
    return false;
  }
  for (const std::string_view spelling : metadata->importAliasSpellings) {
    if (spelling.empty() || spelling == metadata->canonicalPath) {
      continue;
    }
    std::string rootedSpelling(spelling);
    if (rootedSpelling.front() != '/') {
      rootedSpelling.insert(rootedSpelling.begin(), '/');
    }
    rootedSpelling.push_back('/');
    if (path.rfind(rootedSpelling, 0) == 0) {
      return true;
    }
  }
  return false;
}

std::string templateMonomorphCanonicalKeyValueHelperPath(std::string_view spelling) {
  std::string helperName;
  if (!resolveTemplateMonomorphKeyValueHelperName(std::string(spelling),
                                                  helperName)) {
    return {};
  }
  const StdlibSurfaceMetadata *metadata =
      templateMonomorphKeyValueHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return {};
  }
  return std::string(metadata->canonicalPath) + "/" + helperName;
}

bool resolveTemplateMonomorphCanonicalKeyValueHelperName(
    std::string path,
    std::string &helperNameOut) {
  helperNameOut.clear();
  const StdlibSurfaceMetadata *metadata =
      templateMonomorphKeyValueHelperSurfaceMetadata();
  if (metadata == nullptr || path.empty()) {
    return false;
  }
  if (path.front() != '/') {
    path.insert(path.begin(), '/');
  }
  const std::string canonicalPrefix =
      std::string(metadata->canonicalPath) + "/";
  if (path.rfind(canonicalPrefix, 0) != 0) {
    return false;
  }
  return resolveTemplateMonomorphKeyValueHelperName(std::move(path),
                                                    helperNameOut);
}

bool isTemplateMonomorphCanonicalKeyValueHelperPath(const std::string &path) {
  std::string helperName;
  return resolveTemplateMonomorphCanonicalKeyValueHelperName(path, helperName) &&
         helperName != "map" && helperName != "entry";
}

bool isTemplateMonomorphCanonicalKeyValueAccessPath(const std::string &path) {
  std::string helperName;
  return resolveTemplateMonomorphCanonicalKeyValueHelperName(path, helperName) &&
         (helperName == "at" || helperName == "at_unsafe");
}

bool isTemplateMonomorphCanonicalKeyValueCountPath(const std::string &path) {
  std::string helperName;
  return resolveTemplateMonomorphCanonicalKeyValueHelperName(path, helperName) &&
         helperName == "count";
}

std::string templateMonomorphPreferredKeyValueHelperSpellingForMember(
    std::string_view spelling,
    std::string_view preferredPrefix) {
  std::string helperName;
  if (!resolveTemplateMonomorphKeyValueHelperName(std::string(spelling),
                                                  helperName)) {
    return {};
  }
  const StdlibSurfaceMetadata *metadata =
      templateMonomorphKeyValueHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return {};
  }
  auto findPreferred = [&](std::span<const std::string_view> spellings) {
    for (const std::string_view candidate : spellings) {
      std::string candidateHelperName;
      if (candidate.rfind(preferredPrefix, 0) == 0 &&
          resolveTemplateMonomorphKeyValueHelperName(std::string(candidate),
                                                     candidateHelperName) &&
          candidateHelperName == helperName) {
        return std::string(candidate);
      }
    }
    return std::string{};
  };
  if (std::string preferred = findPreferred(metadata->loweringSpellings);
      !preferred.empty()) {
    return preferred;
  }
  return findPreferred(metadata->compatibilitySpellings);
}

std::string canonicalKeyValueHelperUnknownTargetPath(const std::string &resolvedPath) {
  std::string helperName;
  if (!resolveTemplateMonomorphCanonicalKeyValueHelperName(resolvedPath,
                                                           helperName) ||
      helperName == "map" || helperName == "entry" ||
      helperName.ends_with("_ref")) {
    return {};
  }
  return templateMonomorphCanonicalKeyValueHelperPath(helperName);
}

bool resolveExperimentalKeyValueReceiverTemplateArgs(const Expr *receiverExpr,
                                                     const std::vector<semantics::ParameterInfo> &params,
                                                     const LocalTypeMap &locals,
                                                     bool allowMathBare,
                                                     const std::string &namespacePrefix,
                                                     Context &ctx,
                                                     std::vector<std::string> &templateArgsOut) {
  templateArgsOut.clear();
  if (receiverExpr == nullptr) {
    return false;
  }
  if (isRootMapConstructorReceiverExpr(receiverExpr)) {
    return false;
  }
  if (inferPublishedMapConstructorReceiverTemplateArgs(receiverExpr,
                                                      params,
                                                      locals,
                                                      allowMathBare,
                                                      namespacePrefix,
                                                      ctx,
                                                      templateArgsOut)) {
    return true;
  }
  semantics::BindingInfo receiverInfo;
  if (inferBindingTypeForMonomorph(*receiverExpr, params, locals, allowMathBare, ctx, receiverInfo) &&
      semantics::normalizeBindingTypeName(receiverInfo.typeName) != "Reference" &&
      semantics::normalizeBindingTypeName(receiverInfo.typeName) != "Pointer") {
    std::string keyType;
    std::string valueType;
    if (semantics::extractKeyValueCollectionTypesFromTypeText(bindingTypeToString(receiverInfo), keyType, valueType)) {
      templateArgsOut = {keyType, valueType};
      return true;
    }
    if (extractExperimentalKeyValueReceiverTemplateArgsFromTypeText(bindingTypeToString(receiverInfo),
                                                                    ctx,
                                                                    templateArgsOut)) {
      return true;
    }
  }
  // A borrowed `Reference<map<K, V>>` receiver: the `_ref` helpers
  // take the key/value types from the pointee.
  if (semantics::normalizeBindingTypeName(receiverInfo.typeName) == "Reference" ||
      semantics::normalizeBindingTypeName(receiverInfo.typeName) == "Pointer") {
    std::string keyType;
    std::string valueType;
    if (semantics::extractKeyValueCollectionTypesFromTypeText(receiverInfo.typeTemplateArg, keyType, valueType)) {
      templateArgsOut = {keyType, valueType};
      return true;
    }
  }
  return extractExperimentalKeyValueReceiverTemplateArgsFromTypeText(
      inferExprTypeTextForTemplatedVectorFallback(*receiverExpr, locals, namespacePrefix, ctx, allowMathBare),
      ctx,
      templateArgsOut);
}

std::string experimentalKeyValueHelperPathForCanonicalHelper(const std::string &path) {
  if (isTemplateMonomorphMapImportAliasHelperPath(path)) {
    return {};
  }
  return templateMonomorphPreferredKeyValueHelperSpellingForMember(
      path, experimentalCollectionConstructorRootLocal("map"));
}

std::string experimentalVectorHelperPathForCanonicalHelper(const std::string &path) {
  std::string helperName;
  if (!semantics::resolveCanonicalVectorHelperNameFromResolvedPath(path, helperName)) {
    return {};
  }
  const StdlibSurfaceMetadata *metadata = semantics::vectorHelperSurfaceMetadata();
  if (metadata == nullptr) {
    return {};
  }
  return semantics::preferredPublishedCollectionLoweringPath(
      helperName, metadata->id, semantics::legacyExperimentalVectorCompatibilityPrefix());
}

std::string experimentalSoaVectorHelperPathForCanonicalHelper(const std::string &path) {
  auto canonicalizeSoaHelperPath = [](std::string canonicalPath) {
    const size_t specializationSuffix = canonicalPath.find("__");
    if (specializationSuffix != std::string::npos) {
      canonicalPath.erase(specializationSuffix);
    }
    return canonicalPath;
  };
  const std::string canonicalSoaCountPath = canonicalizeSoaHelperPath(path);
  const std::string canonicalSoaGetPath =
      canonicalizeSoaHelperPath(semantics::canonicalizeLegacySoaGetHelperPath(path));
  const std::string canonicalSoaRefPath =
      canonicalizeSoaHelperPath(semantics::canonicalizeLegacySoaRefHelperPath(path));
  if (semantics::isLegacyOrCanonicalSoaHelperPath(canonicalSoaCountPath, collection_helpers::kCountRef) ||
      semantics::isLegacyOrCanonicalSoaHelperPath(canonicalSoaGetPath, collection_helpers::kGetRef) ||
      semantics::isLegacyOrCanonicalSoaHelperPath(canonicalSoaRefPath, collection_helpers::kRefRef)) {
    return {};
  }
  auto resolvesToBorrowedSoaHelper = [](const std::string &candidatePath) {
    const std::string canonicalHelperPath = primec::stdlibSurfaceCanonicalHelperPath(
        primec::StdlibSurfaceId::CollectionsColumnarHelpers,
        candidatePath);
    return canonicalHelperPath == semantics::compatibilitySoaHelperTargetPath(collection_helpers::kCountRef) ||
           canonicalHelperPath == semantics::compatibilitySoaHelperTargetPath(collection_helpers::kGetRef) ||
           canonicalHelperPath == semantics::compatibilitySoaHelperTargetPath(collection_helpers::kRefRef);
  };
  if (resolvesToBorrowedSoaHelper(canonicalSoaCountPath) ||
      resolvesToBorrowedSoaHelper(canonicalSoaGetPath) ||
      resolvesToBorrowedSoaHelper(canonicalSoaRefPath)) {
    return {};
  }
  auto preferredExperimentalSoaHelper = [](const std::string &candidatePath) {
    return primec::stdlibSurfacePreferredSpellingForMember(
        primec::StdlibSurfaceId::CollectionsColumnarHelpers,
        candidatePath,
        templateMonomorphExperimentalSoaHelperPrefix());
  };
  if (std::string preferredPath = preferredExperimentalSoaHelper(canonicalSoaCountPath);
      !preferredPath.empty()) {
    return preferredPath;
  }
  if (std::string preferredPath = preferredExperimentalSoaHelper(canonicalSoaGetPath);
      !preferredPath.empty()) {
    return preferredPath;
  }
  if (std::string preferredPath = preferredExperimentalSoaHelper(canonicalSoaRefPath);
      !preferredPath.empty()) {
    return preferredPath;
  }
  return {};
}

bool isCollectionVectorPublicHelperPath(const std::string &path) {
  if (path.rfind(semantics::legacyExperimentalVectorCompatibilityPrefix(), 0) != 0) {
    return false;
  }
  std::string helperName;
  return semantics::resolveVectorCompatibilityHelperNameFromResolvedPath(path, helperName);
}

bool isExperimentalSoaVectorPublicHelperPath(const std::string &path) {
  return semantics::isExperimentalSoaVectorHelperFamilyPath(path);
}

bool hasVisibleStdCollectionsImportForPath(const Context &ctx, const std::string &path) {
  if (path.rfind("/std/collections/", 0) != 0) {
    return true;
  }
  if (usesStdlibScopedImportAliases("", ctx)) {
    return true;
  }
  if (path.rfind(semantics::legacyExperimentalVectorCompatibilityPrefix(), 0) == 0) {
    return false;
  }
  const auto &importPaths = ctx.program.sourceImports.empty() ? ctx.program.imports : ctx.program.sourceImports;
  if (path.rfind(collection_paths::modulePrefix(collection_paths::kVectorFolder), 0) == 0) {
    for (const auto &importPath : importPaths) {
      if (importPath == collection_paths::moduleRoot(collection_paths::kVectorFolder) ||
          importPath ==
              collection_paths::modulePrefix(collection_paths::kVectorFolder) + "*" ||
          importPath == path) {
        return true;
      }
    }
    return false;
  }
  for (const auto &importPath : importPaths) {
    if (importPathCoversTarget(importPath, path)) {
      return true;
    }
  }
  return false;
}

std::string experimentalKeyValueHelperPathForWrapperHelper(
    const std::string &path) {
  if (isTemplateMonomorphMapImportAliasHelperPath(path)) {
    return {};
  }
  return templateMonomorphPreferredKeyValueHelperSpellingForMember(
      path, experimentalCollectionConstructorRootLocal("map"));
}

bool resolveCollectionVectorValueReceiverTemplateArgs(const Expr *receiverExpr,
                                                        const std::vector<semantics::ParameterInfo> &params,
                                                        const LocalTypeMap &locals,
                                                        bool allowMathBare,
                                                        const std::string &namespacePrefix,
                                                        Context &ctx,
                                                        std::vector<std::string> &templateArgsOut) {
  templateArgsOut.clear();
  if (receiverExpr == nullptr) {
    return false;
  }
  if (receiverExpr->kind() == Expr::Kind::Name) {
    if (auto localIt = locals.find(receiverExpr->name()); localIt != locals.end()) {
      if (extractCollectionVectorValueReceiverTemplateArgsFromTypeText(
              bindingTypeToString(localIt->second), ctx, templateArgsOut)) {
        return true;
      }
    }
    for (const auto &param : params) {
      if (param.name == receiverExpr->name() &&
          extractCollectionVectorValueReceiverTemplateArgsFromTypeText(
              bindingTypeToString(param.binding), ctx, templateArgsOut)) {
        return true;
      }
    }
  }
  semantics::BindingInfo receiverInfo;
  if (inferBindingTypeForMonomorph(*receiverExpr, params, locals, allowMathBare, ctx, receiverInfo) &&
      extractCollectionVectorValueReceiverTemplateArgsFromTypeText(
          experimentalCollectionValueBindingTypeText(receiverInfo), ctx, templateArgsOut)) {
    return true;
  }
  return extractCollectionVectorValueReceiverTemplateArgsFromTypeText(
      inferExprTypeTextForTemplatedVectorFallback(*receiverExpr, locals, namespacePrefix, ctx, allowMathBare),
      ctx,
      templateArgsOut);
}

} // namespace primec
