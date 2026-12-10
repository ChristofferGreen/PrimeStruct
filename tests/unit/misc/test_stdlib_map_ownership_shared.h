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
      "compiler/ir/lowerer/IrLowererAccessTargetResolution.cpp",
      "compiler/ir/lowerer/IrLowererInlinePackedArgs.cpp",
      "compiler/ir/lowerer/IrLowererInlineParamHelpers.cpp",
      "compiler/ir/lowerer/IrLowererLowerEmitExprCollectionHelpers.cpp",
      "compiler/ir/lowerer/IrLowererLowerEmitExprTailDispatch.h",
      "compiler/ir/lowerer/IrLowererLowerInferenceDispatchSetup.cpp",
      "compiler/ir/lowerer/IrLowererSetupTypeDeclaredCollectionInference.cpp",
      "compiler/ir/lowerer/IrLowererSetupTypeMethodTargetHelpers.cpp",
      "compiler/ir/lowerer/IrLowererUninitializedStructInference.cpp",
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
    return relativePath == "compiler/ir/lowerer/IrLowererLowerEmitExprCollectionHelpers.cpp";
  }
  if (relativePath == "compiler/ir/lowerer/IrLowererLowerEmitExprCollectionHelpers.cpp" &&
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
  const std::string publicationBuildersSource = readSemanticsUnits(
      {"SemanticPublicationBuilders.cpp", "SemanticPublicationBuildersInternal.h",
       "SemanticPublicationBuildersSupport.cpp", "SemanticPublicationBuildersRouting.cpp",
       "SemanticPublicationBuildersRequirements.cpp", "SemanticPublicationBuildersFacts.cpp"});
  const std::string semanticsSource =
      readSemanticsUnits({"SemanticsValidate.cpp", "SemanticsValidateKeyValueRewrites.cpp"});
  const std::string semanticBindingTypeHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsBindingTypeHelpers.cpp");
  const std::string validatorSource =
      readSemanticsUnits({"SemanticsValidator.cpp",
                          "SemanticsValidatorDefinitionPathIndex.cpp",
                          "NameResolver.cpp",
                          "TypeChecker.cpp",
                          "TypeCheckerInference.cpp"});
  const std::string callResolutionSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                    "SemanticsValidatorExprCallResolution.cpp");
  const std::string callPathHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsCallPathHelpers.cpp");
  const std::string builtinPathHelpersSource = readSemanticsUnits(
      {"SemanticsBuiltinPathHelpers.cpp", "SemanticsBuiltinPathHelpersShared.h",
       "SemanticsBuiltinPathHelpersRewrites.cpp", "SemanticsBuiltinPathHelpersSoa.cpp"});
  // TODO-4724/TODO-5294 (both closed) decomposed the old monolithic
  // resolveMethodTarget body out of this file into several focused seam
  // files. Concatenate those seams here too so this source-stability check
  // still sees the real, current implementation text instead of only the
  // (now much smaller) file the helpers used to all live in.
  const std::string methodTargetResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprMethodTargetResolution.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprMethodTargetResolutionGenericFallback.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprMethodTargetResolutionResolve.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetKeyValueResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetResolutionDetail.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetResolutionDetail.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetStringResolver.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetArgsPackResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetStructSumResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorMethodTargetVectorResolvers.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprCollectionDispatchSetup.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprMethodResolution.cpp") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferCollections.cpp");
  const std::string receiverPathsSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                   "SemanticsValidatorExprReceiverPaths.cpp");
  const std::string exprMethodResolutionSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprMethodResolution.cpp");
  const std::string privateExprValidationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "TypeCheckerExprContexts.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "TypeCheckerExprs.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "NameResolver.h");
  const std::string privateExprInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "TypeCheckerInference.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "NameResolver.h");
  const std::string privateCoreSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidationTypes.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticDiagnostics.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "TypeChecker.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidator.h");
  const std::string exprCollectionDispatchSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprCollectionDispatchSetup.cpp");
  const std::string exprDispatchBootstrapSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprDispatchBootstrap.cpp");
  const std::string exprCollectionPredicatesSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprCollectionPredicates.cpp");
  const std::string exprCollectionCountCapacitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprCollectionCountCapacity.cpp");
  const std::string templateCoreSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "TemplateMonomorphCoreUtilities.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "TemplateMonomorphCoreUtilities.cpp");
  const std::string templateReceiverSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionReceiverResolution.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionReceiverResolution.cpp");
  const std::string templateExpressionRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "TemplateMonomorphExpressionRewrite.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "TemplateMonomorphExpressionRewrite.cpp");
  const std::string templateFallbackTypeInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphFallbackTypeInference.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphFallbackTypeInference.cpp");
  const std::string templateReturnSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionReturnSetup.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionReturnSetup.cpp");
  const std::string templateReturnOrchestrationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphDefinitionReturnOrchestration.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphDefinitionReturnOrchestration.cpp");
  const std::string templateDefinitionRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphDefinitionExperimentalCollectionRewrites.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphDefinitionExperimentalCollectionRewrites.cpp");
  const std::string templateTypeResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "TemplateMonomorphTypeResolution.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" / "TemplateMonomorphTypeResolution.cpp");
  const std::string templateCollectionCompatibilitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphCollectionCompatibilityPaths.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphCollectionCompatibilityPaths.cpp");
  const std::string templateBindingCallInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphBindingCallInference.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphBindingCallInference.cpp");
  const std::string templateConstructorRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionConstructorRewrites.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionConstructorRewrites.cpp");
  const std::string templateValueRewriteSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionValueRewrites.h") +
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "TemplateMonomorphExperimentalCollectionValueRewrites.cpp");
  const std::filesystem::path oldMapConstructorHelpersPath =
      repoRoot() / "compiler" / "sema" / "src" / "MapConstructorHelpers.h";
  const std::filesystem::path collectionSurfaceHelpersPath =
      repoRoot() / "compiler" / "sema" / "src" / "StdlibCollectionSurfaceHelpers.h";
  CHECK_FALSE(std::filesystem::exists(oldMapConstructorHelpersPath));
  REQUIRE(std::filesystem::exists(collectionSurfaceHelpersPath));
  const std::string collectionSurfaceHelpersSource =
      readText(collectionSurfaceHelpersPath);
  const std::string inferStructReturnSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                       "SemanticsValidatorInferStructReturn.cpp");
  const std::string inferStructReturnHelpersSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferStructReturnHelpers.cpp");
  const std::string inferMethodResolutionSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferMethodResolution.cpp");
  const std::string inferMethodResolutionHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferMethodResolutionHelpers.cpp");
  const std::string inferPreDispatchCallsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferPreDispatchCalls.cpp");
  const std::string exprPreDispatchDirectCallsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprPreDispatchDirectCalls.cpp");
  const std::string exprVectorHelpersSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                       "SemanticsValidatorExprVectorHelpers.cpp");
  const std::string collectionHelperRewritesSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorCollectionHelperRewrites.cpp");
  const std::string effectFreeCollectionsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorEffectFreeCollections.cpp");
  const std::string passesEffectFreeSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorPassesEffectFree.cpp");
  const std::string buildParametersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorBuildParameters.cpp");
  const std::string buildCallResolutionSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorBuildCallResolution.cpp");
  const std::string buildReturnKindsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorBuildReturnKinds.cpp");
  const std::string buildInitializerInferenceSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorBuildInitializerInference.cpp");
  const std::string buildInitializerInferenceCallsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorBuildInitializerInferenceCalls.cpp");
  const std::string inferCollectionDispatchSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferCollectionDispatch.cpp");
  const std::string inferCollectionCallResolutionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferCollectionCallResolution.cpp");
  const std::string inferCollectionCompatibilitySource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferCollectionCompatibility.cpp");
  const std::string inferCollectionCompatibilityInternalSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferCollectionCompatibilityInternal.h");
  const std::string inferCollectionDispatchSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferCollectionDispatchSetup.cpp");
  const std::string inferCollectionsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferCollections.cpp");
  const std::string inferCollectionReturnInferenceSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferCollectionReturnInference.cpp");
  const std::string inferCollectionBufferAndMapResolversSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorInferCollectionBufferAndMapResolvers.cpp");
  const std::string inferTargetResolutionSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferTargetResolution.cpp");
  const std::string inferDefinitionSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferDefinition.cpp");
  const std::string inferLateFallbackBuiltinsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorInferLateFallbackBuiltins.cpp");
  const std::string exprLateFallbackBuiltinsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprLateFallbackBuiltins.cpp");
  const std::string exprLateCallCompatibilitySource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprLateCallCompatibility.cpp");
  const std::string lateMapAccessBuiltinsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprLateMapAccessBuiltins.cpp");
  const std::string exprLateUnknownTargetFallbacksSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprLateUnknownTargetFallbacks.cpp");
  const std::string passesDiagnosticsSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                       "SemanticsValidatorPassesDiagnostics.cpp");
  const std::string exprTrySource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprTry.cpp");
  const std::string pointerLikeSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprPointerLike.cpp");
  const std::string statementPrintabilitySource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorStatementPrintability.cpp");
  const std::string statementBodyArgumentsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorStatementBodyArguments.cpp");
  const std::string exprBodyArgumentsSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                       "SemanticsValidatorExprBodyArguments.cpp");
  const std::string scalarPointerMemorySource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprScalarPointerMemory.cpp");
  const std::string statementSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorStatement.cpp");
  const std::string statementContainerHelpersSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorStatementContainerHelpers.cpp");
  const std::string buildDirectCallBindingSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorBuildDirectCallBinding.cpp");
  const std::string argumentValidationSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprArgumentValidation.cpp");
  const std::string collectionLiteralValidationSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprCollectionLiterals.cpp");
  const std::string resolvedCallArgumentsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprResolvedCallArguments.cpp");
  const std::string argumentValidationCollectionsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprArgumentValidationCollections.cpp");
  const std::string namedArgumentBuiltinsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprNamedArgumentBuiltins.cpp");
  const std::string collectionAccessValidationSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprCollectionAccessValidation.cpp");
  const std::string collectionAccessSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                      "SemanticsValidatorExprCollectionAccess.cpp");
  const std::string exprSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExpr.cpp");
  const std::string builtinContextSetupSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprBuiltinContextSetup.cpp");
  const std::string collectionAccessSetupSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprCollectionAccessSetup.cpp");
  const std::string lateCollectionAccessFallbacksSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprLateCollectionAccessFallbacks.cpp");
  const std::string collectionDispatchSetupSource =
      readText(repoRoot() / "compiler" / "sema" / "src" /
               "SemanticsValidatorExprCollectionDispatchSetup.cpp");
  const std::string mapSoaBuiltinsSource = readText(repoRoot() / "compiler" / "sema" / "src" /
                                                    "SemanticsValidatorExprMapSoaBuiltins.cpp");
  const std::string lateMapSoaBuiltinsSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprLateMapSoaBuiltins.cpp");
  const std::string countCapacityMapBuiltinSource = readText(
      repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorExprCountCapacityBuiltins.cpp");
  const std::string statementLowererSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererStatementCallEmission.cpp");
  const std::string operatorCollectionMutationSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" /
               "IrLowererOperatorCollectionMutationHelpers.cpp");
  const std::string lowererCallHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererCallHelpers.cpp");
  const std::string textFilterPipelinePassSource = readText(
      repoRoot() / "compiler" / "syntax" / "src" / "text_filter" / "TextFilterCollections.cpp");
  const std::string lowerStatementsExprSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererLowerStatementsExpr.h") +
      readText(repoRoot() / "compiler" / "ir" / "lowerer" /
               "IrLowererLowerStatementsExprHelpers.cpp");
  const std::string lowerStatementsBindingsSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererLowerStatementsBindings.h");
  const std::string inlineNativeSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                  "IrLowererInlineNativeCallDispatch.cpp");
  const std::string nativeTailSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererNativeTailDispatch.cpp");
  const std::string tailDispatchSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                  "IrLowererLowerEmitExprTailDispatch.h") +
                                         readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                  "IrLowererLowerEmitExprTailDispatchHelpers.cpp");
  const std::string lowerEmitExprCollectionSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererLowerEmitExprCollectionHelpers.cpp");
  const std::string builtinNameHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererBuiltinNameHelpers.cpp");
  const std::string lowererHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererHelpers.cpp");
  const std::string inlinePackedArgsSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererInlinePackedArgs.cpp");
  const std::string inlineParamHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererInlineParamHelpers.cpp");
  const std::string packedResultSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererPackedResultHelpers.cpp");
  const std::string uninitializedStructInferenceSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererUninitializedStructInference.cpp");
  const std::string structSlotLayoutSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererStructSlotLayoutHelpers.cpp");
  const std::string lowererStructTypeHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererStructTypeHelpers.cpp");
  const std::string declaredCollectionInferenceSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" /
               "IrLowererSetupTypeDeclaredCollectionInference.cpp");
  const std::string bindingTypeHelpersSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererBindingTypeHelpers.cpp");
  const std::string inferenceDispatchSetupSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererLowerInferenceDispatchSetup.cpp");
  const std::string inferenceBaseKindSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererLowerInferenceBaseKindHelpers.cpp");
  const std::string setupTypeMethodTargetSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererSetupTypeMethodTargetHelpers.cpp");
  const std::string setupTypeMethodCallSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererSetupTypeMethodCallResolution.cpp");
  const std::string setupTypeReceiverTargetSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererSetupTypeReceiverTargetHelpers.cpp");
  const std::string setupTypeReturnKindSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererSetupTypeReturnKindHelpers.cpp");
  const std::string lowererStructReturnPathSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererStructReturnPathHelpers.cpp");
  const std::string setupTypeCollectionSource = readText(
      repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererSetupTypeCollectionHelpers.cpp");
  const std::string countAccessSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererCountAccessHelpers.cpp");
  const std::string resultMetadataSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererResultMetadataHelpers.cpp");
  const std::string semanticsResultHelpersSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorResultHelpers.cpp");
  const std::string statementReturnsSource =
      readText(repoRoot() / "compiler" / "sema" / "src" / "SemanticsValidatorStatementReturns.cpp");
  const std::string inlineCallContextSource = readText(repoRoot() / "compiler" / "ir" / "lowerer" /
                                                       "IrLowererInlineCallContextHelpers.cpp");
  const std::string accessTargetResolutionSource =
      readText(repoRoot() / "compiler" / "ir" / "lowerer" / "IrLowererAccessTargetResolution.cpp");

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
