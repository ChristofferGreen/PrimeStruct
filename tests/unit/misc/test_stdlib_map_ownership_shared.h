#pragma once

#include "third_party/doctest.h"

#include <algorithm>
#include <filesystem>
#include <initializer_list>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace {

inline std::filesystem::path repoRoot() {
  const auto cwd = std::filesystem::current_path();
  const auto marker = std::filesystem::path("stdlib") / "std" / "collections" / "map.prime";
  if (std::filesystem::exists(cwd / marker)) {
    return cwd;
  }
  if (std::filesystem::exists(cwd.parent_path() / marker)) {
    return cwd.parent_path();
  }
  return cwd;
}

inline std::string readText(const std::filesystem::path &path) {
  std::ifstream input(path);
  std::ostringstream buffer;
  buffer << input.rdbuf();
  return buffer.str();
}

inline std::filesystem::path collectionsFile(const std::string &name) {
  return repoRoot() / "stdlib" / "std" / "collections" / name;
}

inline std::string relativePathString(const std::filesystem::path &path) {
  return std::filesystem::relative(path, repoRoot()).generic_string();
}

inline bool isSourceFile(const std::filesystem::path &path) {
  const std::string extension = path.extension().string();
  return extension == ".cpp" || extension == ".h" || extension == ".hpp";
}

inline std::vector<std::filesystem::path> productionMapTraceFiles() {
  std::vector<std::filesystem::path> files;
  for (const auto &root : {repoRoot() / "compiler" / "ir" / "lowerer"}) {
    for (const auto &entry : std::filesystem::recursive_directory_iterator(root)) {
      if (entry.is_regular_file() && isSourceFile(entry.path())) {
        files.push_back(entry.path());
      }
    }
  }
  std::sort(files.begin(), files.end());
  return files;
}

inline bool isAllowedMapBackingFile(const std::string &relativePath) {
  static const std::vector<std::string> files = {
      "compiler/ir/lowerer/access/IrLowererAccessTargetResolution.cpp",
      "compiler/ir/lowerer/inline/IrLowererInlinePackedArgs.cpp",
      "compiler/ir/lowerer/inline/IrLowererInlineParamHelpers.cpp",
      "compiler/ir/lowerer/collections/IrLowererLowerEmitExprCollectionHelpers.cpp",
      "compiler/ir/lowerer/IrLowererLowerEmitExprTailDispatch.h",
      "compiler/ir/lowerer/inference/IrLowererLowerInferenceDispatchSetup.cpp",
      "compiler/ir/lowerer/inference/IrLowererSetupTypeDeclaredCollectionInference.cpp",
      "compiler/ir/lowerer/inference/IrLowererSetupTypeMethodTargetHelpers.cpp",
      "compiler/ir/lowerer/inference/IrLowererUninitializedStructInference.cpp",
  };
  return std::find(files.begin(), files.end(), relativePath) != files.end();
}

inline bool isAllowedExperimentalMapTrace(const std::string &relativePath,
                                   const std::string &line) {
  auto contains = [&](const std::string &needle) {
    return line.find(needle) != std::string::npos;
  };

  if (contains("std/collections/experimental_map/Map")) {
    return isAllowedMapBackingFile(relativePath);
  }
  if (contains("std/collections/experimental_map/Entry")) {
    return relativePath ==
           "compiler/ir/lowerer/collections/IrLowererLowerEmitExprCollectionHelpers.cpp";
  }
  if (relativePath ==
          "compiler/ir/lowerer/collections/IrLowererLowerEmitExprCollectionHelpers.cpp" &&
      contains("receiverDef->fullPath.rfind(\"/std/collections/experimental_map/\", 0) == 0")) {
    return true;
  }
  return false;
}

} // namespace

struct MapOwnershipSources {
  std::string mapSource;
  std::string registrySource;
  std::string publicationBuildersSource;
  std::string semanticsSource;
  std::string semanticBindingTypeHelpersSource;
  std::string validatorSource;
  std::string callResolutionSource;
  std::string callPathHelpersSource;
  std::string builtinPathHelpersSource;
  std::string methodTargetResolutionSource;
  std::string receiverPathsSource;
  std::string exprMethodResolutionSource;
  std::string privateExprValidationSource;
  std::string privateExprInferenceSource;
  std::string privateCoreSource;
  std::string exprCollectionDispatchSetupSource;
  std::string exprDispatchBootstrapSource;
  std::string exprCollectionPredicatesSource;
  std::string exprCollectionCountCapacitySource;
  std::string templateCoreSource;
  std::string templateReceiverSource;
  std::string templateExpressionRewriteSource;
  std::string templateFallbackTypeInferenceSource;
  std::string templateReturnSetupSource;
  std::string templateReturnOrchestrationSource;
  std::string templateDefinitionRewriteSource;
  std::string templateTypeResolutionSource;
  std::string templateCollectionCompatibilitySource;
  std::string templateBindingCallInferenceSource;
  std::string templateConstructorRewriteSource;
  std::string templateValueRewriteSource;
  std::string collectionSurfaceHelpersSource;
  std::string inferStructReturnSource;
  std::string inferStructReturnHelpersSource;
  std::string inferMethodResolutionSource;
  std::string inferMethodResolutionHelpersSource;
  std::string inferPreDispatchCallsSource;
  std::string exprPreDispatchDirectCallsSource;
  std::string exprVectorHelpersSource;
  std::string collectionHelperRewritesSource;
  std::string effectFreeCollectionsSource;
  std::string passesEffectFreeSource;
  std::string buildParametersSource;
  std::string buildCallResolutionSource;
  std::string buildReturnKindsSource;
  std::string buildInitializerInferenceSource;
  std::string buildInitializerInferenceCallsSource;
  std::string inferCollectionDispatchSource;
  std::string inferCollectionCallResolutionSource;
  std::string inferCollectionCompatibilitySource;
  std::string inferCollectionCompatibilityInternalSource;
  std::string inferCollectionDispatchSetupSource;
  std::string inferCollectionsSource;
  std::string inferCollectionReturnInferenceSource;
  std::string inferCollectionBufferAndMapResolversSource;
  std::string inferTargetResolutionSource;
  std::string inferDefinitionSource;
  std::string inferLateFallbackBuiltinsSource;
  std::string exprLateFallbackBuiltinsSource;
  std::string exprLateCallCompatibilitySource;
  std::string lateMapAccessBuiltinsSource;
  std::string exprLateUnknownTargetFallbacksSource;
  std::string passesDiagnosticsSource;
  std::string exprTrySource;
  std::string pointerLikeSource;
  std::string statementPrintabilitySource;
  std::string statementBodyArgumentsSource;
  std::string exprBodyArgumentsSource;
  std::string scalarPointerMemorySource;
  std::string statementSource;
  std::string statementContainerHelpersSource;
  std::string buildDirectCallBindingSource;
  std::string argumentValidationSource;
  std::string collectionLiteralValidationSource;
  std::string resolvedCallArgumentsSource;
  std::string argumentValidationCollectionsSource;
  std::string namedArgumentBuiltinsSource;
  std::string collectionAccessValidationSource;
  std::string collectionAccessSource;
  std::string exprSource;
  std::string builtinContextSetupSource;
  std::string collectionAccessSetupSource;
  std::string lateCollectionAccessFallbacksSource;
  std::string collectionDispatchSetupSource;
  std::string mapSoaBuiltinsSource;
  std::string lateMapSoaBuiltinsSource;
  std::string countCapacityMapBuiltinSource;
  std::string statementLowererSource;
  std::string operatorCollectionMutationSource;
  std::string lowererCallHelpersSource;
  std::string textFilterPipelinePassSource;
  std::string lowerStatementsExprSource;
  std::string lowerStatementsBindingsSource;
  std::string inlineNativeSource;
  std::string nativeTailSource;
  std::string tailDispatchSource;
  std::string lowerEmitExprCollectionSource;
  std::string builtinNameHelpersSource;
  std::string lowererHelpersSource;
  std::string inlinePackedArgsSource;
  std::string inlineParamHelpersSource;
  std::string packedResultSource;
  std::string uninitializedStructInferenceSource;
  std::string structSlotLayoutSource;
  std::string lowererStructTypeHelpersSource;
  std::string declaredCollectionInferenceSource;
  std::string bindingTypeHelpersSource;
  std::string inferenceDispatchSetupSource;
  std::string inferenceBaseKindSource;
  std::string setupTypeMethodTargetSource;
  std::string setupTypeMethodCallSource;
  std::string setupTypeReceiverTargetSource;
  std::string setupTypeReturnKindSource;
  std::string lowererStructReturnPathSource;
  std::string setupTypeCollectionSource;
  std::string countAccessSource;
  std::string resultMetadataSource;
  std::string semanticsResultHelpersSource;
  std::string statementReturnsSource;
  std::string inlineCallContextSource;
  std::string accessTargetResolutionSource;
};

inline MapOwnershipSources loadMapOwnershipSources() {
  MapOwnershipSources result;
  const std::string mapSource = readText(collectionsFile("map.prime"));
  const std::string registrySource =
      readText(repoRoot() / "compiler" / "support" / "src" / "StdlibSurfaceRegistry.cpp");
  // These sources were split into several units (TODO-5384); read them together.
  const auto readSemanticsUnits = [](std::initializer_list<const char *> names) {
    std::string text;
    for (const char *name : names) {
      text += readText(repoRoot() / "compiler" / "sema" / "src" / name);
    }
    return text;
  };
  const std::string publicationBuildersSource =
      readSemanticsUnits({"product/SemanticPublicationBuilders.cpp",
                          "product/SemanticPublicationBuildersInternal.h",
                          "product/SemanticPublicationBuildersSupport.cpp",
                          "product/SemanticPublicationBuildersRouting.cpp",
                          "product/SemanticPublicationBuildersRequirements.cpp",
                          "product/SemanticPublicationBuildersFacts.cpp"});
  const std::string semanticsSource = readSemanticsUnits(
      {"pipeline/SemanticsValidate.cpp", "rewrites/SemanticsValidateKeyValueRewrites.cpp"});
  const std::string semanticBindingTypeHelpersSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "helpers" / "SemanticsBindingTypeHelpers.cpp");
  const std::string validatorSource =
      readSemanticsUnits({"validator/SemanticsValidator.cpp",
                          "definitions/SemanticsValidatorDefinitionPathIndex.cpp",
                          "typecheck/NameResolver.cpp",
                          "typecheck/TypeChecker.cpp",
                          "typecheck/TypeCheckerInference.cpp"});
  const std::string callResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprCallResolution.cpp");
  const std::string callPathHelpersSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                     "helpers" / "SemanticsCallPathHelpers.cpp");
  const std::string builtinPathHelpersSource =
      readSemanticsUnits({"helpers/SemanticsBuiltinPathHelpers.cpp",
                          "helpers/SemanticsBuiltinPathHelpersShared.h",
                          "helpers/SemanticsBuiltinPathHelpersRewrites.cpp",
                          "helpers/SemanticsBuiltinPathHelpersSoa.cpp"});
  // TODO-4724/TODO-5294 (both closed) decomposed the old monolithic
  // resolveMethodTarget body out of this file into several focused seam
  // files. Concatenate those seams here too so this source-stability check
  // still sees the real, current implementation text instead of only the
  // (now much smaller) file the helpers used to all live in.
  const std::string methodTargetResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprMethodTargetResolution.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprMethodTargetResolutionGenericFallback.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprMethodTargetResolutionResolve.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetKeyValueResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetResolutionDetail.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetResolutionDetail.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetStringResolver.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetArgsPackResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetStructSumResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "method_targets" /
               "SemanticsValidatorMethodTargetVectorResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionDispatchSetup.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprMethodResolution.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollections.cpp");
  const std::string receiverPathsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprReceiverPaths.cpp");
  const std::string exprMethodResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprMethodResolution.cpp");
  const std::string privateExprValidationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "typecheck" /
               "TypeCheckerExprContexts.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "typecheck" / "TypeCheckerExprs.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "typecheck" / "NameResolver.h");
  const std::string privateExprInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "typecheck" / "TypeCheckerInference.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "typecheck" / "NameResolver.h");
  const std::string privateCoreSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "validator" /
               "SemanticsValidationTypes.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "validator" / "SemanticDiagnostics.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "typecheck" / "TypeChecker.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "validator" / "SemanticsValidator.h");
  const std::string exprCollectionDispatchSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionDispatchSetup.cpp");
  const std::string exprDispatchBootstrapSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprDispatchBootstrap.cpp");
  const std::string exprCollectionPredicatesSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionPredicates.cpp");
  const std::string exprCollectionCountCapacitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionCountCapacity.cpp");
  const std::string templateCoreSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphCoreUtilities.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphCoreUtilities.cpp");
  const std::string templateReceiverSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionReceiverResolution.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionReceiverResolution.cpp");
  const std::string templateExpressionRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "rewrites" /
               "TemplateMonomorphExpressionRewrite.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "rewrites" /
               "TemplateMonomorphExpressionRewrite.cpp");
  const std::string templateFallbackTypeInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphFallbackTypeInference.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphFallbackTypeInference.cpp");
  const std::string templateReturnSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionReturnSetup.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionReturnSetup.cpp");
  const std::string templateReturnOrchestrationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphDefinitionReturnOrchestration.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphDefinitionReturnOrchestration.cpp");
  const std::string templateDefinitionRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphDefinitionExperimentalCollectionRewrites.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphDefinitionExperimentalCollectionRewrites.cpp");
  const std::string templateTypeResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphTypeResolution.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphTypeResolution.cpp");
  const std::string templateCollectionCompatibilitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphCollectionCompatibilityPaths.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphCollectionCompatibilityPaths.cpp");
  const std::string templateBindingCallInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphBindingCallInference.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" /
               "TemplateMonomorphBindingCallInference.cpp");
  const std::string templateConstructorRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionConstructorRewrites.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionConstructorRewrites.cpp");
  const std::string templateValueRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionValueRewrites.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "monomorph" / "collections" /
               "TemplateMonomorphExperimentalCollectionValueRewrites.cpp");
  const std::filesystem::path oldMapConstructorHelpersPath =
      repoRoot() / "compiler" / "sema" / "src" / "MapConstructorHelpers.h";
  const std::filesystem::path collectionSurfaceHelpersPath =
      repoRoot() / "compiler" / "sema" / "src" / "helpers" / "StdlibCollectionSurfaceHelpers.h";
  CHECK_FALSE(std::filesystem::exists(oldMapConstructorHelpersPath));
  REQUIRE(std::filesystem::exists(collectionSurfaceHelpersPath));
  const std::string collectionSurfaceHelpersSource =
      readText(collectionSurfaceHelpersPath);
  const std::string inferStructReturnSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferStructReturn.cpp");
  const std::string inferStructReturnHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferStructReturnHelpers.cpp");
  const std::string inferMethodResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferMethodResolution.cpp");
  const std::string inferMethodResolutionHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferMethodResolutionHelpers.cpp");
  const std::string inferPreDispatchCallsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferPreDispatchCalls.cpp");
  const std::string exprPreDispatchDirectCallsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprPreDispatchDirectCalls.cpp");
  const std::string exprVectorHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprVectorHelpers.cpp");
  const std::string collectionHelperRewritesSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "validator" /
               "SemanticsValidatorCollectionHelperRewrites.cpp");
  const std::string effectFreeCollectionsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "effects" /
               "SemanticsValidatorEffectFreeCollections.cpp");
  const std::string passesEffectFreeSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "pipeline" /
               "SemanticsValidatorPassesEffectFree.cpp");
  const std::string buildParametersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "definitions" /
               "SemanticsValidatorBuildParameters.cpp");
  const std::string buildCallResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "definitions" /
               "SemanticsValidatorBuildCallResolution.cpp");
  const std::string buildReturnKindsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "definitions" /
               "SemanticsValidatorBuildReturnKinds.cpp");
  const std::string buildInitializerInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "definitions" /
               "SemanticsValidatorBuildInitializerInference.cpp");
  const std::string buildInitializerInferenceCallsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "definitions" /
               "SemanticsValidatorBuildInitializerInferenceCalls.cpp");
  const std::string inferCollectionDispatchSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionDispatch.cpp");
  const std::string inferCollectionCallResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionCallResolution.cpp");
  const std::string inferCollectionCompatibilitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionCompatibility.cpp");
  const std::string inferCollectionCompatibilityInternalSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionCompatibilityInternal.h");
  const std::string inferCollectionDispatchSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionDispatchSetup.cpp");
  const std::string inferCollectionsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollections.cpp");
  const std::string inferCollectionReturnInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionReturnInference.cpp");
  const std::string inferCollectionBufferAndMapResolversSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" / "collections" /
               "SemanticsValidatorInferCollectionBufferAndMapResolvers.cpp");
  const std::string inferTargetResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferTargetResolution.cpp");
  const std::string inferDefinitionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferDefinition.cpp");
  const std::string inferLateFallbackBuiltinsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "inference" /
               "SemanticsValidatorInferLateFallbackBuiltins.cpp");
  const std::string exprLateFallbackBuiltinsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" /
               "SemanticsValidatorExprLateFallbackBuiltins.cpp");
  const std::string exprLateCallCompatibilitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" /
               "SemanticsValidatorExprLateCallCompatibility.cpp");
  const std::string lateMapAccessBuiltinsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprLateMapAccessBuiltins.cpp");
  const std::string exprLateUnknownTargetFallbacksSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" /
               "SemanticsValidatorExprLateUnknownTargetFallbacks.cpp");
  const std::string passesDiagnosticsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "pipeline" /
               "SemanticsValidatorPassesDiagnostics.cpp");
  const std::string exprTrySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "SemanticsValidatorExprTry.cpp");
  const std::string pointerLikeSource = readText(repoRoot() / "compiler" / "sema" / "src" / "expr" /
                                                 "SemanticsValidatorExprPointerLike.cpp");
  const std::string statementPrintabilitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "statements" /
               "SemanticsValidatorStatementPrintability.cpp");
  const std::string statementBodyArgumentsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "statements" /
               "SemanticsValidatorStatementBodyArguments.cpp");
  const std::string exprBodyArgumentsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" /
               "SemanticsValidatorExprBodyArguments.cpp");
  const std::string scalarPointerMemorySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" /
               "SemanticsValidatorExprScalarPointerMemory.cpp");
  const std::string statementSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                               "statements" / "SemanticsValidatorStatement.cpp");
  const std::string statementContainerHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "statements" /
               "SemanticsValidatorStatementContainerHelpers.cpp");
  const std::string buildDirectCallBindingSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "definitions" /
               "SemanticsValidatorBuildDirectCallBinding.cpp");
  const std::string argumentValidationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprArgumentValidation.cpp");
  const std::string collectionLiteralValidationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionLiterals.cpp");
  const std::string resolvedCallArgumentsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprResolvedCallArguments.cpp");
  const std::string argumentValidationCollectionsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprArgumentValidationCollections.cpp");
  const std::string namedArgumentBuiltinsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprNamedArgumentBuiltins.cpp");
  const std::string collectionAccessValidationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionAccessValidation.cpp");
  const std::string collectionAccessSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionAccess.cpp");
  const std::string exprSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "SemanticsValidatorExpr.cpp");
  const std::string builtinContextSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "calls" /
               "SemanticsValidatorExprBuiltinContextSetup.cpp");
  const std::string collectionAccessSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionAccessSetup.cpp");
  const std::string lateCollectionAccessFallbacksSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprLateCollectionAccessFallbacks.cpp");
  const std::string collectionDispatchSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCollectionDispatchSetup.cpp");
  const std::string mapSoaBuiltinsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprMapSoaBuiltins.cpp");
  const std::string lateMapSoaBuiltinsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprLateMapSoaBuiltins.cpp");
  const std::string countCapacityMapBuiltinSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "expr" / "collections" /
               "SemanticsValidatorExprCountCapacityBuiltins.cpp");
  const std::string statementLowererSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "statements" /
               "IrLowererStatementCallEmission.cpp");
  const std::string operatorCollectionMutationSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "operators" /
               "IrLowererOperatorCollectionMutationHelpers.cpp");
  const std::string lowererCallHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "calls" / "IrLowererCallHelpers.cpp");
  const std::string textFilterPipelinePassSource = readText(
      repoRoot() / "compiler" / "syntax" / "src" / "text_filter" / "TextFilterCollections.cpp");
  const std::string lowerStatementsExprSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "pipeline" /
               "IrLowererLowerStatementsExprHelpers.cpp");
  const std::string lowerStatementsBindingsSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "bindings" / "IrLowererBindingStatement.cpp");
  const std::string inlineNativeSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inline" /
               "IrLowererInlineNativeCallDispatch.cpp");
  const std::string nativeTailSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                "emit" / "IrLowererNativeTailDispatch.cpp");
  const std::string tailDispatchSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "emit" /
               "IrLowererLowerEmitExprTailDispatch.h") +
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "emit" /
               "IrLowererLowerEmitExprTailDispatchHelpers.cpp");
  const std::string lowerEmitExprCollectionSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "collections" /
               "IrLowererLowerEmitExprCollectionHelpers.cpp");
  const std::string builtinNameHelpersSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                        "core" / "IrLowererBuiltinNameHelpers.cpp");
  const std::string lowererHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "core" / "IrLowererHelpers.cpp");
  const std::string inlinePackedArgsSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                      "inline" / "IrLowererInlinePackedArgs.cpp");
  const std::string inlineParamHelpersSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "inline" / "IrLowererInlineParamHelpers.cpp");
  const std::string packedResultSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                  "results" / "IrLowererPackedResultHelpers.cpp");
  const std::string uninitializedStructInferenceSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererUninitializedStructInference.cpp");
  const std::string structSlotLayoutSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "structs" /
               "IrLowererStructSlotLayoutHelpers.cpp");
  const std::string lowererStructTypeHelpersSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "structs" / "IrLowererStructTypeHelpers.cpp");
  const std::string declaredCollectionInferenceSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererSetupTypeDeclaredCollectionInference.cpp");
  const std::string bindingTypeHelpersSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "bindings" / "IrLowererBindingTypeHelpers.cpp");
  const std::string inferenceDispatchSetupSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererLowerInferenceDispatchSetup.cpp");
  const std::string inferenceBaseKindSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererLowerInferenceBaseKindHelpers.cpp");
  const std::string setupTypeMethodTargetSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererSetupTypeMethodTargetHelpers.cpp");
  const std::string setupTypeMethodCallSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererSetupTypeMethodCallResolution.cpp");
  const std::string setupTypeReceiverTargetSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererSetupTypeReceiverTargetHelpers.cpp");
  const std::string setupTypeReturnKindSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererSetupTypeReturnKindHelpers.cpp");
  const std::string lowererStructReturnPathSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "structs" /
               "IrLowererStructReturnPathHelpers.cpp");
  const std::string setupTypeCollectionSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inference" /
               "IrLowererSetupTypeCollectionHelpers.cpp");
  const std::string countAccessSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                 "access" / "IrLowererCountAccessHelpers.cpp");
  const std::string resultMetadataSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "results" /
               "IrLowererResultMetadataHelpers.cpp");
  const std::string semanticsResultHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "validator" /
               "SemanticsValidatorResultHelpers.cpp");
  const std::string statementReturnsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "statements" /
               "SemanticsValidatorStatementReturns.cpp");
  const std::string inlineCallContextSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "inline" /
               "IrLowererInlineCallContextHelpers.cpp");
  const std::string accessTargetResolutionSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "access" /
               "IrLowererAccessTargetResolution.cpp");

  REQUIRE(!mapSource.empty());
  CHECK_FALSE(std::filesystem::exists(collectionsFile("map2.prime")));
  CHECK_FALSE(std::filesystem::exists(collectionsFile("experimental_map.prime")));
  CHECK_FALSE(std::filesystem::exists(collectionsFile("internal_map.prime")));
  REQUIRE(!registrySource.empty());
  REQUIRE(!publicationBuildersSource.empty());
  REQUIRE(!semanticsSource.empty());
  REQUIRE(!validatorSource.empty());
  REQUIRE(!callResolutionSource.empty());
  REQUIRE(!callPathHelpersSource.empty());
  REQUIRE(!methodTargetResolutionSource.empty());
  REQUIRE(!receiverPathsSource.empty());
  REQUIRE(!privateCoreSource.empty());
  REQUIRE(!templateCoreSource.empty());
  REQUIRE(!templateReceiverSource.empty());
  REQUIRE(!templateExpressionRewriteSource.empty());
  REQUIRE(!templateValueRewriteSource.empty());
  REQUIRE(!templateFallbackTypeInferenceSource.empty());
  REQUIRE(!templateReturnSetupSource.empty());
  REQUIRE(!templateReturnOrchestrationSource.empty());
  REQUIRE(!templateDefinitionRewriteSource.empty());
  REQUIRE(!templateTypeResolutionSource.empty());
  REQUIRE(!templateBindingCallInferenceSource.empty());
  REQUIRE(!templateConstructorRewriteSource.empty());
  REQUIRE(!collectionSurfaceHelpersSource.empty());
  REQUIRE(!semanticBindingTypeHelpersSource.empty());
  REQUIRE(!inferStructReturnSource.empty());
  REQUIRE(!inferStructReturnHelpersSource.empty());
  REQUIRE(!inferMethodResolutionSource.empty());
  REQUIRE(!inferMethodResolutionHelpersSource.empty());
  REQUIRE(!inferPreDispatchCallsSource.empty());
  REQUIRE(!exprPreDispatchDirectCallsSource.empty());
  REQUIRE(!exprVectorHelpersSource.empty());
  REQUIRE(!exprDispatchBootstrapSource.empty());
  REQUIRE(!collectionHelperRewritesSource.empty());
  REQUIRE(!effectFreeCollectionsSource.empty());
  REQUIRE(!exprCollectionPredicatesSource.empty());
  REQUIRE(!passesEffectFreeSource.empty());
  REQUIRE(!buildParametersSource.empty());
  REQUIRE(!buildCallResolutionSource.empty());
  REQUIRE(!buildReturnKindsSource.empty());
  REQUIRE(!buildInitializerInferenceSource.empty());
  REQUIRE(!inferCollectionDispatchSource.empty());
  REQUIRE(!inferCollectionCallResolutionSource.empty());
  REQUIRE(!inferCollectionCompatibilitySource.empty());
  REQUIRE(!inferCollectionDispatchSetupSource.empty());
  REQUIRE(!inferCollectionReturnInferenceSource.empty());
  REQUIRE(!inferCollectionBufferAndMapResolversSource.empty());
  REQUIRE(!inferTargetResolutionSource.empty());
  REQUIRE(!inferDefinitionSource.empty());
  REQUIRE(!inferLateFallbackBuiltinsSource.empty());
  REQUIRE(!exprLateFallbackBuiltinsSource.empty());
  REQUIRE(!exprLateCallCompatibilitySource.empty());
  REQUIRE(lateMapAccessBuiltinsSource.empty());
  REQUIRE(!lateMapSoaBuiltinsSource.empty());
  REQUIRE(!exprLateUnknownTargetFallbacksSource.empty());
  REQUIRE(!passesDiagnosticsSource.empty());
  REQUIRE(!exprTrySource.empty());
  REQUIRE(!pointerLikeSource.empty());
  REQUIRE(!statementPrintabilitySource.empty());
  REQUIRE(!statementBodyArgumentsSource.empty());
  REQUIRE(!exprBodyArgumentsSource.empty());
  REQUIRE(!scalarPointerMemorySource.empty());
  REQUIRE(!statementSource.empty());
  REQUIRE(!statementContainerHelpersSource.empty());
  REQUIRE(!buildDirectCallBindingSource.empty());
  REQUIRE(!argumentValidationSource.empty());
  REQUIRE(!collectionLiteralValidationSource.empty());
  REQUIRE(!resolvedCallArgumentsSource.empty());
  REQUIRE(!argumentValidationCollectionsSource.empty());
  REQUIRE(!namedArgumentBuiltinsSource.empty());
  REQUIRE(!collectionAccessValidationSource.empty());
  REQUIRE(!collectionAccessSource.empty());
  REQUIRE(!countCapacityMapBuiltinSource.empty());
  REQUIRE(!statementLowererSource.empty());
  REQUIRE(!operatorCollectionMutationSource.empty());
  REQUIRE(!lowererCallHelpersSource.empty());
  REQUIRE(!textFilterPipelinePassSource.empty());
  REQUIRE(!lowerStatementsExprSource.empty());
  REQUIRE(!lowerStatementsBindingsSource.empty());
  REQUIRE(!inlineNativeSource.empty());
  REQUIRE(!nativeTailSource.empty());
  REQUIRE(!tailDispatchSource.empty());
  REQUIRE(!lowerEmitExprCollectionSource.empty());
  REQUIRE(!builtinNameHelpersSource.empty());
  REQUIRE(!lowererHelpersSource.empty());
  REQUIRE(!inlinePackedArgsSource.empty());
  REQUIRE(!inlineParamHelpersSource.empty());
  REQUIRE(!packedResultSource.empty());
  REQUIRE(!uninitializedStructInferenceSource.empty());
  REQUIRE(!structSlotLayoutSource.empty());
  REQUIRE(!lowererStructTypeHelpersSource.empty());
  REQUIRE(!declaredCollectionInferenceSource.empty());
  REQUIRE(!bindingTypeHelpersSource.empty());
  REQUIRE(!inferenceDispatchSetupSource.empty());
  REQUIRE(!inferenceBaseKindSource.empty());
  REQUIRE(!setupTypeMethodTargetSource.empty());
  REQUIRE(!setupTypeMethodCallSource.empty());
  REQUIRE(!setupTypeReceiverTargetSource.empty());
  REQUIRE(!setupTypeReturnKindSource.empty());
  REQUIRE(!lowererStructReturnPathSource.empty());
  REQUIRE(!setupTypeCollectionSource.empty());
  REQUIRE(!countAccessSource.empty());
  REQUIRE(!resultMetadataSource.empty());
  REQUIRE(!semanticsResultHelpersSource.empty());
  REQUIRE(!statementReturnsSource.empty());
  REQUIRE(!inlineCallContextSource.empty());
  REQUIRE(!accessTargetResolutionSource.empty());

  result.mapSource = mapSource;
  result.registrySource = registrySource;
  result.publicationBuildersSource = publicationBuildersSource;
  result.semanticsSource = semanticsSource;
  result.semanticBindingTypeHelpersSource = semanticBindingTypeHelpersSource;
  result.validatorSource = validatorSource;
  result.callResolutionSource = callResolutionSource;
  result.callPathHelpersSource = callPathHelpersSource;
  result.builtinPathHelpersSource = builtinPathHelpersSource;
  result.methodTargetResolutionSource = methodTargetResolutionSource;
  result.receiverPathsSource = receiverPathsSource;
  result.exprMethodResolutionSource = exprMethodResolutionSource;
  result.privateExprValidationSource = privateExprValidationSource;
  result.privateExprInferenceSource = privateExprInferenceSource;
  result.privateCoreSource = privateCoreSource;
  result.exprCollectionDispatchSetupSource = exprCollectionDispatchSetupSource;
  result.exprDispatchBootstrapSource = exprDispatchBootstrapSource;
  result.exprCollectionPredicatesSource = exprCollectionPredicatesSource;
  result.exprCollectionCountCapacitySource = exprCollectionCountCapacitySource;
  result.templateCoreSource = templateCoreSource;
  result.templateReceiverSource = templateReceiverSource;
  result.templateExpressionRewriteSource = templateExpressionRewriteSource;
  result.templateFallbackTypeInferenceSource = templateFallbackTypeInferenceSource;
  result.templateReturnSetupSource = templateReturnSetupSource;
  result.templateReturnOrchestrationSource = templateReturnOrchestrationSource;
  result.templateDefinitionRewriteSource = templateDefinitionRewriteSource;
  result.templateTypeResolutionSource = templateTypeResolutionSource;
  result.templateCollectionCompatibilitySource = templateCollectionCompatibilitySource;
  result.templateBindingCallInferenceSource = templateBindingCallInferenceSource;
  result.templateConstructorRewriteSource = templateConstructorRewriteSource;
  result.templateValueRewriteSource = templateValueRewriteSource;
  result.collectionSurfaceHelpersSource = collectionSurfaceHelpersSource;
  result.inferStructReturnSource = inferStructReturnSource;
  result.inferStructReturnHelpersSource = inferStructReturnHelpersSource;
  result.inferMethodResolutionSource = inferMethodResolutionSource;
  result.inferMethodResolutionHelpersSource = inferMethodResolutionHelpersSource;
  result.inferPreDispatchCallsSource = inferPreDispatchCallsSource;
  result.exprPreDispatchDirectCallsSource = exprPreDispatchDirectCallsSource;
  result.exprVectorHelpersSource = exprVectorHelpersSource;
  result.collectionHelperRewritesSource = collectionHelperRewritesSource;
  result.effectFreeCollectionsSource = effectFreeCollectionsSource;
  result.passesEffectFreeSource = passesEffectFreeSource;
  result.buildParametersSource = buildParametersSource;
  result.buildCallResolutionSource = buildCallResolutionSource;
  result.buildReturnKindsSource = buildReturnKindsSource;
  result.buildInitializerInferenceSource = buildInitializerInferenceSource;
  result.buildInitializerInferenceCallsSource = buildInitializerInferenceCallsSource;
  result.inferCollectionDispatchSource = inferCollectionDispatchSource;
  result.inferCollectionCallResolutionSource = inferCollectionCallResolutionSource;
  result.inferCollectionCompatibilitySource = inferCollectionCompatibilitySource;
  result.inferCollectionCompatibilityInternalSource = inferCollectionCompatibilityInternalSource;
  result.inferCollectionDispatchSetupSource = inferCollectionDispatchSetupSource;
  result.inferCollectionsSource = inferCollectionsSource;
  result.inferCollectionReturnInferenceSource = inferCollectionReturnInferenceSource;
  result.inferCollectionBufferAndMapResolversSource = inferCollectionBufferAndMapResolversSource;
  result.inferTargetResolutionSource = inferTargetResolutionSource;
  result.inferDefinitionSource = inferDefinitionSource;
  result.inferLateFallbackBuiltinsSource = inferLateFallbackBuiltinsSource;
  result.exprLateFallbackBuiltinsSource = exprLateFallbackBuiltinsSource;
  result.exprLateCallCompatibilitySource = exprLateCallCompatibilitySource;
  result.lateMapAccessBuiltinsSource = lateMapAccessBuiltinsSource;
  result.exprLateUnknownTargetFallbacksSource = exprLateUnknownTargetFallbacksSource;
  result.passesDiagnosticsSource = passesDiagnosticsSource;
  result.exprTrySource = exprTrySource;
  result.pointerLikeSource = pointerLikeSource;
  result.statementPrintabilitySource = statementPrintabilitySource;
  result.statementBodyArgumentsSource = statementBodyArgumentsSource;
  result.exprBodyArgumentsSource = exprBodyArgumentsSource;
  result.scalarPointerMemorySource = scalarPointerMemorySource;
  result.statementSource = statementSource;
  result.statementContainerHelpersSource = statementContainerHelpersSource;
  result.buildDirectCallBindingSource = buildDirectCallBindingSource;
  result.argumentValidationSource = argumentValidationSource;
  result.collectionLiteralValidationSource = collectionLiteralValidationSource;
  result.resolvedCallArgumentsSource = resolvedCallArgumentsSource;
  result.argumentValidationCollectionsSource = argumentValidationCollectionsSource;
  result.namedArgumentBuiltinsSource = namedArgumentBuiltinsSource;
  result.collectionAccessValidationSource = collectionAccessValidationSource;
  result.collectionAccessSource = collectionAccessSource;
  result.exprSource = exprSource;
  result.builtinContextSetupSource = builtinContextSetupSource;
  result.collectionAccessSetupSource = collectionAccessSetupSource;
  result.lateCollectionAccessFallbacksSource = lateCollectionAccessFallbacksSource;
  result.collectionDispatchSetupSource = collectionDispatchSetupSource;
  result.mapSoaBuiltinsSource = mapSoaBuiltinsSource;
  result.lateMapSoaBuiltinsSource = lateMapSoaBuiltinsSource;
  result.countCapacityMapBuiltinSource = countCapacityMapBuiltinSource;
  result.statementLowererSource = statementLowererSource;
  result.operatorCollectionMutationSource = operatorCollectionMutationSource;
  result.lowererCallHelpersSource = lowererCallHelpersSource;
  result.textFilterPipelinePassSource = textFilterPipelinePassSource;
  result.lowerStatementsExprSource = lowerStatementsExprSource;
  result.lowerStatementsBindingsSource = lowerStatementsBindingsSource;
  result.inlineNativeSource = inlineNativeSource;
  result.nativeTailSource = nativeTailSource;
  result.tailDispatchSource = tailDispatchSource;
  result.lowerEmitExprCollectionSource = lowerEmitExprCollectionSource;
  result.builtinNameHelpersSource = builtinNameHelpersSource;
  result.lowererHelpersSource = lowererHelpersSource;
  result.inlinePackedArgsSource = inlinePackedArgsSource;
  result.inlineParamHelpersSource = inlineParamHelpersSource;
  result.packedResultSource = packedResultSource;
  result.uninitializedStructInferenceSource = uninitializedStructInferenceSource;
  result.structSlotLayoutSource = structSlotLayoutSource;
  result.lowererStructTypeHelpersSource = lowererStructTypeHelpersSource;
  result.declaredCollectionInferenceSource = declaredCollectionInferenceSource;
  result.bindingTypeHelpersSource = bindingTypeHelpersSource;
  result.inferenceDispatchSetupSource = inferenceDispatchSetupSource;
  result.inferenceBaseKindSource = inferenceBaseKindSource;
  result.setupTypeMethodTargetSource = setupTypeMethodTargetSource;
  result.setupTypeMethodCallSource = setupTypeMethodCallSource;
  result.setupTypeReceiverTargetSource = setupTypeReceiverTargetSource;
  result.setupTypeReturnKindSource = setupTypeReturnKindSource;
  result.lowererStructReturnPathSource = lowererStructReturnPathSource;
  result.setupTypeCollectionSource = setupTypeCollectionSource;
  result.countAccessSource = countAccessSource;
  result.resultMetadataSource = resultMetadataSource;
  result.semanticsResultHelpersSource = semanticsResultHelpersSource;
  result.statementReturnsSource = statementReturnsSource;
  result.inlineCallContextSource = inlineCallContextSource;
  result.accessTargetResolutionSource = accessTargetResolutionSource;
  return result;
}
