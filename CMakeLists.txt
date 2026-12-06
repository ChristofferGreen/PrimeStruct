cmake_minimum_required(VERSION 3.20)
project(PrimeStruct LANGUAGES CXX)

option(PRIMESTRUCT_BUILD_TESTS "Build PrimeStruct tests" ON)
# Embedding-only builds (iOS, or any host that just links the libraries): skip the
# CLI tools and tests, and exclude process spawning (posix_spawn/waitpid), which
# iOS does not allow. Both default ON when cross-compiling for iOS.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_primestruct_embed_default ON)
else()
  set(_primestruct_embed_default OFF)
endif()
option(PRIMESTRUCT_EMBED_ONLY
       "Build only the embedding libraries (no primec/primevm, no tests)"
       ${_primestruct_embed_default})
option(PRIMESTRUCT_EMBED_NO_PROCESS
       "Compile out process spawning; archive imports then report that it is unavailable"
       ${_primestruct_embed_default})
if(PRIMESTRUCT_EMBED_ONLY)
  set(PRIMESTRUCT_BUILD_TESTS OFF)
endif()
option(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE
       "Enable ThreadSanitizer instrumentation and semantics smoke target"
       OFF)
# TODO-5235: one-time diagnostic exhaustiveness audit for the arena
# magic-static/reset hazard - see docs/CompilerArenaAllocator.md's
# "TODO-5235" section and src/support/CompileArena.cpp's reset(). NEVER
# enable this for a shipped/committed build; it is only for a manual,
# throwaway investigation run. Forces AddressSanitizer for the whole build
# (needed for the manual poisoning API CompileArena.cpp uses under this
# flag) and deliberately makes CompileArena::reset() abandon+poison memory
# instead of reusing it, so it also defeats the arena's whole performance
# purpose - do not combine with Release perf measurement.
option(PRIMESTRUCT_SEMANTICS_PCH
       "Precompile SemanticsValidator.h for the semantics translation units that include it (faster rebuilds)"
       ON)
option(PRIMESTRUCT_ARENA_POISON_AUDIT
       "TODO-5235 diagnostic only: ASan-poison arena memory on reset instead of reusing it, to audit for magic-static/reset corruption. Never enable for a shipped build."
       OFF)
# TODO-5235: experimental only - wires tests/unit/test_main.cpp's
# per-TEST_CASE ScopedCompileArena listener into the semantics/ir_pipeline/
# etc. doctest binaries, re-enabling TODO-5234's original reset-per-scope
# design in those binaries. Off by default (matches the shipped, safe,
# never-reset-in-tests state); PRIMESTRUCT_ARENA_POISON_AUDIT forces this on
# regardless, since resets-never-happening makes the audit a no-op. Only
# turn this on standalone (without the audit) once a poison-audit run has
# already passed clean for the exact revision being built.
option(PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE
       "TODO-5235 experimental only: reset the compile arena once per doctest TEST_CASE in test binaries. Verify with PRIMESTRUCT_ARENA_POISON_AUDIT first."
       OFF)
# TODO-5237: fast general-purpose allocator for the primec/primevm CLI
# binaries only (see docs/TestRuntimeOptimization.md's TODO-5237 entry and
# docs/CompilerArenaAllocator.md's "TODO-5237" section for the full
# evaluation/measurement writeup). Defaults ON but is auto-detected, not
# required: find_package(mimalloc CONFIG QUIET) below degrades to a no-op
# (system allocator, unchanged behavior) with only a STATUS message on an
# environment that doesn't have mimalloc's CMake config package installed,
# so this default is safe even on machines that never installed
# libmimalloc-dev. Deliberately does not touch the test binaries - unlike
# src/support/CompileArena.cpp's arena, mimalloc has no long-lived-process reset
# hazard (it still honors real free()), so linking it into the test
# binaries too is a plausible, lower-risk future follow-up, just not one
# this leaf verified.
option(PRIMESTRUCT_USE_MIMALLOC
       "Link primec/primevm against mimalloc (via find_package(mimalloc)) if available"
       ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE)
  if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR
            "PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE requires clang++ on macOS because GCC does not provide a usable libtsan runtime")
  endif()
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    message(FATAL_ERROR
            "PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE requires Clang or GCC")
  endif()
  include(CheckCXXSourceCompiles)
  set(_primestruct_saved_required_flags "${CMAKE_REQUIRED_FLAGS}")
  set(_primestruct_saved_required_link_options "${CMAKE_REQUIRED_LINK_OPTIONS}")
  string(APPEND CMAKE_REQUIRED_FLAGS " -fsanitize=thread")
  list(APPEND CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=thread")
  check_cxx_source_compiles(
    "int main() { return 0; }"
    PRIMESTRUCT_TSAN_LINK_PROBE_PASSED
  )
  set(CMAKE_REQUIRED_FLAGS "${_primestruct_saved_required_flags}")
  set(CMAKE_REQUIRED_LINK_OPTIONS "${_primestruct_saved_required_link_options}")
  if(NOT PRIMESTRUCT_TSAN_LINK_PROBE_PASSED)
    message(FATAL_ERROR
            "PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE requested but the toolchain cannot link a ThreadSanitizer binary")
  endif()
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
endif()

if(PRIMESTRUCT_ARENA_POISON_AUDIT)
  if(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE)
    message(FATAL_ERROR
            "PRIMESTRUCT_ARENA_POISON_AUDIT and PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE cannot both be on (ASan and TSan cannot be combined)")
  endif()
  add_compile_options(-fsanitize=address -fno-omit-frame-pointer)
  add_link_options(-fsanitize=address)
  add_compile_definitions(PRIMEC_ARENA_POISON_AUDIT)
  set(PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE ON CACHE BOOL "" FORCE)
endif()

if(PRIMESTRUCT_TEST_ARENA_RESET_PER_CASE)
  add_compile_definitions(PRIMEC_TEST_ARENA_RESET_PER_CASE)
endif()

# TODO-5237: resolve mimalloc once, up front, so both primec's and
# primevm's add_executable blocks below can conditionally link it. Uses
# mimalloc's own upstream CMake config package (find_package CONFIG, not
# FetchContent/vendoring) - see docs/CompilerArenaAllocator.md's TODO-5237
# section for why: this environment has no general internet access for
# FetchContent, but ships (or can apt-install) libmimalloc-dev, which
# provides a proper CMake config package exporting an imported `mimalloc`
# target. QUIET so an environment without the package configures cleanly
# with no error - PRIMESTRUCT_USE_MIMALLOC only requests linking it when
# available, it does not require it.
set(PRIMESTRUCT_MIMALLOC_LINKED FALSE)
if(PRIMESTRUCT_USE_MIMALLOC)
  find_package(mimalloc CONFIG QUIET)
  if(mimalloc_FOUND)
    set(PRIMESTRUCT_MIMALLOC_LINKED TRUE)
    message(STATUS "PrimeStruct: PRIMESTRUCT_USE_MIMALLOC=ON and mimalloc found - linking primec/primevm against mimalloc")
  else()
    message(STATUS "PrimeStruct: PRIMESTRUCT_USE_MIMALLOC=ON but mimalloc was not found via find_package(mimalloc CONFIG) - primec/primevm will use the system allocator (install libmimalloc-dev, or a mimalloc build exporting a CMake config package, to enable this)")
  endif()
endif()

function(primestructEnableWarnings targetName)
  if(MSVC)
    target_compile_options(${targetName} PRIVATE
      /W4
      $<$<OR:$<CONFIG:Debug>,$<CONFIG:Release>>:/WX>
    )
  else()
    target_compile_options(${targetName} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      $<$<OR:$<CONFIG:Debug>,$<CONFIG:Release>>:-Werror>
    )
  endif()
endfunction()

set(PRIMESTRUCT_SUPPORT_SOURCES
  src/support/BuiltinArrayAccessNameClassifier.cpp
  src/support/CallNames.cpp
  src/support/CollectionSpellingClassifier.cpp
  src/support/CompileArena.cpp
  src/support/CompileContext.cpp
  src/support/StdlibModuleDemand.cpp
  src/support/CompilerSourceId.cpp
  src/support/DiagnosticNames.cpp
  src/support/Diagnostics.cpp
  src/support/EmitKind.cpp
  src/support/InternalError.cpp
  src/support/MathNames.cpp
  src/support/OptionsParser.cpp
  src/support/OptionsVmFlags.cpp
  src/support/ProcessCpuTime.cpp
  src/support/ProcessRunner.cpp
  src/support/Sha256.cpp
  src/support/ExecutableBuildId.cpp
  src/support/BenchmarkSink.cpp
  src/support/ReceiverElementFamilyClassifier.cpp
  src/support/SourceLocationMapper.cpp
  src/support/StdlibSurfaceRegistry.cpp
  src/support/StdlibSurfaceScan.cpp
  src/frontend/SymbolInterner.cpp
  src/support/Json.cpp
  src/support/TempPaths.cpp
  src/support/TransformRules.cpp
  src/support/TransformRegistry.cpp
  src/support/TypeText.cpp
  src/runtime/VmKernelBoundary.cpp
)

set(PRIMESTRUCT_FRONTEND_SOURCES
  src/ast/AstPrinter.cpp
  src/frontend/CompileTimeCallable.cpp
  src/frontend/CompileTimeEvaluation.cpp
  src/frontend/CompileTimeValue.cpp
  src/frontend/ExpandedSourceBuilder.cpp
  src/frontend/FrontendSyntax.cpp
  src/frontend/ImportAllowlist.cpp
  src/frontend/ImportResolver.cpp
  src/frontend/ImportResolverHelpers.cpp
  src/frontend/Lexer.cpp
  src/frontend/SemanticProduct.cpp
  src/frontend/SemanticProductLookups.cpp
  src/frontend/SemanticProductFormat.cpp
  src/parser/ParserCore.cpp
  src/parser/ParserCoreBodyStatements.cpp
  src/parser/ParserCoreDefinitionBodies.cpp
  src/parser/ParserCoreDefinitions.cpp
  src/parser/ParserExpr.cpp
  src/parser/ParserExprControl.cpp
  src/parser/ParserHelpers.cpp
  src/parser/ParserLists.cpp
  src/parser/ParserListsTransforms.cpp
  src/parser/ParserListsSignatures.cpp
  src/parser/ParserNamespaceDefinitions.cpp
  src/semantics/SemanticsBindingTypeHelpers.cpp
  src/semantics/SemanticsBuiltinPathHelpers.cpp
  src/semantics/SemanticsBuiltinPathHelpersRewrites.cpp
  src/semantics/SemanticsBuiltinPathHelpersSoa.cpp
  src/semantics/SemanticsCallPathHelpers.cpp
  src/semantics/SemanticsDefinitionPrepass.cpp
  src/semantics/SemanticsDefinitionPartitioner.cpp
  src/semantics/SemanticValidationResult.cpp
  src/semantics/SemanticValidationPlan.cpp
  src/semantics/SemanticsReturnKindHelpers.cpp
  src/semantics/SemanticReturnDependencyOrder.cpp
  src/semantics/SemanticsHelpersCore.cpp
  src/semantics/SemanticsHelpersValidation.cpp
  src/semantics/SemanticsArgumentOrdering.cpp
  src/semantics/TemplateMonomorph.cpp
  src/semantics/TemplateMonomorphContext.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionConstructorPaths.cpp
  src/semantics/OverloadTypeMatching.cpp
  src/semantics/TemplateMonomorphCoreUtilities.cpp
  src/semantics/TemplateMonomorphSetupUtilities.cpp
  src/semantics/TemplateMonomorphCollectionCompatibilityPaths.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionTypeHelpers.cpp
  src/semantics/TemplateMonomorphSourceDefinitionSetup.cpp
  src/semantics/TemplateMonomorphFallbackTypeInference.cpp
  src/semantics/TemplateMonomorphMethodTargets.cpp
  src/semantics/TemplateMonomorphBindingCallInference.cpp
  src/semantics/TemplateMonomorphAutoResultBindings.cpp
  src/semantics/TemplateMonomorphBindingBlockInference.cpp
  src/semantics/TemplateMonomorphTypeResolution.cpp
  src/semantics/TemplateMonomorphAssignmentTargetResolution.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionArgumentRewrites.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionConstructorRewrites.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionTargetValueRewrites.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionValueRewrites.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionReceiverResolution.cpp
  src/semantics/TemplateMonomorphExperimentalCollectionReturnSetup.cpp
  src/semantics/TemplateMonomorphDefinitionBindingSetup.cpp
  src/semantics/TemplateMonomorphDefinitionReturnOrchestration.cpp
  src/semantics/TemplateMonomorphDefinitionExperimentalCollectionRewrites.cpp
  src/semantics/TemplateMonomorphExecutionRewrites.cpp
  src/semantics/TemplateMonomorphDefinitionRewrites.cpp
  src/semantics/TemplateMonomorphTemplateSpecialization.cpp
  src/semantics/TemplateMonomorphImplicitTemplateInference.cpp
  src/semantics/TemplateMonomorphImplicitTemplateInferencePacks.cpp
  src/semantics/TemplateMonomorphImplicitTemplateInferenceSoa.cpp
  src/semantics/TemplateMonomorphBorrowedVectorRewrites.cpp
  src/semantics/TemplateMonomorphExpressionRewrite.cpp
  src/semantics/TemplateMonomorphTextConcat.cpp
  src/semantics/TemplateMonomorphCallableRewrites.cpp
  src/semantics/TemplateMonomorphExpectedTypeSites.cpp
  src/semantics/TemplateMonomorphIntegerLiteralConversion.cpp
  src/semantics/TemplateMonomorphTextViewConversions.cpp
  src/semantics/TemplateMonomorphRewriteReceiverResolution.cpp
  src/semantics/TemplateMonomorphRewriteHelperPaths.cpp
  src/semantics/TemplateMonomorphRewriteConstructorValues.cpp
  src/semantics/TemplateMonomorphRewriteNameRules.cpp
  src/semantics/TemplateMonomorphRewriteCallRules.cpp
  src/semantics/TemplateMonomorphReferenceConstructorRules.cpp
  src/semantics/TemplateMonomorphReferenceHelperRules.cpp
  src/semantics/TemplateMonomorphFinalOrchestration.cpp
  src/semantics/CondensationDag.cpp
  src/semantics/StronglyConnectedComponents.cpp
  src/semantics/TypeResolutionGraph.cpp
  src/semantics/TypeResolutionGraphPreparation.cpp
  src/semantics/SemanticPublicationBuilders.cpp
  src/semantics/SemanticPublicationBuildersSupport.cpp
  src/semantics/SemanticPublicationBuildersRouting.cpp
  src/semantics/SemanticPublicationBuildersRequirements.cpp
  src/semantics/SemanticPublicationBuildersFacts.cpp
  src/semantics/SemanticsValidationBenchmarkOrchestration.cpp
  src/semantics/SemanticsValidationPublicationOrchestration.cpp
  src/semantics/EffectCeiling.cpp
  src/semantics/EffectInference.cpp
  src/semantics/SemanticsValidate.cpp
  src/semantics/SemanticsValidateKeyValueRewrites.cpp
  src/semantics/SemanticsValidateBuiltinSoaMetadata.cpp
  src/semantics/SemanticsValidateBuiltinSoaRewrites.cpp
  src/semantics/SemanticsValidateBuiltinSoaRewritesAccessCountRewrites.cpp
  src/semantics/SemanticsValidateBuiltinSoaRewritesMutatorRewrites.cpp
  src/semantics/SemanticsValidateSoaRewriteSupport.cpp
  src/semantics/SemanticsValidateCompileTimeIf.cpp
  src/semantics/SemanticsValidateExperimentalSoaFieldViewRewrites.cpp
  src/semantics/SemanticsValidateExperimentalSoaFieldViewRewritesHelperRewrites.cpp
  src/semantics/SemanticsValidateExperimentalSoaFieldViewRewritesCarrierRewrites.cpp
  src/semantics/SemanticsValidateExperimentalSoaMethodRewrites.cpp
  src/semantics/SemanticsValidateExperimentalSoaMethodRewritesBorrowedHelpers.cpp
  src/semantics/SemanticsValidateConvertConstructors.cpp
  src/semantics/SemanticsSliceLoanCallHelpers.cpp
  src/semantics/SemanticsValidateSliceLoans.cpp
  src/semantics/SemanticsBorrowedParameterMessages.cpp
  src/semantics/SemanticsFieldModifiers.cpp
  src/semantics/SemanticsReadOnlyRoots.cpp
  src/semantics/SemanticsVectorElementPlaces.cpp
  src/semantics/SemanticsSendable.cpp
  src/semantics/SemanticsSummaryTransform.cpp
  src/semantics/SemanticsValidateExperimentalGfxConstructors.cpp
  src/semantics/SemanticsValidateLambdaClosures.cpp
  src/semantics/SemanticsValidateFunctionTypeRewrite.cpp
  src/semantics/SemanticsValidateFunctionForwarders.cpp
  src/semantics/SemanticsValidateFunctionValues.cpp
  src/semantics/SemanticsValidateTypeAliases.cpp
  src/semantics/SemanticsValidateExperimentalGfxConstructorsContext.cpp
  src/semantics/SemanticsValidateOmittedStructInitializers.cpp
  src/semantics/SemanticsAstBuilders.cpp
  src/semantics/SemanticsValidateReflectionGeneratedHelpersCloneDebug.cpp
  src/semantics/SemanticsValidateReflectionGeneratedHelpersCompare.cpp
  src/semantics/SemanticsValidateReflectionGeneratedHelpers.cpp
  src/semantics/SemanticsValidateReflectionGeneratedHelpersSerialization.cpp
  src/semantics/SemanticsValidateReflectionGeneratedHelpersState.cpp
  src/semantics/SemanticsValidateReflectionGeneratedHelpersValidate.cpp
  src/semantics/SemanticsValidateReflectionMetadataContext.cpp
  src/semantics/SemanticsValidateReflectionMetadata.cpp
  src/semantics/SemanticsValidateSoaBindingExtraction.cpp
  src/semantics/SemanticsValidateTransformsEnums.cpp
  src/semantics/SemanticsValidateTransforms.cpp
  src/semantics/SemanticsValidatorGraphLocalAuto.cpp
  src/semantics/SemanticsWorkerSymbolMerge.cpp
  src/semantics/SemanticsValidator.cpp
  src/semantics/SemanticsValidatorSnapshots.cpp
  src/semantics/SemanticsValidatorSnapshotsFacts.cpp
  src/semantics/SemanticsValidatorSnapshotsPublicationFacts.cpp
  src/semantics/SemanticsValidatorSnapshotLocals.cpp
  src/semantics/SemanticsValidatorValidationContext.cpp
  src/semantics/SemanticsValidatorDiagnostics.cpp
  src/semantics/SemanticsValidatorActiveBorrows.cpp
  src/semantics/SemanticsValidatorBorrowExpiry.cpp
  src/semantics/SemanticsValidatorResultHelpers.cpp
  src/semantics/SemanticsValidatorBuild.cpp
  src/semantics/SemanticsValidatorBuildTransforms.cpp
  src/semantics/SemanticsValidatorBuildRequirements.cpp
  src/semantics/SemanticsValidatorDefinitionPathIndex.cpp
  src/semantics/SemanticsValidatorBuildImports.cpp
  src/semantics/SemanticsValidatorBuildReturnKinds.cpp
  src/semantics/SemanticsValidatorBuildLifecycle.cpp
  src/semantics/SemanticsValidatorBuildParameters.cpp
  src/semantics/SemanticsValidatorBuildCallResolution.cpp
  src/semantics/SemanticsValidatorBuildStructFields.cpp
  src/semantics/SemanticsValidatorBuildUninitialized.cpp
  src/semantics/SemanticsValidatorBuildUtility.cpp
  src/semantics/SemanticsValidatorBuildDirectCallBinding.cpp
  src/semantics/SemanticsValidatorBuildInitializerInference.cpp
  src/semantics/SemanticsValidatorBuildInitializerInferenceSoaHelpers.cpp
  src/semantics/SemanticsValidatorBuildInitializerInferenceBindings.cpp
  src/semantics/SemanticsValidatorBuildInitializerInferenceCalls.cpp
  src/semantics/SemanticsValidatorEffectFreeCollections.cpp
  src/semantics/SemanticsValidatorExprBlock.cpp
  src/semantics/SemanticsValidatorExprCaptureSplitStep.cpp
  src/semantics/SemanticsValidatorExprBodyArguments.cpp
  src/semantics/SemanticsValidatorExprControlFlow.cpp
  src/semantics/SemanticsValidatorExprDispatchBootstrap.cpp
  src/semantics/SemanticsValidatorExprPreDispatchDirectCalls.cpp
  src/semantics/SemanticsValidatorExprMethodCompatibilitySetup.cpp
  src/semantics/SemanticsValidatorExprCollectionDispatchSetup.cpp
  src/semantics/SemanticsValidatorExprCollectionAccessSetup.cpp
  src/semantics/SemanticsValidatorExprMethodTargetResolution.cpp
  src/semantics/SemanticsValidatorExprMethodTargetResolutionGenericFallback.cpp
  src/semantics/SemanticsValidatorExprMethodTargetResolutionResolve.cpp
  src/semantics/SemanticsValidatorMethodTargetResolutionDetail.cpp
  src/semantics/SemanticsValidatorMethodTargetVectorResolvers.cpp
  src/semantics/SemanticsValidatorMethodTargetStringResolver.cpp
  src/semantics/SemanticsValidatorMethodTargetKeyValueResolvers.cpp
  src/semantics/SemanticsValidatorMethodTargetArgsPackResolvers.cpp
  src/semantics/SemanticsValidatorMethodTargetStructSumResolvers.cpp
  src/semantics/SemanticsValidatorExprDirectCollectionFallbacks.cpp
  src/semantics/SemanticsValidatorExprPostAccessPrechecks.cpp
  src/semantics/SemanticsValidatorExprBuiltinContextSetup.cpp
  src/semantics/SemanticsValidatorExprCollectionAccess.cpp
  src/semantics/SemanticsValidatorExprCollectionAccessValidation.cpp
  src/semantics/SemanticsValidatorExprCollectionCountCapacity.cpp
  src/semantics/SemanticsValidatorExprCountCapacityBuiltins.cpp
  src/semantics/SemanticsValidatorExprLateCollectionAccessFallbacks.cpp
  src/semantics/SemanticsValidatorExprLateFallbackBuiltins.cpp
  src/semantics/SemanticsValidatorExprCollectionPredicates.cpp
  src/semantics/SemanticsValidatorExprCollectionLiterals.cpp
  src/semantics/SemanticsValidatorExprFieldResolution.cpp
  src/semantics/SemanticsValidatorExprGpuBuffer.cpp
  src/semantics/SemanticsValidatorExprLambda.cpp
  src/semantics/SemanticsValidatorExprLateCallCompatibility.cpp
  src/semantics/SemanticsValidatorExprMapSoaBuiltins.cpp
  src/semantics/SemanticsValidatorExprMethodResolution.cpp
  src/semantics/SemanticsValidatorExprNumeric.cpp
  src/semantics/SemanticsValidatorExprNumericPredicates.cpp
  src/semantics/SemanticsValidatorExprArgumentValidation.cpp
  src/semantics/SemanticsValidatorExprArgumentValidationCollections.cpp
  src/semantics/SemanticsValidatorExprLateBuiltins.cpp
  src/semantics/SemanticsValidatorExprLateMapSoaBuiltins.cpp
  src/semantics/SemanticsValidatorExprLateUnknownTargetFallbacks.cpp
  src/semantics/SemanticsValidatorExprNamedArgumentBuiltins.cpp
  src/semantics/AssignScalarTypeCheck.cpp
  src/semantics/SemanticsValidatorExprMutationBorrows.cpp
  src/semantics/SemanticsValidatorExprPointerLike.cpp
  src/semantics/SemanticsValidatorExprReferenceEscapes.cpp
  src/semantics/ReferenceParameterEffects.cpp
  src/semantics/SemanticsValidatorMoveOnly.cpp
  src/semantics/SemanticsValidatorValueTypeMismatch.cpp
  src/semantics/SemanticsValidatorExprReceiverPaths.cpp
  src/semantics/SemanticsValidatorCollectionHelperRewrites.cpp
  src/semantics/SemanticsValidatorExprResultFile.cpp
  src/semantics/SemanticsValidatorExprScalarPointerMemory.cpp
  src/semantics/SemanticsValidatorExprResolvedCallSetup.cpp
  src/semantics/SemanticsValidatorExprResolvedCallArguments.cpp
  src/semantics/SemanticsValidatorExprStructConstructors.cpp
  src/semantics/SemanticsPrivateDefinitionAccess.cpp
  src/semantics/SemanticsPrivateFieldAccess.cpp
  src/semantics/SemanticsValidatorExprSumConstructors.cpp
  src/semantics/SemanticsValidatorExprPick.cpp
  src/semantics/SemanticsValidatorExprTry.cpp
  src/semantics/SemanticsValidatorExprVectorHelpers.cpp
  src/semantics/SemanticsValidatorExprCallResolution.cpp
  src/semantics/SemanticsValidatorExpr.cpp
  src/semantics/SemanticsValidatorExprCallFormRules.cpp
  src/semantics/SemanticsValidatorExprCallVectorRules.cpp
  src/semantics/SemanticsValidatorExprCallTargetRules.cpp
  src/semantics/SemanticsValidatorExprCallResolveRules.cpp
  src/semantics/SemanticsValidatorInferCollectionCompatibility.cpp
  src/semantics/SemanticsValidatorInferCollectionCompatibilityDirects.cpp
  src/semantics/SemanticsValidatorInferCollectionCallResolution.cpp
  src/semantics/SemanticsValidatorInferCollectionReturnInference.cpp
  src/semantics/SemanticsValidatorInferCollectionReturnInferenceQuery.cpp
  src/semantics/SemanticsValidatorInferCollectionBufferAndMapResolvers.cpp
  src/semantics/SemanticsValidatorInferCollectionStringResolver.cpp
  src/semantics/SemanticsValidatorInferCollectionCountCapacity.cpp
  src/semantics/SemanticsValidatorInferCollectionDirectCountCapacity.cpp
  src/semantics/SemanticsValidatorInferCollectionDispatch.cpp
  src/semantics/SemanticsValidatorInferCollectionDispatchSetup.cpp
  src/semantics/SemanticsValidatorInferLateFallbackBuiltins.cpp
  src/semantics/SemanticsValidatorInferCollections.cpp
  src/semantics/SemanticsValidatorInferControlFlow.cpp
  src/semantics/SemanticsValidatorInferDefinition.cpp
  src/semantics/SemanticsValidatorInferGraph.cpp
  src/semantics/SemanticsValidatorInferMethodResolution.cpp
  src/semantics/SemanticsValidatorInferMethodResolutionHelpers.cpp
  src/semantics/SemanticsValidatorInferPreDispatchCalls.cpp
  src/semantics/SemanticsValidatorInferResolvedCalls.cpp
  src/semantics/SemanticsValidatorInferScalarBuiltins.cpp
  src/semantics/SemanticsValidatorInferStructReturnHelpers.cpp
  src/semantics/SemanticsValidatorInferTargetResolution.cpp
  src/semantics/SemanticsValidatorInferUtility.cpp
  src/semantics/SemanticsValidatorInferStructReturn.cpp
  src/semantics/SemanticsValidatorInfer.cpp
  src/semantics/SemanticsValidatorPassesEffects.cpp
  src/semantics/SemanticsValidatorPassesDiagnostics.cpp
  src/semantics/SemanticsValidatorPassesDefinitions.cpp
  src/semantics/SemanticsFunctionAddressDeclarations.cpp
  src/semantics/SemanticsFunctionRoutines.cpp
  src/semantics/SemanticsValidatorPassesEffectFree.cpp
  src/semantics/SemanticsValidatorPassesExecutions.cpp
  src/semantics/SemanticsValidatorPassesOmittedInitializers.cpp
  src/semantics/SemanticsValidatorPassesStructLayouts.cpp
  src/semantics/SemanticsValidatorPassesUninitialized.cpp
  src/semantics/SemanticsValidatorPasses.cpp
  src/semantics/SemanticsValidatorBindingHelpers.cpp
  src/semantics/SemanticsValidatorBindingFormRules.cpp
  src/semantics/SemanticsValidatorBindingInitializerRules.cpp
  src/semantics/SemanticsValidatorBindingStorageRules.cpp
  src/semantics/SemanticsValidatorBindingReferenceResolver.cpp
  src/semantics/SemanticsValidatorBindingReferenceRules.cpp
  src/semantics/SemanticsValidatorBindingRecordRules.cpp
  src/semantics/SemanticsValidatorStatementBodyArguments.cpp
  src/semantics/SemanticsValidatorStatementBuiltins.cpp
  src/semantics/SemanticsValidatorStatementContainerHelpers.cpp
  src/semantics/SemanticsValidatorStatementControlFlow.cpp
  src/semantics/SemanticsValidatorStatementLoopCountStep.cpp
  src/semantics/SemanticsValidatorStatementPrintability.cpp
  src/semantics/SemanticsValidatorStatementReturns.cpp
  src/semantics/SemanticsValidatorStatementReturnsAlways.cpp
  src/semantics/SemanticsValidatorStatement.cpp
  src/semantics/SemanticsValidatorTaskHandles.cpp
  src/semantics/SemanticsValidatorTraits.cpp
  src/semantics/RequirementPredicateFacts.cpp
  src/semantics/RequirementPredicateFactsCore.cpp
  src/semantics/RequirementPredicateFactsOperands.cpp
  src/semantics/RequirementPredicateFactsPredicates.cpp
  src/text_filter/TextFilterHelpers.cpp
  src/text_filter/TextFilterUnaryRewrites.cpp
  src/text_filter/TextFilterPipelineEnvelope.cpp
  src/text_filter/TextFilterPipelineEnvelopeHelpers.cpp
  src/text_filter/TextFilterPipelineOperatorRewrite.cpp
  src/text_filter/TextFilterPipelinePass.cpp
  src/text_filter/TextFilterPipelineScan.cpp
  src/text_filter/TextFilterPipeline.cpp
  src/text_filter/TextFilterOffsetMap.cpp
  src/frontend/StdlibSymbolManifest.cpp
)

set(PRIMESTRUCT_IR_SOURCES
  src/ast/AstMemory.cpp
  src/pipeline/BuildCache.cpp
  src/pipeline/BuildCopyStep.cpp
  src/pipeline/BuildFunctionSteps.cpp
  src/pipeline/BuildLibraryCutoff.cpp
  src/pipeline/BuildLibraryLinks.cpp
  src/pipeline/BuildStepScheduler.cpp
  src/pipeline/BuildCommand.cpp
  src/pipeline/BuildSubprojects.cpp
  src/pipeline/BuildGraphJson.cpp
  src/pipeline/BuildOptions.cpp
  src/pipeline/BuildRunner.cpp
  src/pipeline/BuildScriptCache.cpp
  src/pipeline/CliDriver.cpp
  src/pipeline/DiagnosticSnippets.cpp
  src/pipeline/CliUsage.cpp
  src/pipeline/CompilePipeline.cpp
  src/pipeline/CompilePipelineSource.cpp
  src/pipeline/CompilePipelineStdlib.cpp
  src/pipeline/OperatorHelperPrediction.cpp
  src/pipeline/EmitDeps.cpp
  src/pipeline/LibraryUses.cpp
  src/pipeline/DeclarationText.cpp
  src/pipeline/DefinitionReferences.cpp
  src/pipeline/ImportedDeclarations.cpp
  src/pipeline/LibraryArchive.cpp
  src/pipeline/LibraryBuild.cpp
  src/pipeline/LibraryLink.cpp
  src/pipeline/LibraryOwnership.cpp
  src/pipeline/InterfaceGenerics.cpp
  src/pipeline/ModuleInterface.cpp
  src/pipeline/ProgramOutline.cpp
  src/pipeline/CompilePipelineStages.cpp
  src/ir/IrBackendProfiles.cpp
  src/ir/IrInliner.cpp
  src/ir/IrFmaExpansion.cpp
  src/ir/IrIndirectCallExpansion.cpp
  src/ir/IrOptimizer.cpp
  src/ir/optimizer/IrPassCfgSimplify.cpp
  src/ir/optimizer/IrPassLoopRotate.cpp
  src/ir/optimizer/IrPassIfConvert.cpp
  src/ir/optimizer/IrPassConstFold.cpp
  src/ir/optimizer/IrPassCopyProp.cpp
  src/ir/optimizer/IrPassLocalSroa.cpp
  src/ir/optimizer/IrPassDeadStore.cpp
  src/ir/optimizer/IrPassPeephole.cpp
  src/ir/IrPrinterHelpers.cpp
  src/ir/IrPreparation.cpp
  src/ir/IrPrinter.cpp
  src/ir/IrVirtualRegisterAllocator.cpp
  src/ir/IrVirtualRegisterLiveness.cpp
  src/ir/IrVirtualRegisterScheduler.cpp
  src/ir/IrVirtualRegisterSpillInsertion.cpp
  src/ir/IrVirtualRegisterVerifier.cpp
  src/ir_lowerer/IrLowererCallHelpers.cpp
  src/ir_lowerer/IrLowererLegacyCollectionBranchCounters.cpp
  src/ir_lowerer/IrLowererSemanticProductTargetAdapters.cpp
  src/ir_lowerer/IrLowererAccessTargetResolution.cpp
  src/ir_lowerer/IrLowererAccessLoadHelpers.cpp
  src/ir_lowerer/IrLowererIndexedAccessEmit.cpp
  src/ir_lowerer/IrLowererCallResolution.cpp
  src/ir_lowerer/IrLowererInlineNativeCallDispatch.cpp
  src/ir_lowerer/IrLowererNativeTailDispatch.cpp
  src/ir_lowerer/IrLowererBindingTransformHelpers.cpp
  src/ir_lowerer/IrLowererBindingTypeHelpers.cpp
  src/ir_lowerer/IrLowererCountAccessClassifiers.cpp
  src/ir_lowerer/IrLowererCountAccessHelpers.cpp
  src/ir_lowerer/IrLowererCountAccessHelpersClassify.cpp
  src/ir_lowerer/IrLowererCountAccessHelpersEmit.cpp
  src/ir_lowerer/IrLowererFileWriteHelpers.cpp
  src/ir_lowerer/IrLowererFlowBufferHelpers.cpp
  src/ir_lowerer/IrLowererFlowControlHelpers.cpp
  src/ir_lowerer/IrLowererOwnedArrayField.cpp
  src/ir_lowerer/IrLowererOwnedArrayLocal.cpp
  src/ir_lowerer/IrLowererReturnedArray.cpp
  src/ir_lowerer/IrLowererSumFieldLayout.cpp
  src/ir_lowerer/IrLowererFreshVectorExpr.cpp
  src/ir_lowerer/IrLowererStructCopyHelpers.cpp
  src/ir_lowerer/IrLowererFlowLoopHelpers.cpp
  src/ir_lowerer/IrLowererFlowVectorHelpers.cpp
  src/ir_lowerer/IrLowererFlowHelpers.cpp
  src/ir_lowerer/IrLowererSharedReturnExits.cpp
  src/ir_lowerer/IrLowererBuiltinNameHelpers.cpp
  src/ir_lowerer/IrLowererHelpers.cpp
  src/ir_lowerer/IrLowererIndexKindHelpers.cpp
  src/ir_lowerer/IrLowererInlineCallContextHelpers.cpp
  src/ir_lowerer/IrLowererInlinePackedArgs.cpp
  src/ir_lowerer/IrLowererInlineParamArgumentInfo.cpp
  src/ir_lowerer/IrLowererInlineParamHelpers.cpp
  src/ir_lowerer/IrLowererInlineStructArgHelpers.cpp
  src/ir_lowerer/IrLowererLower.cpp
  src/ir_lowerer/IrLowererLowerEffects.cpp
  src/ir_lowerer/IrLowererLowerEmitExprCollectionHelpers.cpp
  src/ir_lowerer/IrLowererLowerInlineCalls.cpp
  src/ir_lowerer/IrLowererLowerEmitExprTryHelpers.cpp
  src/ir_lowerer/IrLowererLowerSumHelpers.cpp
  src/ir_lowerer/IrLowererLowerSumHelpersConstructEmit.cpp
  src/ir_lowerer/IrLowererLowerSumHelpersPickAndDiagnostics.cpp
  src/ir_lowerer/IrLowererLowerSumHelpersPickStatement.cpp
  src/ir_lowerer/IrLowererLowerStatementsExprHelpers.cpp
  src/ir_lowerer/IrLowererLowerEmitExprPrintArg.cpp
  src/ir_lowerer/IrLowererLowerEmitExprTailDispatchHelpers.cpp
  src/ir_lowerer/IrLowererGpuEffects.cpp
  src/ir_lowerer/IrLowererNativeEffects.cpp
  src/ir_lowerer/IrLowererVmEffects.cpp
  src/ir_lowerer/IrLowererLowerEntrySetup.cpp
  src/ir_lowerer/IrLowererLowerExprEmitSetup.cpp
  src/ir_lowerer/IrLowererLowerImportsStructsSetup.cpp
  src/ir_lowerer/IrLowererLowerInferenceArrayKindSetup.cpp
  src/ir_lowerer/IrLowererLowerInferenceBaseKindHelpers.cpp
  src/ir_lowerer/IrLowererLowerInferenceCallReturnSetup.cpp
  src/ir_lowerer/IrLowererLowerInferenceDispatchSetup.cpp
  src/ir_lowerer/IrLowererLowerInferenceFallbackSetup.cpp
  src/ir_lowerer/IrLowererLowerInferenceReturnInfoHelpers.cpp
  src/ir_lowerer/IrLowererLowerInferenceSetup.cpp
  src/ir_lowerer/IrLowererLowerInlineCallActiveContextStep.cpp
  src/ir_lowerer/IrLowererLowerInlineCallCleanupStep.cpp
  src/ir_lowerer/IrLowererLowerInlineCallContextSetupStep.cpp
  src/ir_lowerer/IrLowererLowerInlineCallGpuLocalsStep.cpp
  src/ir_lowerer/IrLowererLowerInlineCallReturnValueStep.cpp
  src/ir_lowerer/IrLowererLowerInlineCallStatementStep.cpp
  src/ir_lowerer/IrLowererLowerLocalsSetup.cpp
  src/ir_lowerer/IrLowererLowerReturnCallsSetup.cpp
  src/ir_lowerer/IrLowererLowerReturnEmitStage.cpp
  src/ir_lowerer/IrLowererLowerSetupStage.cpp
  src/ir_lowerer/IrLowererLowerStatementsCallsStage.cpp
  src/ir_lowerer/IrLowererLowerStatementsCallsStep.cpp
  src/ir_lowerer/IrLowererLowerStatementsEntryExecutionStep.cpp
  src/ir_lowerer/IrLowererLowerStatementsEntryStatementStep.cpp
  src/ir_lowerer/IrLowererLowerStatementsFunctionTableStep.cpp
  src/ir_lowerer/IrLowererLowerStatementsSourceMapStep.cpp
  src/ir_lowerer/IrLowererErrorLocator.cpp
  src/ir_lowerer/IrLowererOnErrorHelpers.cpp
  src/ir_lowerer/IrLowererOperatorArithmeticHelpers.cpp
  src/ir_lowerer/IrLowererOperatorArcHyperbolicHelpers.cpp
  src/ir_lowerer/IrLowererKeyValueConstructorRewrite.cpp
  src/ir_lowerer/IrLowererMathEmitter.cpp
  src/ir_lowerer/IrLowererMathAtan2.cpp
  src/ir_lowerer/IrLowererOperatorAngleTrigHelpers.cpp
  src/ir_lowerer/IrLowererOperatorExpLogHyperbolicHelpers.cpp
  src/ir_lowerer/IrLowererOperatorClampMinMaxTrigHelpers.cpp
  src/ir_lowerer/IrLowererOperatorComparisonHelpers.cpp
  src/ir_lowerer/IrLowererOperatorConversionsAndCallsControlHelpers.cpp
  src/ir_lowerer/IrLowererOperatorCollectionMutationHelpers.cpp
  src/ir_lowerer/IrLowererOperatorConversionsAndCallsHelpers.cpp
  src/ir_lowerer/IrLowererOperatorMemoryPointerHelpers.cpp
  src/ir_lowerer/IrLowererPointeeRecordPaths.cpp
  src/ir_lowerer/IrLowererOperatorPowAbsSignHelpers.cpp
  src/ir_lowerer/IrLowererOperatorSaturateRoundingRootsHelpers.cpp
  src/ir_lowerer/IrLowererEntryResultExit.cpp
  src/ir_lowerer/IrLowererLibraryRoots.cpp
  src/ir_lowerer/IrLowererRecursionAnalysis.cpp
  src/ir_lowerer/IrLowererPackedErrorTypes.cpp
  src/ir_lowerer/IrLowererCollectionRecordShapes.cpp
  src/ir_lowerer/IrLowererRealCallBlockerText.cpp
  src/ir_lowerer/IrLowererRealCallParameterTypes.cpp
  src/ir_lowerer/IrLowererInlineReport.cpp
  src/ir_lowerer/IrLowererInlineExpansionCounter.cpp
  src/ir_lowerer/IrLowererStringParameterUse.cpp
  src/ir_lowerer/IrLowererStringResultUse.cpp
  src/ir_lowerer/IrLowererScalarCallBlocker.cpp
  src/ir_lowerer/IrLowererDefinitionPathIndex.cpp
  src/ir_lowerer/IrLowererTaskSpawn.cpp
  src/ir_lowerer/IrLowererFunctionAddress.cpp
  src/ir_lowerer/IrLowererReturnShapes.cpp
  src/ir_lowerer/IrLowererRequirementContractHelpers.cpp
  src/ir_lowerer/IrLowererReturnInferenceHelpers.cpp
  src/ir_lowerer/IrLowererResultMetadataHelpers.cpp
  src/ir_lowerer/IrLowererResultHelpers.cpp
  src/ir_lowerer/IrLowererPackedResultHelpers.cpp
  src/ir_lowerer/IrLowererResultWhyHelpers.cpp
  src/ir_lowerer/IrLowererRuntimeErrorHelpers.cpp
  src/ir_lowerer/IrLowererSetupInferenceHelpers.cpp
  src/ir_lowerer/IrLowererSetupInferenceReturnKinds.cpp
  src/ir_lowerer/IrLowererSetupLocalsHelpers.cpp
  src/ir_lowerer/IrLowererSetupMathHelpers.cpp
  src/ir_lowerer/IrLowererSetupTypeDeclaredCollectionInference.cpp
  src/ir_lowerer/IrLowererSetupTypeCollectionHelpers.cpp
  src/ir_lowerer/IrLowererMethodFamilyResolution.cpp
  src/ir_lowerer/IrLowererSetupTypeMethodCallResolution.cpp
  src/ir_lowerer/IrLowererSetupTypeMethodTargetHelpers.cpp
  src/ir_lowerer/IrLowererSetupTypeReceiverTargetHelpers.cpp
  src/ir_lowerer/IrLowererSetupTypeHelpers.cpp
  src/ir_lowerer/IrLowererSetupTypeReturnKindHelpers.cpp
  src/ir_lowerer/IrLowererSetupTypeStructPathHelpers.cpp
  src/ir_lowerer/IrLowererStatementBindingStatementEmit.cpp
  src/ir_lowerer/IrLowererStatementBindingHelpers.cpp
  src/ir_lowerer/IrLowererStatementBindingTypeMetadata.cpp
  src/ir_lowerer/IrLowererStatementCallEmission.cpp
  src/ir_lowerer/IrLowererStatementCallHelpers.cpp
  src/ir_lowerer/IrLowererLocalDebugNames.cpp
  src/ir_lowerer/IrLowererStringCallHelpers.cpp
  src/ir_lowerer/IrLowererStringPushMarks.cpp
  src/ir_lowerer/IrLowererStringLiteralHelpers.cpp
  src/ir_lowerer/IrLowererStructFieldBindingHelpers.cpp
  src/ir_lowerer/IrLowererStructLayoutHelpers.cpp
  src/ir_lowerer/IrLowererStructSlotLayoutHelpers.cpp
  src/ir_lowerer/IrLowererStructReturnPathHelpers.cpp
  src/ir_lowerer/IrLowererStructTypeHelpers.cpp
  src/ir_lowerer/IrLowererTemplateTypeParseHelpers.cpp
  src/ir_lowerer/IrLowererUninitializedSetupBuilders.cpp
  src/ir_lowerer/IrLowererUninitializedStructInference.cpp
  src/ir_lowerer/IrLowererUninitializedTypeHelpers.cpp
)

set(PRIMESTRUCT_CODEGEN_SOURCES
  src/support/ExternalTooling.cpp
  src/support/CppPrecompiledHeader.cpp
  src/backend/IrToCppEmitter.cpp
  src/backend/IrToOptCppEmitter.cpp
  src/backend/IrToCppHostImports.cpp
  src/backend/IrToCppEmitterInstructionEmitter.cpp
  src/backend/IrToCppEmitterIndirect.cpp
  src/backend/IrToCppEmitterPrintAndFileEmitter.cpp
  src/backend/IrToGlslEmitter.cpp
  src/backend/IrToGlslEmitterFunctionEmitter.cpp
  src/native_emitter/NativeEmitterHelpers.cpp
  src/native_emitter/NativeEmitterMachO.cpp
  src/native_emitter/NativeEmitterElf.cpp
  src/native_emitter/NativeEmitterEmit.cpp
  src/native_emitter/NativeEmitterTestingEncodings.cpp
  src/native_emitter/NativeEmitterFunctionEmit.cpp
  src/native_emitter/NativeEmitterRegAlloc.cpp
  src/wasm_emitter/WasmEmitter.cpp
  src/wasm_emitter/WasmEmitterControlFlow.cpp
  src/wasm_emitter/WasmEmitterShortCircuit.cpp
  src/wasm_emitter/WasmEmitterDivisionFault.cpp
  src/wasm_emitter/WasmEmitterFileErrno.cpp
  src/wasm_emitter/WasmEmitterFma.cpp
  src/wasm_emitter/WasmEmitterFloatBig.cpp
  src/wasm_emitter/WasmEmitterFloatFormat.cpp
  src/wasm_emitter/WasmEmitterFloatHelpers.cpp
  src/wasm_emitter/WasmEmitterFloatParse.cpp
  src/wasm_emitter/WasmEmitterIndirect.cpp
  src/wasm_emitter/WasmEmitterSync.cpp
  src/wasm_emitter/WasmEmitterFunctionBodies.cpp
  src/wasm_emitter/WasmEmitterMemory.cpp
  src/wasm_emitter/WasmEmitterHeap.cpp
  src/wasm_emitter/WasmEmitterByteHeap.cpp
  src/wasm_emitter/WasmEmitterTextHeap.cpp
  src/wasm_emitter/WasmEmitterTextMeta.cpp
  src/wasm_emitter/WasmEmitterTextLarge.cpp
  src/wasm_emitter/WasmEmitterTextArena.cpp
  src/wasm_emitter/WasmEmitterTextOps.cpp
  src/wasm_emitter/WasmEmitterTextHost.cpp
  src/wasm_emitter/WasmEmitterHeapRegions.cpp
  src/wasm_emitter/WasmEmitterIo.cpp
  src/wasm_emitter/WasmEmitterModule.cpp
  src/wasm_emitter/WasmEmitterParameterLocals.cpp
  src/wasm_emitter/WasmEmitterStringBytes.cpp
  src/wasm_emitter/WasmEmitterRuntimeContext.cpp
  src/wasm_emitter/WasmEmitterSections.cpp
  src/wasm_emitter/WasmEmitterTypes.cpp
  src/wasm_emitter/WasmEmitterWasiHelpers.cpp
)

set(PRIMESTRUCT_RUNTIME_SOURCES
  src/runtime/Vm.cpp
  src/runtime/VmNativeJitHost.cpp
  src/runtime/VmHost.cpp
  src/runtime/VmDebugHelpers.cpp
  src/runtime/VmDebugSession.cpp
  src/runtime/VmDebugSessionInstruction.cpp
  src/runtime/VmDebugSessionSetup.cpp
  src/runtime/VmControlFlowOpcodeShared.cpp
  src/runtime/VmExecution.cpp
  src/runtime/VmExecutionKernel.cpp
  src/runtime/VmTaskScheduler.cpp
  src/runtime/VmThreadedTasks.cpp
  src/runtime/VmThreadedSync.cpp
  src/runtime/VmSyncLog.cpp
  src/runtime/VmFastKernel.cpp
  src/runtime/VmFastKernelPrepare.cpp
  src/runtime/VmHeapHelpers.cpp
  src/runtime/VmIoHelpers.cpp
  src/runtime/VmDebugAdapter.cpp
  src/runtime/VmStateSnapshot.cpp
  src/runtime/VmHeapOwners.cpp
  src/runtime/VmDebugDap.cpp
  src/runtime/VmDebugDapProtocol.cpp
)

set(PRIMESTRUCT_BACKEND_REGISTRY_SOURCES
  src/ir/IrBackends.cpp
)

# The compiler build id of a library archive is a hash of the compiler's own sources (the front end, IR, lowering,
# runtime and support code, not the executables, the UI or the embed API), so `primec`, an embed host and a test binary
# built from one tree agree on which archives they can load. tools/compiler_source_id.cpp hashes the files listed here
# and writes the literal that src/support/CompilerSourceId.cpp compiles in; a changed source regenerates it.
file(GLOB_RECURSE PRIMESTRUCT_SOURCE_ID_FILES CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}"
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*"
  "${CMAKE_CURRENT_SOURCE_DIR}/include/primec/*")
list(FILTER PRIMESTRUCT_SOURCE_ID_FILES EXCLUDE REGEX
  "^(src/(bin|embed|ui)/|include/primec/(embed|ui|testing)/)|\\.DS_Store$|^src/loc\\.sh$")
list(SORT PRIMESTRUCT_SOURCE_ID_FILES)
set(PRIMESTRUCT_SOURCE_ID_DEPENDS ${PRIMESTRUCT_SOURCE_ID_FILES})
list(TRANSFORM PRIMESTRUCT_SOURCE_ID_DEPENDS PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
string(REPLACE ";" "\n" PRIMESTRUCT_SOURCE_ID_LIST_TEXT "${PRIMESTRUCT_SOURCE_ID_FILES}")
set(PRIMESTRUCT_SOURCE_ID_LIST "${CMAKE_BINARY_DIR}/compiler_source_files.txt")
set(PRIMESTRUCT_SOURCE_ID_INC "${CMAKE_BINARY_DIR}/generated/CompilerSourceId.inc")
file(CONFIGURE OUTPUT "${PRIMESTRUCT_SOURCE_ID_LIST}" CONTENT "${PRIMESTRUCT_SOURCE_ID_LIST_TEXT}\n" @ONLY)
add_executable(compiler_source_id tools/compiler_source_id.cpp src/support/Sha256.cpp)
target_include_directories(compiler_source_id PRIVATE include)
primestructEnableWarnings(compiler_source_id)
add_custom_command(
  OUTPUT "${PRIMESTRUCT_SOURCE_ID_INC}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/generated"
  COMMAND compiler_source_id "${CMAKE_CURRENT_SOURCE_DIR}" "${PRIMESTRUCT_SOURCE_ID_LIST}"
          "${PRIMESTRUCT_SOURCE_ID_INC}"
  DEPENDS compiler_source_id "${PRIMESTRUCT_SOURCE_ID_LIST}" ${PRIMESTRUCT_SOURCE_ID_DEPENDS}
  COMMENT "Hashing the compiler sources")
add_custom_target(primec_compiler_source_id DEPENDS "${PRIMESTRUCT_SOURCE_ID_INC}")
set_source_files_properties(src/support/CompilerSourceId.cpp PROPERTIES
  OBJECT_DEPENDS "${PRIMESTRUCT_SOURCE_ID_INC}")

add_library(primec_support_lib ${PRIMESTRUCT_SUPPORT_SOURCES})
target_include_directories(primec_support_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_include_directories(primec_support_lib PRIVATE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(primec_support_lib primec_compiler_source_id)
if(PRIMESTRUCT_EMBED_NO_PROCESS)
  target_compile_definitions(primec_support_lib PUBLIC PRIMESTRUCT_NO_PROCESS=1)
endif()
primestructEnableWarnings(primec_support_lib)

add_library(primec_frontend_lib ${PRIMESTRUCT_FRONTEND_SOURCES})
target_include_directories(primec_frontend_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_frontend_lib PUBLIC primec_support_lib)
primestructEnableWarnings(primec_frontend_lib)

# TODO-5352: SemanticsValidator.h (and the standard headers it pulls in) is
# about a third of the compile time of each of the ~120 translation units that
# include it. Precompile it for exactly those units; every other frontend unit
# skips the precompiled header. Detected from the sources so a new unit that
# includes the header is picked up without editing this block.
if(PRIMESTRUCT_SEMANTICS_PCH)
  # With the precompiled header GCC 13 changes inlining enough to report
  # -Warray-bounds/-Wstringop-overflow false positives inside std::string operator+ chains (the
  # memcpy "bounds" are the temporaries' own SSO buffers); the same code builds
  # clean without the PCH. Scoped to this library and GCC only.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(primec_frontend_lib PRIVATE -Wno-array-bounds -Wno-stringop-overflow)
  endif()
  target_precompile_headers(primec_frontend_lib PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/semantics/SemanticsPch.h")
  foreach(_primestruct_frontend_source IN LISTS PRIMESTRUCT_FRONTEND_SOURCES)
    file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/${_primestruct_frontend_source}"
         _primestruct_includes_validator
         REGEX "^#include \"SemanticsValidator\\.h\"")
    if(NOT _primestruct_includes_validator)
      set_source_files_properties("${_primestruct_frontend_source}"
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
  endforeach()
endif()

# IR container pieces a runtime-only host needs: bytecode (de)serialization and
# VM-target validation. Deliberately free of parser/semantics/lowerer code.
add_library(primec_ir_core_lib src/ir/IrCfg.cpp src/ir/IrLinkFiles.cpp src/ir/IrLinker.cpp src/ir/IrLocalEscape.cpp src/ir/IrModulePrinter.cpp src/ir/IrSerializer.cpp src/ir/IrValidation.cpp
            src/ir/IrVirtualRegisterLowering.cpp)
target_include_directories(primec_ir_core_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ir_core_lib PUBLIC primec_support_lib)
primestructEnableWarnings(primec_ir_core_lib)

add_library(primec_runtime_lib ${PRIMESTRUCT_RUNTIME_SOURCES})
target_include_directories(primec_runtime_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_runtime_lib PUBLIC primec_ir_core_lib primec_support_lib)
primestructEnableWarnings(primec_runtime_lib)

add_library(primec_backend_emitters_lib ${PRIMESTRUCT_CODEGEN_SOURCES})
# The optexe and optimized exe compiles keep a precompiled header of the runtime's standard headers here, built on
# first use (src/support/CppPrecompiledHeader.h); it is inside the build directory, never outside the checkout.
target_compile_definitions(primec_backend_emitters_lib PRIVATE
  "PRIMEC_OPTEXE_PCH_DIR=\"${CMAKE_BINARY_DIR}/optexe-pch\"")
target_include_directories(primec_backend_emitters_lib PUBLIC include)
target_link_libraries(primec_backend_emitters_lib PUBLIC primec_ir_core_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_backend_emitters_lib)

# The VM's native execution tier: the native emitter's in-process images run against the
# runtime's handlers (VmNativeJitHost).
add_library(primec_native_jit_lib src/native_emitter/NativeJit.cpp)
target_include_directories(primec_native_jit_lib PUBLIC include)
target_link_libraries(primec_native_jit_lib PUBLIC primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_native_jit_lib)

add_library(primec_codegen_lib INTERFACE)
target_include_directories(primec_codegen_lib INTERFACE include)
target_link_libraries(primec_codegen_lib INTERFACE primec_backend_emitters_lib)

add_library(primec_ir_lib ${PRIMESTRUCT_IR_SOURCES})
target_include_directories(primec_ir_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ir_lib PUBLIC primec_ir_core_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_ir_lib)

# Embedding (TODO-5337/5342). The runtime-only library runs precompiled
# bytecode and links only the VM plus IR (de)serialization/validation - no
# parser, semantics, or lowerer - which is the iOS-friendly path.
add_library(primec_embed_runtime_lib src/embed/Script.cpp)
target_include_directories(primec_embed_runtime_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_embed_runtime_lib PUBLIC primec_runtime_lib primec_ir_core_lib)
primestructEnableWarnings(primec_embed_runtime_lib)

# Full embedding facade: also compiles source text/files.
add_library(primec_embed_lib src/embed/ScriptEngine.cpp)
target_include_directories(primec_embed_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_embed_lib PUBLIC primec_embed_runtime_lib primec_ir_lib)
# Where ScriptEngine looks for the stdlib when the caller does not say: the
# installed copy first, then the source tree this library was built from.
target_compile_definitions(primec_embed_lib PRIVATE
  PRIMESTRUCT_EMBED_INSTALLED_STDLIB_DIR="${CMAKE_INSTALL_PREFIX}/share/primestruct/stdlib"
  PRIMESTRUCT_EMBED_SOURCE_STDLIB_DIR="${CMAKE_CURRENT_SOURCE_DIR}/stdlib")
primestructEnableWarnings(primec_embed_lib)

# Native UI (TODO-5528, docs/NativeUiPlan.md): the C ABI header lives in
# include/primec/ui; this library holds the headless backend that implements
# it in memory and the bindings that expose every ABI function to a
# ScriptEngine under its [host] name. Platform backends come later.
add_library(primec_ui_bindings_lib src/ui/NativeUiBindings.cpp)
target_include_directories(primec_ui_bindings_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ui_bindings_lib PUBLIC primec_embed_runtime_lib)
primestructEnableWarnings(primec_ui_bindings_lib)

# Syntax highlighting lexers; the backends implement
# ps_ui_text_view_highlight with them on top of the public style calls.
# Text helpers every UI backend shares: syntax highlighting and the markdown preview's HTML.
add_library(primec_ui_highlight_lib STATIC src/ui/SyntaxHighlight.cpp src/ui/Markdown.cpp src/ui/FolderTree.cpp src/ui/ProjectEntry.cpp
  src/ui/MarkdownEdit.cpp src/ui/MarkdownPatch.cpp src/ui/MarkdownTable.cpp src/ui/ScriptProcess.cpp src/ui/ProcessHost.cpp
  src/ui/ProcessProgram.cpp)
# Where a program a UI backend starts by name is found in a development tree (include/primec/ui/ProcessProgram.h).
target_compile_definitions(primec_ui_highlight_lib PRIVATE PRIMESTRUCT_PROCESS_BUILD_DIR="${CMAKE_BINARY_DIR}")
target_include_directories(primec_ui_highlight_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ui_highlight_lib PUBLIC ${CMAKE_DL_LIBS})
primestructEnableWarnings(primec_ui_highlight_lib)

add_library(primec_ui_headless_lib src/ui/headless/NativeUiHeadless.cpp
                                  src/ui/headless/NativeUiHeadlessControl.cpp
                                  src/ui/headless/NativeUiHeadlessControls.cpp
                                  src/ui/headless/NativeUiHeadlessToolbar.cpp
                                  src/ui/headless/NativeUiHeadlessScript.cpp
                                  src/ui/headless/NativeUiHeadlessTree.cpp
                                  src/ui/headless/NativeUiHeadlessDisplay.cpp
                                  src/ui/headless/NativeUiHeadlessProcess.cpp
                                  src/ui/headless/NativeUiHeadlessInput.cpp)
target_include_directories(primec_ui_headless_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ui_headless_lib PUBLIC primec_ui_highlight_lib)
primestructEnableWarnings(primec_ui_headless_lib)

# Bindings plus the headless backend: what tests and the headless runner link.
add_library(primec_ui_lib INTERFACE)
target_link_libraries(primec_ui_lib INTERFACE primec_ui_bindings_lib primec_ui_headless_lib)

# macOS AppKit backend and the `primestruct_app` runners (TODO-5531). Off by
# default elsewhere, so non-Apple hosts never see Objective-C++.
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_primestruct_native_ui_default ON)
else()
  set(_primestruct_native_ui_default OFF)
endif()
option(PRIMESTRUCT_BUILD_NATIVE_UI "Build the platform native UI backend and runner" ${_primestruct_native_ui_default})
if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  # Run (docs/NativeUiPlan.md section 18) starts PrimeScriptRunner (the `primestruct_app` development runner in its
  # `--script-host` mode) as a child process; the loader falls back to the build tree's copy, so tests find it without a
  # bundle.
  target_compile_definitions(primec_ui_highlight_lib PRIVATE
    PRIMESTRUCT_SCRIPT_RUNNER_BUILD_PATH="${CMAKE_BINARY_DIR}/primestruct_app")
  # Compile Objective-C++ with the compiler that builds the C++ code instead of
  # whatever CXX the environment holds.
  if(NOT CMAKE_OBJCXX_COMPILER AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(CMAKE_OBJCXX_COMPILER "${CMAKE_CXX_COMPILER}")
  endif()
  enable_language(OBJCXX)
  add_library(primec_ui_appkit_lib STATIC src/ui/appkit/NativeUiAppKit.mm src/ui/appkit/NativeUiAppKitFolderWatch.mm
                                       src/ui/appkit/NativeUiAppKitTree.mm
                                       src/ui/appkit/NativeUiAppKitMemoryReport.mm
                                       src/ui/appkit/NativeUiAppKitPreviewPage.mm
                                       src/ui/appkit/NativeUiAppKitDisplay.mm)
  set_target_properties(primec_ui_appkit_lib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_compile_options(primec_ui_appkit_lib PRIVATE -fobjc-arc)
  target_include_directories(primec_ui_appkit_lib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(primec_ui_appkit_lib PUBLIC primec_ui_highlight_lib "-framework AppKit" "-framework Foundation"
                        "-framework CoreServices" "-framework UniformTypeIdentifiers")

  # The same backend as a dynamic library, for programs compiled by `primec --emit=native` (which has no
  # linker): the executable loads it and binds its `ps_ui_*` host functions at launch.
  add_library(primec_ui_appkit_dylib SHARED src/ui/appkit/NativeUiAppKit.mm src/ui/appkit/NativeUiAppKitFolderWatch.mm
                                       src/ui/appkit/NativeUiAppKitTree.mm
                                       src/ui/appkit/NativeUiAppKitMemoryReport.mm
                                       src/ui/appkit/NativeUiAppKitPreviewPage.mm
                                       src/ui/appkit/NativeUiAppKitDisplay.mm)
  set_target_properties(primec_ui_appkit_dylib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON
                                                          OUTPUT_NAME ps_ui_appkit)
  target_compile_options(primec_ui_appkit_dylib PRIVATE -fobjc-arc)
  target_include_directories(primec_ui_appkit_dylib PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(primec_ui_appkit_dylib PRIVATE primec_ui_highlight_lib "-framework AppKit"
                                                       "-framework Foundation" "-framework CoreServices" "-framework UniformTypeIdentifiers")

  # Development runner: compiles .prime at launch, or runs .psir bytecode.
  add_executable(primestruct_app tools/primestruct_app/main.cpp)
  target_link_libraries(primestruct_app PRIVATE primec_ui_bindings_lib primec_ui_appkit_lib primec_embed_lib)
  # The folder watch of the AppKit backend (TODO-6334) against the real FSEvents, with no window
  # (tests/fixtures/ui/folder_watch_probe.cpp, PrimeStruct_native_ui_appkit_folder_watch).
  add_executable(native_ui_folder_watch_probe tests/fixtures/ui/folder_watch_probe.cpp)
  target_link_libraries(native_ui_folder_watch_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_folder_watch_probe PRIVATE ${CMAKE_SOURCE_DIR}/include)
  primestructEnableWarnings(native_ui_folder_watch_probe)
  # The child processes of the AppKit backend (TODO-6382) against real programs, with no window
  # (tests/fixtures/ui/process_probe.cpp, PrimeStruct_native_ui_appkit_process).
  add_executable(native_ui_process_probe tests/fixtures/ui/process_probe.cpp)
  target_link_libraries(native_ui_process_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_process_probe PRIVATE ${CMAKE_SOURCE_DIR}/include)
  primestructEnableWarnings(native_ui_process_probe)
  # The folder tree of the AppKit backend (TODO-6341) against the real NSOutlineView, with no window on screen
  # (tests/fixtures/ui/tree_probe.cpp, PrimeStruct_native_ui_appkit_tree).
  add_executable(native_ui_tree_probe tests/fixtures/ui/tree_probe.cpp)
  target_link_libraries(native_ui_tree_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_tree_probe PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/src/ui/appkit)
  primestructEnableWarnings(native_ui_tree_probe)
  # The first visible line of the AppKit text view against the real NSTextView, with no window on screen
  # (tests/fixtures/ui/text_scroll_probe.cpp, PrimeStruct_native_ui_appkit_text_scroll).
  add_executable(native_ui_text_scroll_probe tests/fixtures/ui/text_scroll_probe.cpp)
  target_link_libraries(native_ui_text_scroll_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_text_scroll_probe PRIVATE ${CMAKE_SOURCE_DIR}/include)
  primestructEnableWarnings(native_ui_text_scroll_probe)
  # Bundle runner: bytecode only, no compiler linked.
  add_executable(primestruct_app_runtime tools/primestruct_app/main.cpp)
  target_compile_definitions(primestruct_app_runtime PRIVATE PRIMESTRUCT_APP_RUNTIME_ONLY)
  target_link_libraries(primestruct_app_runtime PRIVATE primec_ui_bindings_lib primec_ui_appkit_lib
                                                        primec_embed_runtime_lib)
endif()

# Development runner: compiles a program and runs it on the headless native UI
# backend with scripted user actions (see its header comment).
add_executable(native_ui_headless_runner tools/native_ui_headless_runner/main.cpp)
target_link_libraries(native_ui_headless_runner PRIVATE primec_ui_lib primec_embed_lib)
# The pointer and key options replay entries of tests/fixtures/host_calls/scenario.h.
target_include_directories(native_ui_headless_runner PRIVATE ${CMAKE_SOURCE_DIR})
primestructEnableWarnings(native_ui_headless_runner)

# Install rules + CMake package so a host project can
#   find_package(PrimeStruct REQUIRED)
#   target_link_libraries(host PRIVATE PrimeStruct::embed)         # compile + run
#   target_link_libraries(host PRIVATE PrimeStruct::embed_runtime) # bytecode only
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
install(TARGETS primec_support_lib primec_frontend_lib primec_ir_core_lib primec_ir_lib
                primec_runtime_lib primec_embed_runtime_lib primec_embed_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/primec/embed DESTINATION include/primec FILES_MATCHING PATTERN "*.h")
install(DIRECTORY stdlib/ DESTINATION share/primestruct/stdlib)
install(EXPORT PrimeStructTargets
        NAMESPACE PrimeStruct::
        FILE PrimeStructTargets.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PrimeStruct)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/PrimeStructConfig.cmake" [=[
include("${CMAKE_CURRENT_LIST_DIR}/PrimeStructTargets.cmake")
if(NOT TARGET PrimeStruct::embed)
  add_library(PrimeStruct::embed INTERFACE IMPORTED)
  set_target_properties(PrimeStruct::embed PROPERTIES INTERFACE_LINK_LIBRARIES PrimeStruct::primec_embed_lib)
endif()
if(NOT TARGET PrimeStruct::embed_runtime)
  add_library(PrimeStruct::embed_runtime INTERFACE IMPORTED)
  set_target_properties(PrimeStruct::embed_runtime PROPERTIES INTERFACE_LINK_LIBRARIES PrimeStruct::primec_embed_runtime_lib)
endif()
]=])
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/PrimeStructConfig.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PrimeStruct)

add_library(primec_backend_registry_lib ${PRIMESTRUCT_BACKEND_REGISTRY_SOURCES})
target_include_directories(primec_backend_registry_lib PUBLIC include)
target_link_libraries(primec_backend_registry_lib PRIVATE primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_backend_registry_lib)

add_library(primec_backend_lib INTERFACE)
target_include_directories(primec_backend_lib INTERFACE include)
target_link_libraries(primec_backend_lib INTERFACE primec_backend_registry_lib primec_ir_lib)

add_library(primec_lib INTERFACE)
target_include_directories(primec_lib INTERFACE include)
target_link_libraries(primec_lib INTERFACE primec_backend_lib primec_frontend_lib primec_support_lib)

if(NOT PRIMESTRUCT_EMBED_ONLY)
# The function steps of `primec build` (src/pipeline/BuildFunctionStepEmbed.cpp, TODO-5919) compile and run a PrimeStruct
# file in the process with the embedding library, which sits above the IR library that holds the build runner.
add_library(primec_build_function_steps_lib src/pipeline/BuildFunctionStepEmbed.cpp)
target_include_directories(primec_build_function_steps_lib PUBLIC include)
target_link_libraries(primec_build_function_steps_lib PUBLIC primec_embed_lib primec_ir_lib)
primestructEnableWarnings(primec_build_function_steps_lib)

add_executable(primec src/bin/main.cpp)
target_link_libraries(primec PRIVATE primec_backend_registry_lib primec_ir_lib primec_build_function_steps_lib)
if(PRIMESTRUCT_MIMALLOC_LINKED)
  target_link_libraries(primec PRIVATE mimalloc)
endif()
primestructEnableWarnings(primec)
# The compiler build id of a library is the linker's identifier (src/support/ExecutableBuildId.cpp). Apple's linker
# writes LC_UUID by default; GNU ld and lld need --build-id. Without one the id falls back to the hash of the file.
if(NOT APPLE AND NOT WIN32)
  target_link_options(primec PRIVATE -Wl,--build-id)
endif()

# Standalone generator for TODO-5224's per-module stdlib symbol manifests -
# see docs/LibrarySymbolManifestLazyImports.md. Only needs the frontend
# (Lexer/Parser/Ast/AstPrinter), not the full compile pipeline.
add_executable(generate_stdlib_manifest tools/generate_stdlib_manifest.cpp)
target_link_libraries(generate_stdlib_manifest PRIVATE primec_frontend_lib)
primestructEnableWarnings(generate_stdlib_manifest)

# Precompiled header for primec's own generated-C++ ("--emit=exe") output.
# See src/backend/GeneratedCppRuntimePreamble.h and ExternalTooling.cpp - this lets
# the clang++ invocation that compiles each generated program skip
# re-parsing/re-instantiating the same handful of standard-library headers
# every time (measured ~3.5x wall-clock reduction on the clang step for a
# trivial generated program; see TODO-4736 in docs/todo.md).
find_program(PRIMESTRUCT_CLANGXX_FOR_PCH clang++)
if(PRIMESTRUCT_CLANGXX_FOR_PCH)
  set(PRIMESTRUCT_GENERATED_CPP_PCH "${CMAKE_BINARY_DIR}/generated_cpp_runtime_preamble.h.pch")
  # A precompiled header is only valid for the compiler that built it. The stamp holds that compiler's version
  # text and is rewritten only when the text changes, so a build after a toolchain change makes the header again.
  set(PRIMESTRUCT_GENERATED_CPP_PCH_STAMP "${CMAKE_BINARY_DIR}/generated_cpp_pch_compiler.stamp")
  add_custom_target(primec_generated_cpp_pch_stamp
    COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=${PRIMESTRUCT_CLANGXX_FOR_PCH}"
            "-DSTAMP=${PRIMESTRUCT_GENERATED_CPP_PCH_STAMP}"
            -P "${CMAKE_SOURCE_DIR}/cmake/WriteCompilerStamp.cmake"
    BYPRODUCTS "${PRIMESTRUCT_GENERATED_CPP_PCH_STAMP}"
    COMMENT "Checking the compiler version of the generated-C++ precompiled header")
  add_custom_command(
    OUTPUT "${PRIMESTRUCT_GENERATED_CPP_PCH}"
    COMMAND "${PRIMESTRUCT_CLANGXX_FOR_PCH}" -std=c++${CMAKE_CXX_STANDARD}
            -x c++-header "${CMAKE_SOURCE_DIR}/src/backend/GeneratedCppRuntimePreamble.h"
            -o "${PRIMESTRUCT_GENERATED_CPP_PCH}"
    DEPENDS "${CMAKE_SOURCE_DIR}/src/backend/GeneratedCppRuntimePreamble.h"
            "${PRIMESTRUCT_GENERATED_CPP_PCH_STAMP}"
    COMMENT "Precompiling generated-C++ runtime preamble header")
  add_custom_target(primec_generated_cpp_pch DEPENDS "${PRIMESTRUCT_GENERATED_CPP_PCH}")
  add_dependencies(primec_generated_cpp_pch primec_generated_cpp_pch_stamp)
  add_dependencies(primec primec_generated_cpp_pch)
  target_compile_definitions(primec_backend_emitters_lib PRIVATE
    "PRIMEC_GENERATED_CPP_PCH_PATH=\"${PRIMESTRUCT_GENERATED_CPP_PCH}\"")
else()
  message(STATUS "clang++ not found - primec will compile generated C++ without a precompiled preamble header")
endif()

add_executable(primevm src/bin/primevm_main.cpp)
target_link_libraries(primevm PRIVATE primec_ir_lib primec_runtime_lib primec_native_jit_lib)
if(PRIMESTRUCT_MIMALLOC_LINKED)
  target_link_libraries(primevm PRIVATE mimalloc)
endif()
primestructEnableWarnings(primevm)
endif()

if(PRIMESTRUCT_BUILD_TESTS)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  enable_testing()

  # primestructWatchedCommand(<out var> <timeout> <command...>) sets <out var> to the command behind the test watchdog
  # (docs/TestWatchdog.md, scripts/test_watchdog.py): the entry is killed, with the last beat in the message, when it
  # makes no progress for PRIMESTRUCT_TEST_SILENCE_SECONDS, and at a hard cap a few seconds under the entry's CTest
  # TIMEOUT, which stays as it was. PRIMESTRUCT_TEST_WATCHDOG=OFF registers the plain command (for a debugger).
  option(PRIMESTRUCT_TEST_WATCHDOG "Run wrapped CTest entries behind scripts/test_watchdog.py" ON)
  set(PRIMESTRUCT_TEST_SILENCE_SECONDS 180 CACHE STRING "Seconds without a beat or output before the watchdog kills a test")
  # primestructDoctestTimeout(<out var> <timeout>) is the CTest TIMEOUT of a doctest entry. A doctest binary beats at
  # every case and the compile-run helpers beat at every command, so behind the watchdog a hang is caught by the silence
  # limit and the hard cap is only the backstop for a test that beats forever. A cap of 25 to 55 s (the 30 and 60 s
  # entries) governed instead: a gate at load 100 stretched a shard that takes 0.1 to 1.3 s alone past it while it was
  # still beating. So a watched doctest entry never has less than PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS.
  set(PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS 300 CACHE STRING "Smallest CTest TIMEOUT of a watched doctest entry")
  function(primestructDoctestTimeout outVar timeout)
    if(PRIMESTRUCT_TEST_WATCHDOG AND timeout LESS PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS)
      set(${outVar} ${PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS} PARENT_SCOPE)
    else()
      set(${outVar} ${timeout} PARENT_SCOPE)
    endif()
  endfunction()

  function(primestructWatchedCommand outVar timeout)
    if(NOT PRIMESTRUCT_TEST_WATCHDOG)
      set(${outVar} ${ARGN} PARENT_SCOPE)
      return()
    endif()
    if(timeout GREATER 10)
      math(EXPR hardCap "${timeout} - 5")
    else()
      set(hardCap ${timeout})
    endif()
    if(PRIMESTRUCT_TEST_SILENCE_SECONDS LESS hardCap)
      set(silence ${PRIMESTRUCT_TEST_SILENCE_SECONDS})
    else()
      set(silence ${hardCap})
    endif()
    set(${outVar} "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/test_watchdog.py"
        "--silence" "${silence}" "--hard-cap" "${hardCap}" "--" ${ARGN} PARENT_SCOPE)
  endfunction()

  # primestructAddDoctestShards(<name> <target> <total> <per-shard> <timeout> <doctest filter args...>) registers
  # the cases a doctest filter selects as CTest entries <name>_<first>_<last> of at most <per-shard> cases each
  # (--order-by=file, --first/--last), labelled parallel-safe. A suite too slow for one entry under a loaded gate is
  # split this way (AGENTS.md, No flaky tests) rather than given more time. <total> must be the filter's case count:
  # ctest PrimeStruct_test_registration fails when the shards do not tile it.
  function(primestructAddDoctestShards name target total perShard timeout)
    primestructDoctestTimeout(timeout ${timeout})
    math(EXPR lastIndex "(${total} + ${perShard} - 1) / ${perShard} - 1")
    foreach(index RANGE ${lastIndex})
      math(EXPR first "${index} * ${perShard} + 1")
      math(EXPR last "${first} + ${perShard} - 1")
      if(last GREATER total)
        set(last ${total})
      endif()
      primestructWatchedCommand(shardCommand ${timeout}
                                $<TARGET_FILE:${target}> ${ARGN} "--order-by=file" "--first=${first}" "--last=${last}")
      add_test(NAME ${name}_${first}_${last} COMMAND ${shardCommand})
      set_tests_properties(${name}_${first}_${last} PROPERTIES TIMEOUT ${timeout} LABELS "parallel-safe")
    endforeach()
  endfunction()

  # This source-lock test is intentionally large and does not benefit from
  # Release optimization; keeping it at O0 avoids long optimizer stalls.
  if(MSVC)
    set(PrimeStructStdlibMapOwnershipCompileOptions /Od)
  else()
    set(PrimeStructStdlibMapOwnershipCompileOptions -O0)
  endif()
  set_source_files_properties(
    tests/unit/misc/test_stdlib_map_ownership_map_surface_registry_and_template_monomorph.cpp
    tests/unit/misc/test_stdlib_map_ownership_expr_method_and_collection_dispatch_inference.cpp
    tests/unit/misc/test_stdlib_map_ownership_collection_access_and_emitter_lowering.cpp
    tests/unit/misc/test_stdlib_map_ownership_ir_lowerer_inline_dispatch_and_result_helpers.cpp
    tests/unit/misc/test_stdlib_map_ownership_experimental_map_production_traces.cpp
    PROPERTIES COMPILE_OPTIONS "${PrimeStructStdlibMapOwnershipCompileOptions}"
  )

  add_executable(PrimeStruct_misc_tests
    tests/unit/test_main.cpp
    tests/unit/import_resolver/test_import_resolver.cpp
    tests/unit/import_resolver/test_import_resolver_versions.cpp
    tests/unit/import_resolver/test_import_errors.cpp
    tests/unit/import_resolver/test_import_multiple.cpp
    tests/unit/misc/test_stdlib_map_ownership_map_surface_registry_and_template_monomorph.cpp
    tests/unit/misc/test_stdlib_map_ownership_expr_method_and_collection_dispatch_inference.cpp
    tests/unit/misc/test_stdlib_map_ownership_collection_access_and_emitter_lowering.cpp
    tests/unit/misc/test_stdlib_map_ownership_ir_lowerer_inline_dispatch_and_result_helpers.cpp
    tests/unit/misc/test_stdlib_map_ownership_experimental_map_production_traces.cpp
    tests/unit/ast/test_ast_ir_dump.cpp
    tests/unit/ast/test_ast_ir_dump_inference.cpp
    tests/unit/ast/test_ast_ir_dump_namespace.cpp
    tests/unit/ast/test_printers_manual.cpp
    tests/unit/ast/test_ir_printer.cpp
    tests/unit/misc/test_scene_bgra8_renderer.cpp
    tests/unit/semantics/manual/test_semantics_manual.cpp
    tests/unit/parser/test_lexer.cpp
    tests/unit/misc/test_diagnostics_codes.cpp
    tests/unit/misc/test_dump_normalization.cpp
    tests/unit/misc/test_options_optimization.cpp
    tests/unit/misc/test_support_stdlib_collection_struct_annotation_detection.cpp
  )
  target_include_directories(PrimeStruct_misc_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_misc_tests PRIVATE primec_ir_lib)
  primestructEnableWarnings(PrimeStruct_misc_tests)

  # Shared IR CFG utilities and the stack-effect table: structure
  # tests plus a cross-check of every opcode's stack effect against the VM.
  add_executable(PrimeStruct_ir_cfg_tests
    tests/unit/test_main.cpp
    tests/unit/ir_pipeline/cfg/test_ir_cfg.cpp
    tests/unit/ir_pipeline/cfg/test_ir_cfg_stack_effects.cpp
  )
  target_include_directories(PrimeStruct_ir_cfg_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_ir_cfg_tests PRIVATE primec_ir_lib primec_runtime_lib)
  primestructEnableWarnings(PrimeStruct_ir_cfg_tests)

  # IR optimizer building blocks:
  # shared opcode semantics, local escape analysis, module printer, pass tests,
  # random differential tests, the CLI surface, and the optexe emitter.
  add_executable(PrimeStruct_ir_optimizer_tests
    tests/unit/test_main.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_pure_semantics.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_local_escape.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_module_printer.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_passes.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_optimizer_random.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_optimizer_cli.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_inline_report_cli.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_optexe.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_optexe_tasks.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_wasm_heap.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_vm_fast_kernel.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_native_codegen.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_register_locals.cpp
    tests/unit/ir_pipeline/optimizer/test_ir_native_jit.cpp
  )
  target_include_directories(PrimeStruct_ir_optimizer_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_ir_optimizer_tests PRIVATE primec_ir_lib primec_backend_registry_lib primec_backend_emitters_lib primec_native_jit_lib primec_support_lib primec_runtime_lib)
  primestructEnableWarnings(PrimeStruct_ir_optimizer_tests)

  # One program, many execution forms: each case runs through the VM kernels,
  # the native backend and (opt-in) the C++ emitters via the built primec/primevm.
  add_executable(PrimeStruct_program_matrix_tests
    tests/unit/test_main.cpp
    tests/unit/program_matrix/test_program_matrix_atomics.cpp
    tests/unit/program_matrix/test_program_matrix_mutexes.cpp
    tests/unit/program_matrix/test_program_matrix_uninitialized_slots.cpp
    tests/unit/program_matrix/test_program_matrix_rwlocks.cpp
    tests/unit/program_matrix/test_program_matrix_channels.cpp
    tests/unit/program_matrix/test_program_matrix_closures.cpp
    tests/unit/program_matrix/test_program_matrix_indirect_calls.cpp
    tests/unit/program_matrix/test_program_matrix_array_fields.cpp
    tests/unit/program_matrix/test_program_matrix_container_copies.cpp
    tests/unit/program_matrix/test_program_matrix_control.cpp
    tests/unit/program_matrix/test_program_matrix_conversions.cpp
    tests/unit/program_matrix/test_program_matrix_early_returns.cpp
    tests/unit/program_matrix/test_program_matrix_error_handlers.cpp
    tests/unit/program_matrix/test_program_matrix_frontend_accept.cpp
    tests/unit/program_matrix/test_program_matrix_element_assign.cpp
    tests/unit/program_matrix/test_program_matrix_element_copies.cpp
    tests/unit/program_matrix/test_program_matrix_element_receivers.cpp
    tests/unit/program_matrix/test_program_matrix_lifecycle.cpp
    tests/unit/program_matrix/test_program_matrix_math.cpp
    tests/unit/program_matrix/test_program_matrix_runtime_faults.cpp
    tests/unit/program_matrix/test_program_matrix_optimizer.cpp
    tests/unit/program_matrix/test_program_matrix_parameter_modes.cpp
    tests/unit/program_matrix/test_program_matrix_pick_returns.cpp
    tests/unit/program_matrix/test_program_matrix_pick_value_arms.cpp
    tests/unit/program_matrix/test_program_matrix_pick_subjects.cpp
    tests/unit/program_matrix/test_program_matrix_pick_values.cpp
    tests/unit/program_matrix/test_program_matrix_pack_owners.cpp
    tests/unit/program_matrix/test_program_matrix_recursion.cpp
    tests/unit/program_matrix/test_program_matrix_results.cpp
    tests/unit/program_matrix/test_program_matrix_float_text.cpp
    tests/unit/program_matrix/test_program_matrix_shared_strings.cpp
    tests/unit/program_matrix/test_program_matrix_string_arenas.cpp
    tests/unit/program_matrix/test_program_matrix_struct_methods.cpp
    tests/unit/program_matrix/test_program_matrix_sum_owners.cpp
    tests/unit/program_matrix/test_program_matrix_shared_programs.cpp
    tests/unit/program_matrix/test_program_matrix_tasks.cpp
    tests/unit/program_matrix/test_program_matrix_text_views.cpp
    tests/unit/program_matrix/test_program_matrix_user_at_sources.cpp
    tests/unit/program_matrix/test_program_matrix_user_shadows.cpp
    tests/unit/program_matrix/test_program_matrix_integer_literals.cpp
    tests/unit/program_matrix/test_program_matrix_variadic_packs.cpp
    tests/unit/program_matrix/test_program_matrix_vector_owners.cpp
    tests/unit/program_matrix/test_program_matrix_vm_threads.cpp
    tests/unit/program_matrix/test_program_matrix_vm_sync_replay.cpp
  )
  target_include_directories(PrimeStruct_program_matrix_tests PRIVATE third_party ${CMAKE_SOURCE_DIR}
                             tests/unit/program_matrix)
  target_link_libraries(PrimeStruct_program_matrix_tests PRIVATE primec_support_lib)
  add_dependencies(PrimeStruct_program_matrix_tests primec primevm)
  primestructEnableWarnings(PrimeStruct_program_matrix_tests)

  # Collection helper target parity matrix (TODO-5349): dump spelling vs published
  # semantic-product targets vs lowering/VM behavior for every helper call shape.
  add_executable(PrimeStruct_collection_parity_tests
    tests/unit/test_main.cpp
    tests/unit/collection_parity/test_collection_helper_parity.cpp
  )
  target_include_directories(PrimeStruct_collection_parity_tests PRIVATE third_party ${CMAKE_SOURCE_DIR}
                             tests/unit/collection_parity)
  target_compile_definitions(PrimeStruct_collection_parity_tests PRIVATE
                             PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(PrimeStruct_collection_parity_tests PRIVATE primec_ir_lib primec_backend_registry_lib primec_runtime_lib)
  primestructEnableWarnings(PrimeStruct_collection_parity_tests)
  # One shard per helper family (each row costs two pipeline runs, so a family
  # takes tens of seconds; running them in parallel keeps the gate short), plus
  # the structure/doc checks.
  foreach(parityShard "vector;1 of 2" "vector;2 of 2" "array;" "string;" "map;1 of 2" "map;2 of 2" "soa;1 of 2" "soa;2 of 2")
    list(GET parityShard 0 parityFamily)
    list(GET parityShard 1 parityPart)
    if (parityPart)
      set(parityTestName "PrimeStruct_collection_parity_${parityFamily}_part_${parityPart}")
      string(REPLACE " " "_" parityTestName "${parityTestName}")
      set(parityCaseName "collection parity ${parityFamily} rows part ${parityPart}")
    else()
      set(parityTestName "PrimeStruct_collection_parity_${parityFamily}")
      set(parityCaseName "collection parity ${parityFamily} rows")
    endif()
    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_collection_parity_tests>
              "--test-suite=primestruct.collection_parity"
              "--test-case=${parityCaseName}")
    add_test(
      NAME ${parityTestName}
      COMMAND ${testCommand})
    set_tests_properties(${parityTestName}
                         PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  endforeach()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_collection_parity_tests>
            "--test-suite=primestruct.collection_parity"
            "--test-case=every helper family*,docs/CollectionHelperTargets.md*")
  add_test(
    NAME PrimeStruct_collection_parity_matrix
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_collection_parity_matrix
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

  add_executable(PrimeStruct_compile_time_tests
    tests/unit/test_main.cpp
    tests/unit/compile_time/test_compile_time_callable.cpp
    tests/unit/compile_time/test_compile_time_evaluation_facade.cpp
    tests/unit/compile_time/test_compile_time_value.cpp
  )
  target_include_directories(PrimeStruct_compile_time_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_compile_time_tests PRIVATE primec_frontend_lib)
  primestructEnableWarnings(PrimeStruct_compile_time_tests)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_compile_time_tests>
            "--test-suite=primestruct.compile_time.facade"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_compile_time_facade
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_compile_time_facade
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_compile_time_tests>
            "--test-suite=primestruct.compile_time.callable"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_compile_time_callable
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_compile_time_callable
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_compile_time_tests>
            "--test-suite=primestruct.compile_time.value"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_compile_time_value
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_compile_time_value
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

  # The progress beat writer the test watchdog reads (docs/TestWatchdog.md).
  add_executable(PrimeStruct_progress_beat_tests
    tests/unit/test_main.cpp
    tests/unit/support/test_progress_beat.cpp
  )
  target_include_directories(PrimeStruct_progress_beat_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_progress_beat_tests PRIVATE primec_support_lib)
  # The primec stage beats are checked by running the binary.
  add_dependencies(PrimeStruct_progress_beat_tests primec)
  target_compile_definitions(PrimeStruct_progress_beat_tests PRIVATE
    PRIMESTRUCT_TEST_PRIMEC_PATH="$<TARGET_FILE:primec>")
  primestructEnableWarnings(PrimeStruct_progress_beat_tests)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_progress_beat_tests>
            "--test-suite=primestruct.support.progress_beat"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_progress_beat
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_progress_beat
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

  add_executable(PrimeStruct_embed_tests
    tests/unit/test_main.cpp
    tests/unit/embed/test_embed_script_engine.cpp
    tests/unit/embed/test_embed_diagnostics.cpp
    tests/unit/embed/test_embed_bytecode.cpp
    tests/unit/embed/test_embed_threads.cpp
    tests/unit/embed/test_embed_task_threads.cpp
    tests/unit/embed/test_embed_sync_replay.cpp
    tests/unit/embed/test_embed_host_calls.cpp
    tests/unit/embed/test_embed_host_language.cpp
    tests/unit/embed/test_embed_exports.cpp
    tests/unit/embed/test_embed_libraries.cpp
    tests/unit/embed/test_embed_lifetime.cpp
    tests/unit/embed/test_embed_order_independence.cpp
    tests/unit/embed/test_embed_no_process.cpp
    tests/unit/embed/test_embed_run_options.cpp
  )
  target_include_directories(PrimeStruct_embed_tests PRIVATE third_party ${CMAKE_SOURCE_DIR} tests/unit/embed)
  target_link_libraries(PrimeStruct_embed_tests PRIVATE primec_embed_lib)
  # CLI-level host call tests shell out to primec (emit rejection, offline bytecode).
  add_dependencies(PrimeStruct_embed_tests primec primevm)
  target_compile_definitions(PrimeStruct_embed_tests PRIVATE
    PRIMESTRUCT_TEST_PRIMEC_PATH="$<TARGET_FILE:primec>"
    PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  primestructEnableWarnings(PrimeStruct_embed_tests)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.script_engine"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_script_engine
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_script_engine
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.diagnostics"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_diagnostics
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_diagnostics
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.bytecode"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_bytecode
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_bytecode
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(PrimeStruct_embed_host_calls_command 300
                            $<TARGET_FILE:PrimeStruct_embed_tests>
                            "--test-suite=primestruct.embed.host_calls"
                            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_host_calls
    COMMAND ${PrimeStruct_embed_host_calls_command}
  )
  set_tests_properties(PrimeStruct_embed_host_calls
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.host_language"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_host_language
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_host_language
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # 29 cases, 98 s in a loaded gate: shards of ten.
  primestructAddDoctestShards(PrimeStruct_embed_exports PrimeStruct_embed_tests 29 10 300
                              "--test-suite=primestruct.embed.exports")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.libraries"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_libraries
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_libraries
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.lifetime"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_lifetime
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_lifetime
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.order_independence"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_order_independence
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_order_independence
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.no_process"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_no_process
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_no_process
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.run_options"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_run_options
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_run_options
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.threads"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_threads
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_threads
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.task_threads"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_task_threads
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_task_threads
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_embed_tests>
            "--test-suite=primestruct.embed.sync_replay"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_sync_replay
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_embed_sync_replay
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

  # Installs to a scratch prefix and builds/runs examples/embed against the
  # installed package (TODO-5338).
  add_test(
    NAME PrimeStruct_embed_install_package
    COMMAND ${CMAKE_COMMAND}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DPRIMEC=$<TARGET_FILE:primec>
            -DWORK_DIR=${CMAKE_BINARY_DIR}/embed_package_test
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DC_COMPILER=${CMAKE_C_COMPILER}
            -P ${CMAKE_SOURCE_DIR}/cmake/EmbedPackageTest.cmake
  )
  set_tests_properties(PrimeStruct_embed_install_package
                       PROPERTIES TIMEOUT 600 RESOURCE_LOCK embed_package_test)

  # Links only the runtime-only embed library: proves precompiled bytecode runs
  # without any compiler code in the binary.
  add_executable(PrimeStruct_embed_runtime_tests
    tests/unit/test_main.cpp
    tests/unit/embed/test_embed_runtime_only.cpp
  )
  target_include_directories(PrimeStruct_embed_runtime_tests PRIVATE third_party ${CMAKE_SOURCE_DIR} tests/unit/embed)
  target_link_libraries(PrimeStruct_embed_runtime_tests PRIVATE primec_embed_runtime_lib)
  primestructEnableWarnings(PrimeStruct_embed_runtime_tests)
  primestructWatchedCommand(PrimeStruct_embed_runtime_only_command 300
                            $<TARGET_FILE:PrimeStruct_embed_runtime_tests>
                            "--test-suite=primestruct.embed.runtime_only"
                            "--order-by=file")
  add_test(
    NAME PrimeStruct_embed_runtime_only
    COMMAND ${PrimeStruct_embed_runtime_only_command}
  )
  set_tests_properties(PrimeStruct_embed_runtime_only
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

  # IR byte opcodes, the VM's byte regions and its task scheduler, with hand-built IR.
  add_executable(PrimeStruct_vm_byte_tests
    tests/unit/test_main.cpp
    tests/unit/runtime/test_vm_byte_regions.cpp
    tests/unit/runtime/test_vm_heap_arenas.cpp
    tests/unit/runtime/test_vm_text_heap.cpp
    tests/unit/runtime/test_vm_tasks.cpp
    tests/unit/runtime/test_vm_threads.cpp
    tests/unit/runtime/test_vm_threads_sync.cpp
    tests/unit/runtime/test_vm_threads_host.cpp
    tests/unit/runtime/test_vm_serve_workers.cpp
    tests/unit/runtime/test_vm_os_random.cpp
    tests/unit/runtime/test_vm_sync_replay.cpp
    tests/unit/runtime/test_vm_atomics.cpp
    tests/unit/runtime/test_vm_mutexes.cpp
    tests/unit/runtime/test_vm_conditions.cpp
    tests/unit/runtime/test_ir_link.cpp
    tests/unit/runtime/test_ir_link_strings.cpp
    tests/unit/runtime/test_ir_link_instantiations.cpp
    tests/unit/runtime/test_ir_link_cli.cpp
    tests/unit/runtime/test_ir_indirect_calls.cpp
    tests/unit/runtime/test_library_archive.cpp
    tests/unit/runtime/test_executable_build_id.cpp
  )
  target_include_directories(PrimeStruct_vm_byte_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_vm_byte_tests PRIVATE primec_embed_lib)
  # The IR link CLI tests (TODO-5922) run `primevm <program.psir> --link <module.psir>`.
  add_dependencies(PrimeStruct_vm_byte_tests primevm compiler_source_id)
  target_compile_definitions(PrimeStruct_vm_byte_tests PRIVATE
    PRIMESTRUCT_TEST_PRIMEVM_PATH="$<TARGET_FILE:primevm>"
    PRIMESTRUCT_TEST_COMPILER_SOURCE_ID_TOOL="$<TARGET_FILE:compiler_source_id>"
    PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  primestructEnableWarnings(PrimeStruct_vm_byte_tests)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.byte_regions,primestruct.runtime.text_heap,primestruct.runtime.tasks,primestruct.runtime.atomics,primestruct.runtime.mutexes,primestruct.runtime.conditions"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_byte_regions
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_byte_regions
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The IR link (TODO-5922) of hand-built serialized modules: functions, layouts, host imports, strings; and the
  # primevm --link command line with the schema version 38.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.ir_link,primestruct.runtime.ir_link_strings,primestruct.runtime.ir_indirect_calls"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_ir_link
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_ir_link PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.ir_link_cli"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_ir_link_cli
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_ir_link_cli PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The container of the library archive: layout, determinism and every refusal of the reader.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.library_archive"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_library_archive
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_library_archive PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The VM's threads mode (--vm-threads), with hand-built IR.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.vm_threads"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_threads
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_threads
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # Atomics, mutexes and conditions under --vm-threads, each program run 100 times (no sleeps, no timing).
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.vm_threads_sync"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_threads_sync
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_threads_sync
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # Host functions registered reentrant or main-thread only under --vm-threads, each program run 20 times.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.vm_threads_host"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_threads_host
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_threads_host
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # serveWorkers on the VM over a scripted net: the eager schedule, seeds 1 to 3 and task threads. Each case compiles
  # programs with primec, so the suite is three shards that a loaded gate finishes well inside the watchdog's cap.
  foreach(primestructServeShard "1;4" "5;9" "10;13")
    list(GET primestructServeShard 0 primestructServeFirst)
    list(GET primestructServeShard 1 primestructServeLast)
    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
              "--test-suite=primestruct.runtime.vm_serve_workers"
              "--order-by=file"
              "--first=${primestructServeFirst}"
              "--last=${primestructServeLast}")
    add_test(
      NAME PrimeStruct_vm_serve_workers_${primestructServeFirst}_${primestructServeLast}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_vm_serve_workers_${primestructServeFirst}_${primestructServeLast}
                         PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  endforeach()
  # /std/os randomHex on the VM with a scripted host function.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.vm_os_random"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_os_random
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_os_random
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # Sync-order record and replay (TODO-5901): threaded runs write a log and the deterministic scheduler follows it.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.vm_sync_replay"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_sync_replay
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_sync_replay
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The per-thread heap arenas of generated programs (VmHeapArenas.h), driven by std::threads.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_vm_byte_tests>
            "--test-suite=primestruct.runtime.heap_arenas"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_vm_heap_arenas
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_vm_heap_arenas
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")

  # The `u8` scalar on the VM: literals, wrapping arithmetic, conversions, fields, host calls.
  add_executable(PrimeStruct_u8_scalar_tests
    tests/unit/test_main.cpp
    tests/unit/language/test_u8_scalar.cpp
    tests/unit/language/test_u8_containers.cpp
    tests/unit/language/test_string_owned.cpp
    tests/unit/language/test_slice_values.cpp
    tests/unit/language/test_host_text.cpp
    tests/unit/language/test_integer_literals.cpp
  )
  target_include_directories(PrimeStruct_u8_scalar_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_u8_scalar_tests PRIVATE primec_embed_lib)
  primestructEnableWarnings(PrimeStruct_u8_scalar_tests)
  # One ctest entry per suite: together they ran long enough to hit the timeout under load.
  # string_owned (46 cases, 171 s in a loaded gate) is shards of five cases (up to 15 s alone at ten, TODO-6026) and
  # slices (21 cases, 67 s) of ten.
  primestructAddDoctestShards(PrimeStruct_u8_scalar_string_owned PrimeStruct_u8_scalar_tests 46 5 300
                              "--test-suite=primestruct.language.string_owned")
  primestructAddDoctestShards(PrimeStruct_u8_scalar_slices PrimeStruct_u8_scalar_tests 21 10 300
                              "--test-suite=primestruct.language.slices")
  foreach(u8ScalarSuite u8_scalar u8_containers host_text integer_literals)
    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_u8_scalar_tests>
              "--test-suite=primestruct.language.${u8ScalarSuite}"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_u8_scalar_${u8ScalarSuite}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_u8_scalar_${u8ScalarSuite}
                         PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  endforeach()

  # Host calls through the C++ emitters (exe/optexe/cpp/optcpp): compiled programs call
  # `extern "C"` host functions and match the VM (docs/NativeUiPlan.md goal).
  add_executable(PrimeStruct_cpp_host_call_tests
    tests/unit/test_main.cpp
    tests/unit/backend_host/test_cpp_host_calls.cpp
    tests/unit/backend_host/test_cpp_strings.cpp
    tests/unit/backend_host/test_string_conformance.cpp
    tests/unit/backend_host/test_cpp_native_ui.cpp
    tests/unit/backend_host/test_net.cpp
    tests/unit/backend_host/test_http.cpp
    tests/unit/backend_host/test_sessions.cpp
    tests/unit/backend_host/test_json.cpp
    tests/unit/backend_host/test_outline_display.cpp
    tests/unit/backend_host/test_path.cpp
    tests/unit/backend_host/test_file_listing.cpp
    tests/unit/backend_host/test_glob.cpp
    tests/unit/backend_host/test_build_graph.cpp
    tests/unit/backend_host/test_build_cache.cpp
    tests/unit/backend_host/test_build_copy.cpp
    tests/unit/backend_host/test_build_function_steps.cpp
    tests/unit/backend_host/test_build_glob_cache.cpp
    tests/unit/backend_host/test_build_library_cutoff.cpp
    tests/unit/backend_host/test_build_library_graph.cpp
    tests/unit/backend_host/test_build_stages.cpp
    tests/unit/backend_host/test_build_options.cpp
    tests/unit/backend_host/test_build_primescroll.cpp
    tests/unit/backend_host/test_build_subprojects.cpp
    tests/unit/backend_host/test_build_script_cache.cpp
    tests/unit/backend_host/test_ui_events.cpp
    tests/unit/backend_host/test_web.cpp
  )
  add_dependencies(PrimeStruct_cpp_host_call_tests primec primevm)
  target_include_directories(PrimeStruct_cpp_host_call_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_compile_definitions(PrimeStruct_cpp_host_call_tests PRIVATE
    PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    PRIMESTRUCT_PRIMEC_PATH="$<TARGET_FILE:primec>"
    PRIMESTRUCT_UI_HEADLESS_LIB="$<TARGET_FILE:primec_ui_headless_lib>"
    PRIMESTRUCT_UI_HIGHLIGHT_LIB="$<TARGET_FILE:primec_ui_highlight_lib>")
  target_link_libraries(PrimeStruct_cpp_host_call_tests PRIVATE primec_ui_lib primec_embed_lib)
  primestructEnableWarnings(PrimeStruct_cpp_host_call_tests)
  # The entries below are shards of the cases each filter selects (primestructAddDoctestShards), sized to stay short
  # under a loaded gate: in one gate (load up to 40) host calls took 185 s for 20 cases, the VM string conformance
  # cases 419 s for 50, the optexe ones 458 s for 37 and the native UI cases 310 s for 9. TODO-6026: on a quiet machine
  # no shard takes more than about 8 s alone (host calls 2 cases, VM string conformance 3, optexe string conformance 2).
  primestructAddDoctestShards(PrimeStruct_cpp_host_calls PrimeStruct_cpp_host_call_tests 25 2 600
                              "--test-suite=primestruct.backend.cpp_host_calls,primestruct.backend.cpp_strings")
  # The String / StringView differential suite (tests/unit/backend_host/test_string_conformance.cpp). Most of its time is
  # the host C++ compiler building optexe programs, so the cases that go through optexe are entries of their own and
  # run beside the VM ones.
  primestructAddDoctestShards(PrimeStruct_string_conformance_vm PrimeStruct_cpp_host_call_tests 54 3 600
                              "--test-suite=primestruct.backend.string_conformance"
                              "--test-case-exclude=*through optexe*")
  primestructAddDoctestShards(PrimeStruct_string_conformance_optexe PrimeStruct_cpp_host_call_tests 41 2 600
                              "--test-suite=primestruct.backend.string_conformance"
                              "--test-case=*through optexe*")
  primestructAddDoctestShards(PrimeStruct_cpp_native_ui PrimeStruct_cpp_host_call_tests 9 1 600
                              "--test-suite=primestruct.backend.cpp_native_ui")
  # The net_io effect and /std/net over loopback sockets (tests/unit/backend_host/test_net.cpp). Each web example's
  # loopback test builds one optexe program, which takes about 4 minutes alone for todo_web and over 15 in a gate on a
  # loaded machine, so every example case is a CTest entry of its own with a long timeout (TODO-5729) and
  # PrimeStruct_net runs the rest of the suite. A new example
  # case named "the <name> example ..." needs an entry here and an exclusion in PrimeStruct_net.
  set(PRIMESTRUCT_NET_EXAMPLE_CASES http_hello web_app todo_web hello_button)
  set(PRIMESTRUCT_NET_EXAMPLE_EXCLUDES "")
  foreach(primestructNetExample IN LISTS PRIMESTRUCT_NET_EXAMPLE_CASES)
    primestructWatchedCommand(testCommand 1800 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.net"
              "--test-case=the ${primestructNetExample} example *"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_net_${primestructNetExample}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_net_${primestructNetExample}
                         PROPERTIES TIMEOUT 1800 LABELS "parallel-safe")
    list(APPEND PRIMESTRUCT_NET_EXAMPLE_EXCLUDES "the ${primestructNetExample} example *")
  endforeach()
  list(JOIN PRIMESTRUCT_NET_EXAMPLE_EXCLUDES "," PRIMESTRUCT_NET_EXAMPLE_EXCLUDE_FILTER)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.net"
            "--test-case-exclude=${PRIMESTRUCT_NET_EXAMPLE_EXCLUDE_FILTER}"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_net
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_net
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  # /std/http: the request parser, responses and the router (tests/unit/backend_host/test_http.cpp). Its cases run on
  # the VM, build a fixture "through optexe", serve "over loopback" or are about "serveWorkers"; the last three build
  # optexe programs, so they are CTest entries of their own and PrimeStruct_http runs the VM cases.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.http"
            "--test-case-exclude=*through optexe*,*over loopback*,*serveWorkers*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_http
    COMMAND ${testCommand})
  # (6 cases, 8 s alone, 5 s of it the fixture's one optexe build, which is a case of its own.)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.http"
            "--test-case=*serveWorkers*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_http_workers
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_http_workers
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  set_tests_properties(PrimeStruct_http
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  # (11 cases, 135 s in a loaded gate: shards of two.)
  primestructAddDoctestShards(PrimeStruct_http_optexe PrimeStruct_cpp_host_call_tests 11 2 900
                              "--test-suite=primestruct.backend.http"
                              "--test-case=*through optexe*")
  primestructWatchedCommand(testCommand 1200 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.http"
            "--test-case=*over loopback*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_http_loopback
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_http_loopback
                       PROPERTIES TIMEOUT 1200 LABELS "parallel-safe")

  # /std/http/sessions: the session store (tests/unit/backend_host/test_sessions.cpp). One case runs the fixture on the VM
  # with scripted random bytes and clock, the other builds it with optexe, so each is a CTest entry of its own.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.sessions"
            "--test-case-exclude=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_sessions_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_sessions_vm
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.sessions"
            "--test-case=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_sessions_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_sessions_optexe
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

  # /std/web: controls with click closures (tests/unit/backend_host/test_web.cpp); two of its cases build optexe programs.
  # (12 cases, 268 s in a loaded gate: shards of two.)
  primestructAddDoctestShards(PrimeStruct_web PrimeStruct_cpp_host_call_tests 12 2 900
                              "--test-suite=primestruct.backend.web")

  # /std/net/tls: server-side TLS over OpenSSL 3 (tests/unit/backend_host/test_tls.cpp). The test binary links the two
  # POSIX shims and OpenSSL, so it is built only where scripts/openssl3_flags.sh finds OpenSSL 3 (Homebrew's openssl@3,
  # OPENSSL_PREFIX, or a system OpenSSL 3 on Linux); elsewhere the entry below is reported by ctest as skipped, with
  # the reason, and nothing else is affected.
  unset(PRIMESTRUCT_OPENSSL_SSL_LIBRARY CACHE)
  unset(PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY CACHE)
  execute_process(COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/openssl3_flags.sh" --include-dir
                  RESULT_VARIABLE primestructOpenSslStatus
                  OUTPUT_VARIABLE PRIMESTRUCT_OPENSSL_INCLUDE_DIR
                  ERROR_VARIABLE primestructOpenSslReason
                  OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_STRIP_TRAILING_WHITESPACE)
  if(primestructOpenSslStatus EQUAL 0)
    execute_process(COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/openssl3_flags.sh" --library-dir
                    OUTPUT_VARIABLE PRIMESTRUCT_OPENSSL_LIBRARY_DIR
                    OUTPUT_STRIP_TRAILING_WHITESPACE)
    find_library(PRIMESTRUCT_OPENSSL_SSL_LIBRARY ssl HINTS "${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}" NO_DEFAULT_PATH)
    find_library(PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY crypto HINTS "${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}" NO_DEFAULT_PATH)
    if(NOT PRIMESTRUCT_OPENSSL_SSL_LIBRARY OR NOT PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY)
      set(primestructOpenSslStatus 1)
      set(primestructOpenSslReason "libssl or libcrypto not found in ${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}")
    endif()
  endif()
  if(primestructOpenSslStatus EQUAL 0)
    message(STATUS "TLS tests: OpenSSL 3 headers in ${PRIMESTRUCT_OPENSSL_INCLUDE_DIR}, libraries in ${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}")
    add_executable(PrimeStruct_tls_tests
      tests/unit/test_main.cpp
      tests/unit/backend_host/test_tls.cpp
      tests/unit/backend_host/test_https.cpp
      tests/unit/backend_host/test_tls_client.cpp
      tests/unit/backend_host/test_acme.cpp
      stdlib/std/net/native/net_shim.cpp
      stdlib/std/net/native/tls_shim.cpp
      stdlib/std/net/native/acme_shim.cpp
    )
    add_dependencies(PrimeStruct_tls_tests primec)
    target_include_directories(PrimeStruct_tls_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
    target_include_directories(PrimeStruct_tls_tests SYSTEM PRIVATE "${PRIMESTRUCT_OPENSSL_INCLUDE_DIR}")
    target_compile_definitions(PrimeStruct_tls_tests PRIVATE
      PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
      PRIMESTRUCT_PRIMEC_PATH="$<TARGET_FILE:primec>"
      PRIMESTRUCT_OPENSSL_INCLUDE_DIR="${PRIMESTRUCT_OPENSSL_INCLUDE_DIR}"
      PRIMESTRUCT_OPENSSL_LIBRARY_DIR="${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}")
    target_link_libraries(PrimeStruct_tls_tests PRIVATE primec_embed_lib
                          "${PRIMESTRUCT_OPENSSL_SSL_LIBRARY}" "${PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY}")
    primestructEnableWarnings(PrimeStruct_tls_tests)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.tls"
              "--test-case-exclude=*through optexe*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_tls_vm
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_tls_vm PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
    primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.tls"
              "--test-case=*through optexe*"
              "--test-case-exclude=the * example serves HTTPS through optexe"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_tls_optexe
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_tls_optexe PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
    # /std/acme (tests/unit/backend_host/test_acme.cpp, suite primestruct.backend.acme): the shim and the pieces that need
    # no authority, then the server against Pebble (Let's Encrypt's test ACME server). The Pebble entries run through
    # scripts/run_with_pebble.sh, which finds Pebble (PEBBLE_BIN, PATH, ~/go/bin) and ends the entry as skipped, with the
    # reason, when it is not installed.
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.acme"
              "--test-case-exclude=*through optexe*,*against Pebble*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_acme_vm
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_acme_vm PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
    primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.acme"
              "--test-case=*without an authority through optexe*,*renewal loop through optexe*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_acme_optexe
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_acme_optexe PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
    foreach(primestructPebbleCase vm optexe)
      if(primestructPebbleCase STREQUAL "vm")
        set(primestructPebblePattern "*against Pebble on the VM*")
      else()
        set(primestructPebblePattern "*against Pebble through optexe*")
      endif()
      primestructWatchedCommand(testCommand 1200 $<TARGET_FILE:PrimeStruct_tls_tests>
                "--test-suite=primestruct.backend.acme"
                "--test-case=${primestructPebblePattern}"
                "--order-by=file")
      add_test(
        NAME PrimeStruct_acme_pebble_${primestructPebbleCase}
        COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/run_with_pebble.sh" ${testCommand})
      set_tests_properties(PrimeStruct_acme_pebble_${primestructPebbleCase}
                           PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77 LABELS "parallel-safe")
    endforeach()
    # The todo_web example with a domain gets its certificate from Pebble. It builds an optexe program of its own (minutes in
    # a gate), so it is an entry of its own with a long timeout, and skipped without Pebble like the entries above.
    primestructWatchedCommand(testCommand 1800 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.acme"
              "--test-case=the todo_web example serves HTTPS with a Pebble certificate through optexe"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_acme_pebble_todo_web
      COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/run_with_pebble.sh" ${testCommand})
    set_tests_properties(PrimeStruct_acme_pebble_todo_web
                         PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77 LABELS "parallel-safe")
    # Each web example over HTTPS builds an optexe program of its own (minutes in a gate, as the plain examples of
    # PrimeStruct_net do), so each is a CTest entry with a long timeout.
    foreach(primestructHttpsExample todo_web hello_button)
      primestructWatchedCommand(testCommand 1800 $<TARGET_FILE:PrimeStruct_tls_tests>
                "--test-suite=primestruct.backend.tls"
                "--test-case=the ${primestructHttpsExample} example serves HTTPS through optexe"
                "--order-by=file")
      add_test(
        NAME PrimeStruct_tls_optexe_${primestructHttpsExample}
        COMMAND ${testCommand})
      set_tests_properties(PrimeStruct_tls_optexe_${primestructHttpsExample}
                           PROPERTIES TIMEOUT 1800 LABELS "parallel-safe")
    endforeach()
  else()
    message(STATUS "TLS tests skipped: ${primestructOpenSslReason}")
    add_test(
      NAME PrimeStruct_tls_skipped
      COMMAND sh -c "echo 'TLS tests skipped: OpenSSL 3 was not found. Install openssl@3 (Homebrew) or libssl-dev, or set OPENSSL_PREFIX; scripts/openssl3_flags.sh says what it looked for.'; exit 77")
    set_tests_properties(PrimeStruct_tls_skipped PROPERTIES SKIP_RETURN_CODE 77 LABELS "parallel-safe")
  endif()

  # /std/path: the textual path functions (tests/unit/backend_host/test_path.cpp). One case runs the fixture on the VM,
  # the other builds it with optexe, so each is a CTest entry of its own.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.path"
            "--test-case-exclude=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_path_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_path_vm
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.path"
            "--test-case=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_path_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_path_optexe
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

  # /std/json: the parser, its Document and the writer (tests/unit/backend_host/test_json.cpp). Five fixtures run on the
  # VM, are built "through optexe" and compiled "through wasm wasi" (and run there with wasmtime or Node when one is
  # installed), so the three backends are CTest entries of their own.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.json"
            "--test-case-exclude=*through optexe*,*through wasm wasi*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_json_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_json_vm
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructAddDoctestShards(PrimeStruct_json_optexe PrimeStruct_cpp_host_call_tests 5 2 900
                              "--test-suite=primestruct.backend.json"
                              "--test-case=*through optexe*")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.json"
            "--test-case=*through wasm wasi*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_json_wasm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_json_wasm
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")


  # /std/outline: the display description of an outline (tests/unit/backend_host/test_outline_display.cpp). The cases run
  # the description on the VM and compare it with the snapshots in tests/fixtures/display/; no window is opened.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.outline_display"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_outline_display_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_outline_display_vm
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")

  # /std/file/listing: listDirectory over a fixture directory (tests/unit/backend_host/test_file_listing.cpp). The VM
  # cases and the optexe builds are CTest entries of their own.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.file_listing"
            "--test-case-exclude=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_file_listing_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_file_listing_vm
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.file_listing"
            "--test-case=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_file_listing_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_file_listing_optexe
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

  # /std/glob: glob over a fixture tree (tests/unit/backend_host/test_glob.cpp). The VM cases and the optexe build are
  # CTest entries of their own.
  foreach(glob_case "matches star" "lists exactly" "stops a walk")
    string(MAKE_C_IDENTIFIER "${glob_case}" glob_case_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.glob"
              "--test-case=*${glob_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_glob_vm_${glob_case_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_glob_vm_${glob_case_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.glob"
            "--test-case=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_glob_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_glob_optexe
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

  # /std/build: the build graph value and its JSON export (tests/unit/backend_host/test_build_graph.cpp). The VM run, the
  # optexe build and the build-profile script are CTest entries of their own.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*on the VM*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_graph_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_graph_vm
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*in optcpp*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_graph_optcpp
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_graph_optcpp
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*under optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_graph_one_body_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_graph_one_body_optexe
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_graph_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_graph_optexe
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*under the build profile*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_graph_profile
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_graph_profile
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  # Each case compiles make.prime cold (about 1.2 s), so each is a CTest entry of its own.
  foreach(command_case
          "--dry-run prints" "--dry-run finds" "two independent steps" "stops the steps after it"
          "rejects a bad --jobs" "reports the diagnostics of a broken" "when the directory has none" "for a script with a type error"
          "rejects an effect outside")
    string(MAKE_C_IDENTIFIER "${command_case}" command_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_graph"
              "--test-case=*${command_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_command_${command_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_command_${command_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # `primec build` skips steps whose inputs did not change (tests/unit/backend_host/test_build_cache.cpp).
  foreach(cache_case
          "second run of an unchanged" "touching an unrelated file" "changing an imported file" "changing a compiler setting"
          "deleting or replacing an output" "gives byte-identical outputs" "outputs left in place" "failed step leaves no cache"
          "damaged cache file" "names its hash scheme" "compiler id changes" "sha256 matches")
    string(MAKE_C_IDENTIFIER "${cache_case}" cache_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_cache"
              "--test-case=*${cache_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_cache_${cache_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_cache_${cache_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # Copy steps and the generated C++ of executable steps (tests/unit/backend_host/test_build_copy.cpp).
  foreach(copy_case
          "puts a file into the output" "edited copy source" "deleted or edited copy" "outside the output directory"
          "absolute copy destination" "copy of a missing file" "optexe step leaves")
    string(MAKE_C_IDENTIFIER "${copy_case}" copy_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_copy"
              "--test-case=*${copy_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_copy_${copy_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_copy_${copy_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # Function steps run in-process on a VM thread (tests/unit/backend_host/test_build_function_steps.cpp, TODO-5919).
  foreach(function_case
          "generator function step" "two function steps both" "writes outside the output directory faults"
          "writes an absolute path" "cannot use the file_write" "does not write its declared output"
          "runs again when a declared input" "runs again when its file or" "dry run marks a graph" "stays self-contained" "declares no outputs"
          "path check of a function step" "merge of subproject graphs moves"
          "after orders a compile" "after skips the waiting" "after names a cycle" "after is listed in the export"
          "order check of a graph" "scheduler hands a step")
    string(MAKE_C_IDENTIFIER "${function_case}" function_id)
    primestructWatchedCommand(functionStepCommand 600
                              $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
                              "--test-suite=primestruct.backend.build_function_steps"
                              "--test-case=*${function_case}*"
                              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_function_steps_${function_id}
      COMMAND ${functionStepCommand}
    )
    set_tests_properties(PrimeStruct_build_function_steps_${function_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # The compiled make.prime is cached in the project (tests/unit/backend_host/test_build_script_cache.cpp).
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_script_cache"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_script_cache
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_script_cache
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  # A step whose glob listing changes runs again (tests/unit/backend_host/test_build_glob_cache.cpp).
  foreach(glob_cache_case
          "unchanged glob build" "appears in a listed directory" "appears in a listed subdirectory" "is renamed"
          "is removed runs" "rewriting a matched file" "does not match the pattern" "starts to read another"
          "exports the watched" "missing target" "records the listing hash" "listing hash covers")
    string(MAKE_C_IDENTIFIER "${glob_cache_case}" glob_cache_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_glob_cache"
              "--test-case=*${glob_cache_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_glob_cache_${glob_cache_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_glob_cache_${glob_cache_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # A step that links libraries is rebuilt when a symbol it used changed, not when a library did
  # (tests/unit/backend_host/test_build_library_cutoff.cpp).
  foreach(library_cutoff_case
          "second run of a library step" "did not call does not rebuild" "a new function in the library"
          "signature of a function the program called" "body of a function the program called" "private function a called"
          "entry lists the used symbols" "cannot be read runs" "compare by name without overload" "round trips its uses"
          "become one --library each")
    string(MAKE_C_IDENTIFIER "${library_cutoff_case}" library_cutoff_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_library_cutoff"
              "--test-case=*${library_cutoff_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_library_cutoff_${library_cutoff_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_library_cutoff_${library_cutoff_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # Library and link nodes run (tests/unit/backend_host/test_build_library_graph.cpp). Each end-to-end case compiles
  # make.prime and several programs, so each is a CTest entry of its own; the link-resolution cases are one entry.
  foreach(library_graph_case
          "executables that link them run" "library build: a second run" "library build: a diamond"
          "library build: a failed library" "library links:")
    string(MAKE_C_IDENTIFIER "${library_graph_case}" library_graph_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_library_graph"
              "--test-case=*${library_graph_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_library_graph_${library_graph_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_library_graph_${library_graph_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # A script that runs its graph in stages (tests/unit/backend_host/test_build_stages.cpp).
  foreach(stages_case
          "builds a second graph" "dry run of a staged script" "without the build_run effect" "reads the incomplete marker")
    string(MAKE_C_IDENTIFIER "${stages_case}" stages_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_stages"
              "--test-case=*${stages_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_stages_${stages_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_stages_${stages_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # `b.subproject` merges the graph of a subfolder's make.prime (tests/unit/backend_host/test_build_subprojects.cpp).
  foreach(subproject_case
          "two subfolders merge" "that two scripts include" "subproject cycle" "missing make.prime and a folder outside"
          "declares build_run" "calls Graph.run" "builds the steps of a subproject" "the merge prefixes ids"
          "options of the project without build_run")
    string(MAKE_C_IDENTIFIER "${subproject_case}" subproject_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_subprojects"
              "--test-case=*${subproject_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_subprojects_${subproject_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_subprojects_${subproject_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # `b.option` and `primec build --option` (tests/unit/backend_host/test_build_options.cpp).
  foreach(options_case
          "options reach the root script" "reaches the scripts of a subproject" "that no script declares" "limits of its type" "cache of the steps follows"
          "every stage of a staged" "plan reads --option" "merge keeps one entry")
    string(MAKE_C_IDENTIFIER "${options_case}" options_id)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
              "--test-suite=primestruct.backend.build_options"
              "--test-case=*${options_case}*"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_build_options_${options_id}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_build_options_${options_id}
                         PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()
  # PrimeScroll's make.prime prints the graph of scripts/build_native_app.sh's optexe build (tests/unit/backend_host/test_build_primescroll.cpp).
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_primescroll"
            "--test-case=*prints the graph of the script's optexe build*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_primescroll
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_primescroll PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_primescroll"
            "--test-case=*direct form*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_primescroll_direct
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_primescroll_direct PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  # `primec build` runs a graph with an exe and an optexe step; the two host-compiler builds are an entry of their own.
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*exe and optexe steps*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_command_native
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_command_native
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

  # /std/ui/events: the event values control handlers receive (tests/unit/backend_host/test_ui_events.cpp).
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.ui_events"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_ui_events
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_ui_events
                       PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

  # Native UI C ABI on the headless backend, and its ScriptEngine bindings.
  add_executable(PrimeStruct_native_ui_tests
    tests/unit/test_main.cpp
    tests/unit/ui/test_native_ui_headless.cpp
    tests/unit/ui/test_native_ui_contract.cpp
    tests/unit/ui/test_native_ui_shortcut.cpp
    tests/unit/ui/test_native_ui_bindings.cpp
    tests/unit/ui/test_native_ui_stdlib.cpp
    tests/unit/ui/test_native_ui_editor.cpp
    tests/unit/ui/test_native_ui_editor_acceptance.cpp
    tests/unit/ui/test_native_ui_editor_folder.cpp
    tests/unit/ui/test_native_ui_editor_outline.cpp
    tests/unit/ui/test_native_ui_editor_boxview.cpp
    tests/unit/ui/test_native_ui_display.cpp
    tests/unit/ui/test_native_ui_process.cpp
    tests/unit/ui/test_native_ui_widgets.cpp
    tests/unit/ui/test_process_host.cpp
    tests/unit/ui/test_native_ui_editor_reload.cpp
    tests/unit/ui/test_native_ui_editor_highlight.cpp
    tests/unit/ui/test_markdown.cpp
    tests/unit/ui/test_markdown_edit.cpp
  )
  target_include_directories(PrimeStruct_native_ui_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
    PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
  target_link_libraries(PrimeStruct_native_ui_tests PRIVATE primec_ui_lib primec_embed_lib)
  if(APPLE AND PRIMESTRUCT_BUILD_NATIVE_UI)
    add_dependencies(PrimeStruct_native_ui_tests primestruct_app)
  endif()
  # The editor compiled with optexe against the headless backend: the editor scenarios run on it
  # as well as on the VM and must leave the same call logs (tests/unit/ui/CompiledEditorMirror.h).
  file(GLOB_RECURSE PRIMESTRUCT_STDLIB_PRIME_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/stdlib/*.prime)
  set(PRIMESTRUCT_COMPILED_EDITOR ${CMAKE_BINARY_DIR}/native_ui_compiled/editor_headless)
  add_custom_command(
    OUTPUT ${PRIMESTRUCT_COMPILED_EDITOR}
    COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/build_native_app.sh
            ${CMAKE_SOURCE_DIR}/examples/apps/text_editor/main.prime ${PRIMESTRUCT_COMPILED_EDITOR}
            --backend headless --build-dir ${CMAKE_BINARY_DIR}
            --link-arg ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/headless_log_dump.cpp
    DEPENDS primec primec_ui_headless_lib primec_ui_highlight_lib
            ${CMAKE_SOURCE_DIR}/scripts/build_native_app.sh
            ${CMAKE_SOURCE_DIR}/examples/apps/text_editor/main.prime
            ${PRIMESTRUCT_STDLIB_PRIME_FILES}
            ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/headless_log_dump.cpp
            ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/scenario.h
    VERBATIM
  )
  add_custom_target(native_ui_compiled_editor_headless DEPENDS ${PRIMESTRUCT_COMPILED_EDITOR})
  add_dependencies(PrimeStruct_native_ui_tests native_ui_compiled_editor_headless)
  target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
    PRIMESTRUCT_COMPILED_EDITOR="${PRIMESTRUCT_COMPILED_EDITOR}")
  # On macOS/arm64 the editor is also compiled by primec's own native backend (no C++ compiler) against the
  # headless backend and the scenario/log fixture built as a dylib, and must leave the same logs.
  if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    add_library(primec_ui_headless_dylib SHARED src/ui/headless/NativeUiHeadless.cpp
                                                src/ui/headless/NativeUiHeadlessControl.cpp
                                                src/ui/headless/NativeUiHeadlessControls.cpp
                                                src/ui/headless/NativeUiHeadlessToolbar.cpp
                                                src/ui/headless/NativeUiHeadlessScript.cpp
                                                src/ui/headless/NativeUiHeadlessTree.cpp
                                  src/ui/headless/NativeUiHeadlessDisplay.cpp
                                                src/ui/headless/NativeUiHeadlessProcess.cpp
                                                src/ui/headless/NativeUiHeadlessInput.cpp
                                                tests/fixtures/host_calls/headless_log_dump.cpp)
    set_target_properties(primec_ui_headless_dylib PROPERTIES OUTPUT_NAME ps_ui_headless)
    target_include_directories(primec_ui_headless_dylib PRIVATE ${CMAKE_SOURCE_DIR}/include
                                                                ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls)
    target_link_libraries(primec_ui_headless_dylib PRIVATE primec_ui_highlight_lib)
    set(PRIMESTRUCT_COMPILED_EDITOR_NATIVE ${CMAKE_BINARY_DIR}/native_ui_compiled/editor_headless_native)
    add_custom_command(
      OUTPUT ${PRIMESTRUCT_COMPILED_EDITOR_NATIVE}
      COMMAND $<TARGET_FILE:primec> --emit=native ${CMAKE_SOURCE_DIR}/examples/apps/text_editor/main.prime
              -o ${PRIMESTRUCT_COMPILED_EDITOR_NATIVE} --link-arg $<TARGET_FILE:primec_ui_headless_dylib>
      DEPENDS primec primec_ui_headless_dylib
              ${CMAKE_SOURCE_DIR}/examples/apps/text_editor/main.prime
              ${PRIMESTRUCT_STDLIB_PRIME_FILES}
      VERBATIM
    )
    add_custom_target(native_ui_compiled_editor_native DEPENDS ${PRIMESTRUCT_COMPILED_EDITOR_NATIVE})
    add_dependencies(PrimeStruct_native_ui_tests native_ui_compiled_editor_native)
    target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
      PRIMESTRUCT_COMPILED_EDITOR_NATIVE="${PRIMESTRUCT_COMPILED_EDITOR_NATIVE}")
  endif()
  primestructEnableWarnings(PrimeStruct_native_ui_tests)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.headless"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_headless
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_headless
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The one shortcut parser the backends map from (include/primec/ui/NativeUiShortcut.h).
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.shortcut"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_shortcut
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_shortcut
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The backend contract of the native UI ABI, written against the C calls only (docs/NativeUiPlan.md section 9).
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.contract"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_contract
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_contract
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 1500 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.markdown"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_markdown
    COMMAND ${testCommand})
  primestructWatchedCommand(testCommand 1500 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.markdown_edit"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_markdown_edit
    COMMAND ${testCommand})
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.bindings"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_bindings
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_bindings
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.stdlib"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_stdlib
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_stdlib
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The editor scenarios and the editor acceptance suite (TODO-5552..5554); `ctest -R native_ui_editor` runs both.
  # Each case used to compile the editor again (739 s of a loaded gate for the scenarios, and the acceptance entry ran
  # them a second time); now each process compiles it once and the two suites take 11 s and 8 s alone.
  # 79 cases, 10.5 s alone as one entry: two shards (each compiles the editor, 2.3 s, once).
  primestructAddDoctestShards(PrimeStruct_native_ui_editor PrimeStruct_native_ui_tests 79 40 300
                              "--test-suite=primestruct.ui.editor")
  # File > Open Folder... (TODO-6341): the folder tree beside the tabs, watched; 18 cases, each also run by the compiled editors.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.editor_folder"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_editor_folder
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_editor_folder
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The outline of an opened project rebuilt in a background process (TODO-6382); 10 cases, each also run by the compiled editors.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.editor_outline"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_editor_outline
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_editor_outline
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The box view of development mode (TODO-6337): the outline drawn with native display components, a click entering a box or
  # opening a leaf's source at its line, a new outline replacing the view; each case also run by the compiled editors.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.editor_boxview"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_editor_boxview
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_editor_boxview
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The display calls of the UI ABI (boxes, labels, badges, the click event, go to line) on the headless backend.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.display"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_display
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_display
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The process calls of the UI ABI on the headless backend and the stdlib's BackgroundRun.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.process"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_process
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_process
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  # The real child processes of the UI backends (ProcessHost), against /bin/sh and a few POSIX tools.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.process_host"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_process_host
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_process_host
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
    add_executable(PrimeStruct_os_macos_tests
      tests/unit/test_main.cpp
      tests/unit/os/test_os_macos_shims.cpp
      stdlib/std/os/os_posix.cpp
      stdlib/std/os/os_macos.mm
    )
    set_target_properties(PrimeStruct_os_macos_tests PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
    target_include_directories(PrimeStruct_os_macos_tests PRIVATE include third_party ${CMAKE_SOURCE_DIR})
    target_link_libraries(PrimeStruct_os_macos_tests PRIVATE "-framework Foundation")
    primestructEnableWarnings(PrimeStruct_os_macos_tests)
    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_os_macos_tests>
              "--test-suite=primestruct.os.macos_shims"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_os_macos_shims
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_os_macos_shims
                         PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  endif()
  # File > Reload: the current tab reads its file again, and opening a file already in a tab checks it; 11 cases, each also run by the compiled editors.
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.editor_reload"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_editor_reload
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_editor_reload
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.editor_acceptance"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_native_ui_editor_acceptance
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_editor_acceptance
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
  if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
    # Bundles an example, runs it against AppKit in snapshot mode and checks the
    # PNG of the laid-out window (needs a window-server session). The windows are invisible and never take the
    # keyboard focus; set
    # PRIMESTRUCT_SKIP_UI_WINDOWS=1 to skip these drivers, PRIMESTRUCT_TEST_UI_INTRUSIVE=1 to also run the
    # open-menu steps (cmake/NativeUiTestGuards.cmake).
    # One entry per part of the driver (a handful of snapshot runs each), so each stays well inside its limit
    # on a loaded machine.
    # The editor is compiled and bundled once for the parts and scroll entries that run it (a CTest fixture), and
    # unregistered from Launch Services and deleted after them.
    set(appkitEditorDir ${CMAKE_BINARY_DIR}/native_ui_appkit_smoke/editor_bundle)
    foreach(bundleStep editor_bundle editor_bundle_cleanup)
      add_test(
        NAME PrimeStruct_native_ui_appkit_${bundleStep}
        COMMAND ${CMAKE_COMMAND}
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DBUILD_DIR=${CMAKE_BINARY_DIR}
                -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_appkit_smoke/${bundleStep}_work
                -DEDITOR_DIR=${appkitEditorDir}
                -DPART=${bundleStep}
                -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiAppKitSmokeTest.cmake
      )
      set_tests_properties(PrimeStruct_native_ui_appkit_${bundleStep}
                           PROPERTIES TIMEOUT 300 SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
    endforeach()
    set_tests_properties(PrimeStruct_native_ui_appkit_editor_bundle
                         PROPERTIES FIXTURES_SETUP native_ui_appkit_editor)
    set_tests_properties(PrimeStruct_native_ui_appkit_editor_bundle_cleanup
                         PROPERTIES FIXTURES_CLEANUP native_ui_appkit_editor)
    foreach(smokePart hello orphan editor_views editor_scroll editor_scroll_uneven run files open settings file_types toolbar
                        toolbar_table)
      add_test(
        NAME PrimeStruct_native_ui_appkit_smoke_${smokePart}
        COMMAND ${CMAKE_COMMAND}
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DBUILD_DIR=${CMAKE_BINARY_DIR}
                -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_appkit_smoke/${smokePart}
                -DEDITOR_DIR=${appkitEditorDir}
                -DPART=${smokePart}
                -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiAppKitSmokeTest.cmake
      )
      set_tests_properties(PrimeStruct_native_ui_appkit_smoke_${smokePart}
                           PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                           SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
      if(smokePart MATCHES "^(editor_views|editor_scroll|editor_scroll_uneven|files|open)$")
        set_tests_properties(PrimeStruct_native_ui_appkit_smoke_${smokePart}
                             PROPERTIES FIXTURES_REQUIRED native_ui_appkit_editor)
      endif()
    endforeach()
    # The folder watch on the real FSEvents, with no window: the probe starts the app in snapshot mode (never active,
    # nothing on screen), watches a scratch folder inside the build directory and waits for each event it causes. A
    # probe that stops getting events is ended by the watchdog's silence limit (docs/TestWatchdog.md).
    primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_folder_watch_probe>)
    add_test(NAME PrimeStruct_native_ui_appkit_folder_watch COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_native_ui_appkit_folder_watch
                         PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                         ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_folder_watch/unused.png;PRIMESTRUCT_FOLDER_WATCH_PROBE_DIR=${CMAKE_BINARY_DIR}/native_ui_folder_watch/scratch")
    # The child processes on the real backend, with no window: the probe starts /bin/sh, /bin/cat and /bin/sleep and waits for
    # each event; one that stops getting events is ended by the watchdog's silence limit.
    primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_process_probe>)
    add_test(NAME PrimeStruct_native_ui_appkit_process COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_native_ui_appkit_process
                         PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                         ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_process/unused.png")
    # The folder tree on the real NSOutlineView, with no window on screen: the probe makes a window it never shows,
    # reads the rows (and the icon each shows), opens folders, chooses files and waits for the events.
    primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_tree_probe>)
    add_test(NAME PrimeStruct_native_ui_appkit_tree COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_native_ui_appkit_tree
                         PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                         ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_tree/unused.png;PRIMESTRUCT_TREE_PROBE_DIR=${CMAKE_BINARY_DIR}/native_ui_tree/scratch")
    # The first visible line of the text view on the real NSTextView, with no window on screen: scroll a long text, read
    # the line at the top, read a file again and set the line back, load a shorter file.
    primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_text_scroll_probe>)
    add_test(NAME PrimeStruct_native_ui_appkit_text_scroll COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_native_ui_appkit_text_scroll
                         PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                         ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_text_scroll/unused.png;PRIMESTRUCT_TEXT_SCROLL_PROBE_DIR=${CMAKE_BINARY_DIR}/native_ui_text_scroll/scratch")
    # The preview's scroll modes (independent, linear, by block, with the cursor): scroll a view, move the
    # cursor, type, and assert where both views end up (docs/PreviewScrollTests.md). One entry per mode.
    foreach(scrollMode independent linear blocks_follow blocks_ends cursor_moves cursor_edits memory)
      add_test(
        NAME PrimeStruct_native_ui_appkit_scroll_${scrollMode}
        COMMAND ${CMAKE_COMMAND}
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DBUILD_DIR=${CMAKE_BINARY_DIR}
                -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_appkit_scroll/${scrollMode}
                -DEDITOR_DIR=${appkitEditorDir}
                -DPART=${scrollMode}
                -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiAppKitScrollTest.cmake
      )
      set_tests_properties(PrimeStruct_native_ui_appkit_scroll_${scrollMode}
                           PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                           FIXTURES_REQUIRED native_ui_appkit_editor
                           SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
    endforeach()
    # The same programs compiled to native executables (no VM, no bytecode). One entry per part (TODO-6026): together
    # they took 32 s alone and were killed after 531 s in a loaded gate (the compiled editor is built in only one).
    foreach(compiledAppPart hello handlers preview_pane editor_build editor editor_session bundle)
      # The three editor parts share a directory: editor_build compiles into it, the others run what it built.
      set(compiledAppDir ${compiledAppPart})
      if(compiledAppPart MATCHES "^editor")
        set(compiledAppDir editor)
      endif()
      add_test(
        NAME PrimeStruct_native_ui_compiled_app_${compiledAppPart}
        COMMAND ${CMAKE_COMMAND}
                -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
                -DBUILD_DIR=${CMAKE_BINARY_DIR}
                -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_compiled_app/${compiledAppDir}
                -DPART=${compiledAppPart}
                -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiCompiledAppTest.cmake
      )
      set_tests_properties(PrimeStruct_native_ui_compiled_app_${compiledAppPart}
                           PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                           SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
      if(compiledAppPart STREQUAL "editor_build")
        set_tests_properties(PrimeStruct_native_ui_compiled_app_editor_build
                             PROPERTIES FIXTURES_SETUP native_ui_compiled_editor)
      elseif(compiledAppPart MATCHES "^(editor|editor_session)$")
        set_tests_properties(PrimeStruct_native_ui_compiled_app_${compiledAppPart}
                             PROPERTIES FIXTURES_REQUIRED native_ui_compiled_editor)
      endif()
    endforeach()
  endif()
  # The launch guard (TODO-5603): hello_window and PrimeScroll, built natively, may load only a few images more than
  # a plain AppKit program (cmake/NativeUiStartupGuardTest.cmake). Snapshot mode: nothing shows on screen.
  foreach(guardApp hello editor)
    add_test(
      NAME PrimeStruct_native_ui_startup_guard_${guardApp}
      COMMAND ${CMAKE_COMMAND}
              -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
              -DBUILD_DIR=${CMAKE_BINARY_DIR}
              -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_startup_guard/${guardApp}
              -DAPP=${guardApp}
              -DGUARD_ENABLED=$<AND:$<BOOL:${PRIMESTRUCT_BUILD_NATIVE_UI}>,$<BOOL:${APPLE}>>
              -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiStartupGuardTest.cmake
    )
    set_tests_properties(PrimeStruct_native_ui_startup_guard_${guardApp}
                         PROPERTIES TIMEOUT 600 RESOURCE_LOCK native_ui_appkit
                         SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
  endforeach()

  # The reference editor of the launch-time harness: builds with clang++ and writes its phase marks in
  # snapshot mode (cmake/LaunchBenchReferenceEditorTest.cmake). Nothing shows on screen; times are not checked.
  add_test(
    NAME PrimeStruct_launch_bench_reference_editor
    COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DWORK_DIR=${CMAKE_BINARY_DIR}/launch_bench_reference_editor
            -DGUARD_ENABLED=$<AND:$<BOOL:${PRIMESTRUCT_BUILD_NATIVE_UI}>,$<BOOL:${APPLE}>>
            -P ${CMAKE_SOURCE_DIR}/cmake/LaunchBenchReferenceEditorTest.cmake
  )
  set_tests_properties(PrimeStruct_launch_bench_reference_editor
                       PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                       SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")

  set(PrimeStructBackendAllTestSources
    tests/unit/ir_pipeline/test_ir_pipeline.cpp
    tests/unit/ir_pipeline/serialization/test_ir_pipeline_serialization_calls.cpp
    tests/unit/ir_pipeline/serialization/test_ir_pipeline_serialization_control_flow.cpp
    tests/unit/ir_pipeline/serialization/test_ir_pipeline_serialization_structs.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_validator_accepts_lowered_canonical_module.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_validator_accepts_lowered_canonical_module_part2.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_entry_setup_step_resolves_entry_metadata.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_expr_kind_call_base_setup_infers_try_from_indexed_borrowed_and_po.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_expr_kind_call_base_setup_infers_try_from_indexed_borrowed_and_po_part2.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_call_return_setup_resolves_namespaced_capacity_definition_directl.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_call_return_setup_resolves_canonical_namespaced_map_access_direct.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_get_return_info_step_reports_missing_definitions.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_expr_kind_dispatch_infers_try_from_indexed_map_tryat_args_pack_lo.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inference_expr_kind_dispatch_infers_try_from_indexed_map_tryat_args_pack_lo_part2.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_collection_helper_rewrite_guards.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statements_calls_step_validates_dependencies.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_call_return_value_step_emits_expected_instructions.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_expr_emit_setup_dispatches_upload_readback_passthrough_step.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_emitter_expr_control_if_branch_emit_step_composes_value_and_handlers.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_semantics_validate_source_delegation_stays_stable.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_semantics_validator_public_contracts.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_shared_types_key_value_args_pack_predicates.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_source_delegation_stays_stable.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_source_delegation_stays_stable_part2.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_build_bundled_entry_call_setup.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_field_binding_helpers_resolve_layout_bindings.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_return_helpers_reject_canonical_fallback_from_alias_defs_without_ret.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_return_helpers_keep_map_tryat_alias_precedence.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_layout_helpers_compute_uncached_diagnostics.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_dispatch_inline_call_with_count_fallbacks.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_dispatch_inline_calls_with_locals.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_keep_explicit_map_helpers_out_of_native_builtin_emission.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_dispatch_native_call_tail_orchestration.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_dispatch_buffer_and_native_tail_wrappers.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_emit_builtin_array_access.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_call_helpers_emit_map_lookup_loop_search_scaffold.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_on_error_helpers_wire_definition_handlers.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_uninitialized_type_helpers_build_bundled_program_entry_return_runtime_and_setup.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_resolves_method_definitions_from_receiver_targets.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_resolves_indexed_args_pack_pointer_map_receivers.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_allows_count_capacity_receiver_probing.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_resolves_indexed_args_pack_struct_receiver_methods_from_variants.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_keeps_reject_diagnostics_for_canonical_map_helper_receive.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_rejects_wrapper_string_slash_method_access_primitive_fall.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_keeps_builtin_array_count_fallback_and_rejects_bare_vecto.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_resolves_direct_definition_call_return_kinds_via_removed.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_skips_explicit_vector_helper_call_routing.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_rejects_canonical_map_access_fallback_to_compatibility_de.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_type_helper_resolves_builtin_like_count_call_methods.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_helpers_classifies_builtin_method_call_targets.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_struct_arg_helper_reports_diagnostics.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_aliases_pure_fileerror_variadic_forwarding.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_rejects_borrowed_fileerror_variadic_alias_type_mismatch.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_materializes_borrowed_result_variadic_args_packs.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_rejects_variadic_reference_packs_without_location_forwa.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_materializes_borrowed_array_variadic_args_packs.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_materializes_pointer_array_variadic_args_packs.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_materializes_pointer_soa_vector_variadic_args_packs.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_materializes_borrowed_vector_variadic_args_packs.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_rejects_borrowed_vector_variadic_alias_type_mismatch.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_inline_param_helper_aliases_pure_map_variadic_forwarding.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_type_helpers_infer_struct_return_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_type_helpers_resolve_struct_slot_layouts_from_definition_fields.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_struct_type_helpers_skip_unsupported_struct_value_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_uninitialized_type_helpers_infer_call_target_struct_paths_with_visited_fiel.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_uninitialized_type_helpers_resolve_field_storage_access.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_uninitialized_type_helpers_build_storage_resolver_from_definition_field_ind.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_count_access_helpers_build_bundled_entry_count_setup.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_count_access_helpers_emit_count_access_calls.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_count_access_helpers_emit_count_access_calls_part2.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_runtime_error_helpers_emit_fileerror_why_call_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_inference_helper_rejects_invalid_pointer_targets.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_inference_helper_resolves_reordered_named_access_kinds.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_inference_helper_handles_non_math_and_invalid_math_calls.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_setup_inference_helper_handles_invalid_comparison_operator_calls.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_binding_helper_classifies_variadic_fileerror_parameters.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_binding_helper_classifies_variadic_struct_reference_parameters.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_binding_helper_emits_runtime_string_call_bindings.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_binding_helper_validates_print_statement_builtin_diagnostics.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_semantic_facts_before_lowerer.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_direct_calls_helper_lowerer_core_method_and_direct_call_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_direct_calls_helper_lowerer_collection_and_soa_receiver_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_direct_calls_helper_lowerer_maps_pack_alias_and_wrapped_receiver_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_direct_calls_helper_lowerer_builtin_vector_alias_and_wrapper_dispatch_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_buffer_store_emission_source_delegation_stays.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_validates_direct_call_diagnostics.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_statement_call_helper_validates_function_table_diagnostics.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_recursion_analysis.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_definition_path_index.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_pow_helper_rejects_mixed_signed_unsigned_operands.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_conversions_helper_rejects_immutable_assign_target.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_result_helpers_try_emit_result_ok_method_calls.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_result_helpers_resolve_file_handle_result_payload_metadata.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_result_helpers_resolve_final_if_result_and_then_metadata.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_result_helpers_resolve_indexed_dereferenced_args_pack_result_references.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_result_helpers_try_emit_result_why_method_calls.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_result_helpers_emit_result_why_with_composed_ops.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_flow_helpers_emit_counted_loop_scaffolding.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_flow_helpers_resolve_buffer_load_info.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_file_write_helpers_resolve_write_opcodes.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_file_write_helpers_emit_write_bytes_loops.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_lowerer_string_call_helpers_handle_call_expression_paths.cpp
    tests/unit/ir_pipeline/validation/test_ir_pipeline_validation_ir_validator_wasm_target_accepts_heap_alloc_effects_and_capabilities.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_method_calls_and_argv.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_numbers.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_numbers_part2.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_basics.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_results.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_file_errors.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_file_handles.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_borrowed_vectors.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_collection_refs.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_pointer_refs.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_field_refs_and_maps.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_pointer_maps.cpp
    tests/unit/ir_pipeline/conversions/test_ir_pipeline_conversions_variadic_pointer_vectors.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_entry_args.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_gpu.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_pointers.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_type_resolution_parity.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_architecture.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_cpp_vm.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_graph_contexts.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_graph_utilities.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_glsl.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_native_semantic_product_result.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_lowerer_product_rejects.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_lowerer_product_rejects_part2.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_lowerer_semantic_product_rejects.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_lowerer_semantic_product_rejects_part2.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_pipeline_benchmark_compile.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_pipeline_benchmark_compile_part2.cpp
    tests/unit/vm/test_vm_debug_session.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_external_tooling.cpp
    tests/unit/ir_pipeline/test_ir_pipeline_cpp_precompiled_header.cpp
    tests/unit/ir_pipeline/to_cpp/test_ir_pipeline_to_cpp.cpp
    tests/unit/ir_pipeline/to_glsl/test_ir_pipeline_to_glsl.cpp
    tests/unit/ir_pipeline/to_glsl/test_ir_pipeline_to_glsl_runtime.cpp
    tests/unit/ir_pipeline/wasm/test_ir_pipeline_wasm.cpp
    tests/unit/ir_pipeline/wasm/test_ir_pipeline_wasm_fma.cpp
    tests/unit/ir_pipeline/wasm/test_ir_pipeline_wasm_wasi.cpp
    tests/unit/compile_run/test_compile_run_benchmark_harness.cpp
    tests/unit/compile_run/test_compile_run_benchmark_harness_part2.cpp
    tests/unit/compile_run/test_compile_run_benchmark_harness_part3.cpp
    tests/unit/compile_run/bindings/test_compile_run_bindings_and_examples.cpp
    tests/unit/compile_run/bindings/test_compile_run_bindings_basic.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_browser_smoke.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_demo_script_args.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_demo_script_core.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_docs.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_docs_commands.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_docs_locks_roadmap_and_collections.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_docs_locks_todo_queue_and_skip_debt.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_docs_locks_ui_graphics_and_stdlib.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_language_levels.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_metal_and_browser_hosts.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_metal_smoke_and_borrows.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_native_launcher.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_native_visual.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_spinning_cube_native.cpp
    tests/unit/compile_run/examples/test_compile_run_examples_spinning_cube_runtime.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_core_behaviors.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_lambda_mutator_resolution.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_namespaced_vector_push_and_count_helpers.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_map_access_and_collection_rewrites.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_vector_receiver_metadata_resolution.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_vector_alias_template_forwarding.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_namespaced_vector_map_helper_resolution.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_canonical_map_helper_calls.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_wrapper_map_count_sugar.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_map_count_and_wrapper_capacity.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_local_vector_count_receiver_resolution.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_string_receiver_vector_access.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_compatibility_chain_forwarding_rejections.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_canonical_map_method_forwarding.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_vector_capacity_receiver_resolution.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_explicit_vector_count_capacity_helpers.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_vector_access_slash_alias_helpers.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_explicit_vector_mutator_statement_helpers.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_wrapper_map_count_and_string_fallback.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_wrapper_direct_call_receiver_fallbacks.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_matrix_quaternion_support.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_loop_sugar_runtime.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_variadic_file_packs.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_variadic_pointer_pack_access.cpp
    tests/unit/compile_run/emitters/test_compile_run_emitters_variadic_reference_pack_access.cpp
    tests/unit/compile_run/test_compile_run_generic_requirements.cpp
    tests/unit/compile_run/test_compile_run_glsl.cpp
    tests/unit/compile_run/imports/test_compile_run_imports_versions.cpp
    tests/unit/compile_run/imports/test_compile_run_imports_blocks.cpp
    tests/unit/compile_run/imports/test_compile_run_imports_operations.cpp
    tests/unit/compile_run/imports/test_compile_run_imports_operations_part2.cpp
    tests/unit/compile_run/test_compile_run_lazy_stdlib_imports.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_argv.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_array_and_pointer_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_buffer_and_collection_wrappers.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_error_and_file_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_file_and_struct_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_image_io_ppm_buffer.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_image_io_png_grayscale_filters.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_image_io_png_advanced_filters.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_image_io_png_16bit_interlaced.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_map_and_vector_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_reference_and_uninitialized_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_result_and_vector_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_result_payloads_and_strings.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_runtime_and_ir_paths.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_strings_and_frames.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_core_vector_and_experimental_map_variadics.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_alias_diagnostics_vector_wrapper.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_alias_diagnostics_method_alias.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_arrays_and_aliases.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_auto_inferred_helper_precedence.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_canonical_count_shadows.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_canonical_map_helpers.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_experimental_maps_and_helpers.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_experimental_maps_and_helpers_part2.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_map_literals_and_string_keys.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_mutators_and_limits_auto_inferred.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_mutators_and_limits_reserve_shrink.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_shadow_precedence_and_counts.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_shims_maps_vector_method_access.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_shims_maps_retired_at.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_shims_maps_retired_sept.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_shims_vectors.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_user_shadow_methods_array_at.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_user_shadow_methods_vector_push.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_vector_alias_rejects_capacity.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_vector_alias_rejects_helper.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_wrapper_rejects_maps.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_wrapper_rejects_vectors.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_collections_wrapper_shadow_precedence.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_control.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_imports.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_math_numeric.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_maybe.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_pointers.cpp
    tests/unit/compile_run/native_backend/test_compile_run_native_backend_uninitialized.cpp
    tests/unit/compile_run/test_compile_run_reflection_codegen.cpp
    tests/unit/compile_run/test_compile_run_reflection_codegen_runtime.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_argv.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_collective.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_basic.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_contracts_and_cli.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_debug_and_docs.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_demo_scripts.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_gfx_end_to_end.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_gfx_entrypoints.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_gfx_imports.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_core.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_limits.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_profiles.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_wasi_core.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_wasi_png_decode.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_wasi_png_interlaced.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_core_wasm_wasi_png_write.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_ring_buffer.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_wasm_node.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_debug_tasks.cpp
    tests/unit/compile_run/smoke/test_compile_run_smoke_debug_columns.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_core_lists.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_stable_multi_parse.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_robustness.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_intra_def_multi_semantic.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_index_arg_type.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_method_count_missing_arg.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_count_call_pair_arg_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_count_mixed_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_method_mixed_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_count_call_pair_arg_type.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_count_call_pair_arg_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_method_missing_arg.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_wrapper_count_extra_arg.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_stable_multi_semantic.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_at_unsafe.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_count_capacity.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_method_count_capacity.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_count_mixed_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_method_call_pair.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_count_pair_arg_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_count_call_pair.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_method_mixed_shape.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_exec_method_missing_arg.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_emit_structured_semantic.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_stdlib_span.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_lowering_locations.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_source_columns.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_diagnostics_imported_snippets.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_dumps.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_dumps_part2.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_misc.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_allow_effects.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_allow_import.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_emit_deps.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_emit_interface.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_emit_outline.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_emit_lib.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_library_consume.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_library_link.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_library_uses.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_library_corpus.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_library_stdlib.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_profile.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_namespace_definitions.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_runtime_if.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_semantic_rules.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_summary_transform.cpp
    tests/unit/compile_run/text_filters/test_compile_run_text_filters_text_rules.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_bounds.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_basic.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_runtime.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_results_basic.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_results_structs.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_result_exit_codes.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_file_helpers.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_gfx_helpers.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_core_variadics.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_cursor.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_reference_capability.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_slice_capability.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_array_and_wrapper_shadows.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_core_aliases.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_map_vector_shadows.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_map_wrapper_shadows.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_method_aliases_templated_wrapper.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_method_aliases_field_expression.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_shim_maps_vector_new.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_shim_maps_reject_triple.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_shim_maps_reject_quint.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_vector_aliases_bare_map.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_vector_aliases_template_forwarding.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_vector_limits_pop_shadow.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_vector_limits_push_limit.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_vector_shadow_access.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_reject_count_soa_helper_public_runs.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_reject_count_soa_experimental_runs_borrowed.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_reject_count_map_experimental_runs_wrapped.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_reject_count_map_vector_canonical_runs.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_reject_count_templated_temporary_runs_wrapper.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_user_shadow.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_collections_wrapper_temporaries_templated.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_gpu.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_maps.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_map_wrapper.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_math.cpp
    tests/unit/compile_run/test_compile_run_math_conformance.cpp
    tests/unit/compile_run/test_compile_run_math_conformance_part2.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_maybe.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_outputs.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_outputs_part2.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_uninitialized.cpp
    tests/unit/compile_run/vm/test_compile_run_vm_temporaries.cpp
  )

  set(PrimeStructBackendRuntimeTestSources
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_architecture.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_cpp_vm.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_graph_contexts.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_graph_utilities.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_glsl.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_native_semantic_product_result.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_lowerer_product_rejects.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_lowerer_product_rejects_part2.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_lowerer_semantic_product_rejects.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_lowerer_semantic_product_rejects_part2.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_pipeline_benchmark_compile.cpp
    tests/unit/ir_pipeline/backends/test_ir_pipeline_backends_registry_semantic_pipeline_benchmark_compile_part2.cpp
    tests/unit/ir_pipeline/to_cpp/test_ir_pipeline_to_cpp.cpp
    tests/unit/ir_pipeline/to_glsl/test_ir_pipeline_to_glsl.cpp
    tests/unit/ir_pipeline/to_glsl/test_ir_pipeline_to_glsl_runtime.cpp
    tests/unit/vm/test_vm_debug_session.cpp
    tests/unit/vm/test_vm_execution_kernel_boundary.cpp
  )

  set(PrimeStructCompileRunTestSources)
  foreach(source IN LISTS PrimeStructBackendAllTestSources)
    if (source MATCHES "^tests/unit/compile_run/.*test_compile_run_.*\\.cpp$")
      list(APPEND PrimeStructCompileRunTestSources "${source}")
    endif()
  endforeach()

  set(PrimeStructBackendIrTestSources ${PrimeStructBackendAllTestSources})
  list(REMOVE_ITEM PrimeStructBackendIrTestSources ${PrimeStructBackendRuntimeTestSources})
  list(REMOVE_ITEM PrimeStructBackendIrTestSources ${PrimeStructCompileRunTestSources})

  add_executable(PrimeStruct_backend_ir_tests
    tests/unit/test_main.cpp
    ${PrimeStructBackendIrTestSources}
  )
  add_executable(PrimeStruct_backend_runtime_tests
    tests/unit/test_main.cpp
    ${PrimeStructBackendRuntimeTestSources}
  )
  add_executable(PrimeStruct_compile_run_tests
    tests/unit/test_main.cpp
    ${PrimeStructCompileRunTestSources}
  )
  foreach(backendTestTarget IN ITEMS
          PrimeStruct_backend_ir_tests
          PrimeStruct_backend_runtime_tests
          PrimeStruct_compile_run_tests)
    target_include_directories(${backendTestTarget} PRIVATE third_party ${CMAKE_SOURCE_DIR})
    target_compile_definitions(${backendTestTarget} PRIVATE PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
    target_link_libraries(${backendTestTarget} PRIVATE primec_backend_registry_lib primec_ir_lib)
    primestructEnableWarnings(${backendTestTarget})
  endforeach()
  # TODO-5235: reset-per-TEST_CASE ships by default for this binary only.
  # PrimeStruct_backend_ir_tests is one of the two long-lived test binaries
  # this task's scope named (the other is PrimeStruct_semantics_tests below)
  # and is the only one that has passed two independent, full
  # PRIMESTRUCT_ARENA_POISON_AUDIT sweeps with zero hazards - see the
  # "2026-09-22" section of docs/CompilerArenaAllocator.md. Do not extend
  # PRIMEC_TEST_ARENA_RESET_PER_CASE to PrimeStruct_backend_runtime_tests,
  # PrimeStruct_compile_run_tests, or any other test binary without first
  # running the same sharded poison-audit sweep (scripts/run_arena_poison_audit.sh)
  # against it - none of the others have ever been audited.
  target_compile_definitions(PrimeStruct_backend_ir_tests PRIVATE PRIMEC_TEST_ARENA_RESET_PER_CASE)

  add_executable(PrimeStruct_semantics_tests
    tests/unit/test_main.cpp
    tests/unit/semantics/test_semantics.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_builtins.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_lifecycle.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_core.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_metadata.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_clear.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_compare.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_default.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_equal.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_serde.cpp
    tests/unit/semantics/capabilities/test_semantics_capabilities_structs_reflect_validate.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_assignments.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_core.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_core_transforms.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_control_flow.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_control_flow_borrowing.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_pointers.cpp
    tests/unit/semantics/bindings/test_semantics_bindings_struct_defaults.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_access.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_count_helpers_and_bare_map_calls.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_public_soa_helper_count.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_experimental_soa_field_view.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_column_storage_experimental_soa.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_helper_soa_validates_binding.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_container_error_and_result_helpers_to_aos_soa_helper_validates.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_soa_vector_builtins_named_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_temporary_access_resolution.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_user_array_helper_precedence.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_relocation_trivial_vector_elements.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_bare_vector_pop_helper_resolution.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_method_target_resolver_promotion_regressions.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_mutator_named_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_helper_reordered_expression.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_stdlib_map_constructor_resolution.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_experimental_map_result_payloads.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_experimental_map_deref_and_struct_storage.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_experimental_map_auto_inference.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_stdlib_map_constructor_parameter_shapes.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_field_bound_map_compatibility_calls.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_temporary_tryat_contains_inference.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_variadic_fileerror_and_file_handles.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_returned_map_method_resolution.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_namespaced_collection_statement_body_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_bare_map_call_form_statement_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_method_alias_struct_diagnostics.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_namespaced_alias_calls.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_alias_unknown_expected_forwarding.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_temporary_templated_vector_methods.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_capacity_alias_named_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_stdlib_push_auto_inference.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_map_compatibility_explicit_template_calls.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_returned_map_string_branch_paths.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_wrapper_returned_map_count_expression.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_vector_helper_call_form_named_receivers.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_collections_user_named_map_block_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_comparisons_literals.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_control_core.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_control_misc.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_named_args.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_numeric_builtins.cpp
    tests/unit/semantics/test_semantics_condensation_dag.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_effects.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_effects_part2.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_effects_part3.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_sendable.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_atomics.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_mutexes.cpp
    tests/unit/semantics/calls_and_flow/test_semantics_calls_and_flow_channels.cpp
    tests/unit/semantics/entry/test_semantics_entry_builtins_numeric.cpp
    tests/unit/semantics/entry/test_semantics_entry_entry.cpp
    tests/unit/semantics/entry/test_semantics_entry_executions.cpp
    tests/unit/semantics/entry/test_semantics_entry_math_imports.cpp
    tests/unit/semantics/entry/test_semantics_entry_operators.cpp
    tests/unit/semantics/entry/test_semantics_entry_tags.cpp
    tests/unit/semantics/test_semantics_enum.cpp
    tests/unit/semantics/test_semantics_lambdas.cpp
    tests/unit/semantics/test_semantics_struct_methods.cpp
    tests/unit/semantics/test_semantics_text_views.cpp
    tests/unit/semantics/test_semantics_type_aliases.cpp
    tests/unit/semantics/test_semantics_move.cpp
    tests/unit/semantics/test_semantics_intra_body_call_diagnostics.cpp
    tests/unit/semantics/test_semantics_on_error_handler_shape.cpp
    tests/unit/semantics/test_semantics_effect_inference.cpp
    tests/unit/semantics/test_semantics_collection_path_predicates.cpp
    tests/unit/semantics/test_semantics_type_text.cpp
    tests/unit/semantics/test_semantics_math_names.cpp
    tests/unit/semantics/test_semantics_call_names.cpp
    tests/unit/semantics/test_semantics_never_return.cpp
    tests/unit/semantics/test_semantics_transitive_collection_imports.cpp
    tests/unit/semantics/test_semantics_numeric_software.cpp
    tests/unit/semantics/test_semantics_strongly_connected_components.cpp
    tests/unit/semantics/test_semantics_struct_helpers.cpp
    tests/unit/semantics/test_semantics_sum_types.cpp
    tests/unit/semantics/test_semantics_traits.cpp
    tests/unit/semantics/test_semantics_type_packs.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_require_predicates_facts_ct_if.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_targets_semantic_product_soa.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_targets_semantic_product_soa_part2.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_semantic_product_publishes_ids.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_semantic_product_publishes_ids_part2.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_graph_snapshots_formatter_module_fact_semantic.cpp
    tests/unit/semantics/type_resolution/test_semantics_type_resolution_return_solver.cpp
    tests/unit/semantics/test_semantics_symbol_interner.cpp
    tests/unit/semantics/test_semantics_uninitialized_fields.cpp
    tests/unit/semantics/test_semantics_construction_only_fields.cpp
    tests/unit/semantics/test_semantics_read_only_roots.cpp
    tests/unit/semantics/entry/test_semantics_entry_parameters.cpp
    tests/unit/semantics/entry/test_semantics_entry_return_inference.cpp
    tests/unit/semantics/entry/test_semantics_entry_resolution.cpp
    tests/unit/semantics/entry/test_semantics_entry_transforms.cpp
    tests/unit/semantics/test_semantics_definition_prepass.cpp
    tests/unit/semantics/test_semantics_definition_partitioner.cpp
    tests/unit/semantics/test_semantics_imports.cpp
    tests/unit/semantics/test_semantics_maybe.cpp
    tests/unit/semantics/result_helpers/test_semantics_result_helpers.cpp
    tests/unit/semantics/result_helpers/test_semantics_result_helpers_file.cpp
    tests/unit/semantics/result_helpers/test_semantics_result_helpers_errors.cpp
    tests/unit/semantics/result_helpers/test_semantics_result_helpers_gfx.cpp
    tests/unit/semantics/test_semantics_collection_spelling_classifier.cpp
    tests/unit/semantics/test_semantics_receiver_element_family_classifier.cpp
    tests/unit/semantics/test_semantics_builtin_array_access_name_classifier.cpp
    tests/unit/semantics/test_semantics_trait_wrapper_helpers.cpp
  )
  target_include_directories(PrimeStruct_semantics_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_semantics_tests PRIVATE primec_ir_lib)
  primestructEnableWarnings(PrimeStruct_semantics_tests)
  # TODO-5235: reset-per-TEST_CASE ships by default for this binary too -
  # see the matching comment above PrimeStruct_backend_ir_tests's own
  # target_compile_definitions call. Do not extend this to any other test
  # binary without an independent poison-audit sweep first.
  target_compile_definitions(PrimeStruct_semantics_tests PRIVATE PRIMEC_TEST_ARENA_RESET_PER_CASE)

  add_executable(PrimeStruct_text_filter_tests
    tests/unit/test_main.cpp
    tests/unit/text_filter/test_text_filter_helpers.cpp
    tests/unit/text_filter/test_text_filter_transform_rules.cpp
    tests/unit/text_filter/test_text_filter_pipeline_basics.cpp
    tests/unit/text_filter/test_text_filter_pipeline_rewrites.cpp
    tests/unit/text_filter/test_text_filter_pipeline_implicit_utf8.cpp
    tests/unit/text_filter/test_text_filter_pipeline_implicit_i32.cpp
    tests/unit/text_filter/test_text_filter_pipeline_collections.cpp
    tests/unit/text_filter/test_text_filter_offset_map.cpp
  )
  target_include_directories(PrimeStruct_text_filter_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_text_filter_tests PRIVATE primec_frontend_lib)
  primestructEnableWarnings(PrimeStruct_text_filter_tests)

  add_executable(PrimeStruct_parser_tests
    tests/unit/test_main.cpp
    tests/unit/parser/test_parser_basic_block_control_flow.cpp
    tests/unit/parser/test_parser_basic_control_flow.cpp
    tests/unit/parser/test_parser_basic_definitions_core.cpp
    tests/unit/parser/test_parser_basic_definition_execution.cpp
    tests/unit/parser/test_parser_basic_definition_transforms.cpp
    tests/unit/parser/test_parser_basic_expr_forms.cpp
    tests/unit/parser/test_parser_basic_literals.cpp
    tests/unit/parser/test_parser_basic_parser_helpers.cpp
    tests/unit/parser/test_parser_basic_semantic_transforms_index_template.cpp
    tests/unit/parser/test_parser_basic_semantic_transforms_nested_indexed.cpp
    tests/unit/parser/test_parser_basic_sugar.cpp
    tests/unit/parser/test_parser_errors.cpp
    tests/unit/parser/test_parser_errors_more_identifiers.cpp
    tests/unit/parser/test_parser_errors_more_punctuation.cpp
    tests/unit/parser/test_parser_errors_more_literals.cpp
    tests/unit/parser/test_parser_errors_more_named_args.cpp
    tests/unit/parser/test_parser_errors_more_transforms.cpp
    tests/unit/parser/test_parser_errors_more_transforms_canonical.cpp
    tests/unit/parser/test_stdlib_symbol_manifest.cpp
    tests/unit/parser/test_execution_parsing.cpp
    tests/unit/parser/test_execution_whitespace.cpp
    tests/unit/parser/test_template_parsing.cpp
  )
  target_include_directories(PrimeStruct_parser_tests PRIVATE third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_parser_tests PRIVATE primec_frontend_lib)
  primestructEnableWarnings(PrimeStruct_parser_tests)

  if(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE)
    add_executable(PrimeStruct_semantics_tsan_smoke
      tests/unit/test_main.cpp
      tests/unit/semantics/test_semantics_tsan_smoke.cpp
    )
    target_include_directories(PrimeStruct_semantics_tsan_smoke PRIVATE third_party ${CMAKE_SOURCE_DIR})
    target_link_libraries(PrimeStruct_semantics_tsan_smoke PRIVATE primec_ir_lib)
    primestructEnableWarnings(PrimeStruct_semantics_tsan_smoke)

    add_executable(PrimeStruct_embed_tsan_smoke
      tests/unit/test_main.cpp
      tests/unit/embed/test_embed_tsan_smoke.cpp
    )
    target_include_directories(PrimeStruct_embed_tsan_smoke PRIVATE third_party ${CMAKE_SOURCE_DIR} tests/unit/embed)
    target_link_libraries(PrimeStruct_embed_tsan_smoke PRIVATE primec_embed_lib)
    primestructEnableWarnings(PrimeStruct_embed_tsan_smoke)
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_embed_tsan_smoke>
              "--test-suite=primestruct.embed.tsan_smoke"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_embed_tsan_smoke
      COMMAND ${testCommand})
    set_tests_properties(
      PrimeStruct_embed_tsan_smoke
      PROPERTIES TIMEOUT 600 LABELS "optional-ci;tsan")

    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_semantics_tsan_smoke>
              "--test-suite=primestruct.semantics.tsan_smoke"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_semantics_tsan_smoke
      COMMAND ${testCommand})
    set_tests_properties(
      PrimeStruct_semantics_tsan_smoke
      PROPERTIES TIMEOUT 300 LABELS "optional-ci;tsan")
  endif()

  set(PrimeStructMiscTestSuites
    primestruct.dumps.ast_ir
    primestruct.dumps.namespace
    primestruct.imports.errors
    primestruct.imports.multiple
    primestruct.imports.resolver
    primestruct.lexer
    primestruct.printers.manual
    primestruct.scene.renderer
    primestruct.semantics.manual
    primestruct.stdlib.map_ownership
    primestruct.ir_printer
    primestruct.diagnostics.codes
    primestruct.dumps.normalization
    primestruct.options.optimization
    primestruct.stdlib.collection_struct_annotation_detection
    primestruct.stdlib.collection_registry_dynamic_discovery
  )

  set(PrimeStructBackendIrTestSuites
    primestruct.ir.pipeline.serialization
    primestruct.ir.pipeline.pointers
    primestruct.ir.pipeline.conversions
    primestruct.ir.pipeline.entry_args
    primestruct.ir.pipeline.type_resolution_parity
    primestruct.ir.pipeline.gpu
    primestruct.ir.pipeline.validation
  )

  set(PrimeStructBackendRuntimeTestSuites
    primestruct.ir.pipeline.backends.registry
    primestruct.ir.pipeline.backends.glsl
    primestruct.ir.pipeline.backends.cpp_vm
    primestruct.ir.pipeline.to_cpp
    primestruct.ir.pipeline.to_glsl
    primestruct.vm.debug.session
    primestruct.vm.execution.kernel
  )

  set(PrimeStructBackendTestSuites
    ${PrimeStructBackendIrTestSuites}
    ${PrimeStructBackendRuntimeTestSuites}
  )

  set(PrimeStructSemanticsTestSuites
    primestruct.semantics.entry
    primestruct.semantics.resolution
    primestruct.semantics.parameters
    primestruct.semantics.return_inference
    primestruct.semantics.operators
    primestruct.semantics.math_imports
    primestruct.semantics.tags
    primestruct.semantics.builtins_numeric
    primestruct.semantics.executions
    primestruct.semantics.transforms
    primestruct.semantics.effects
    primestruct.semantics.struct_transforms
    primestruct.semantics.builtin_calls
    primestruct.semantics.bindings.core
    primestruct.semantics.bindings.pointers
    primestruct.semantics.bindings.assignments
    primestruct.semantics.bindings.control_flow
    primestruct.semantics.bindings.struct_defaults
    primestruct.semantics.struct_helpers
    primestruct.semantics.result_helpers
    primestruct.semantics.calls_flow.control
    primestruct.semantics.calls_flow.collections
    primestruct.semantics.calls_flow.access
    primestruct.semantics.calls_flow.named_args
    primestruct.semantics.calls_flow.numeric_builtins
    primestruct.semantics.calls_flow.comparisons_literals
    primestruct.semantics.calls_flow.effects
    primestruct.semantics.calls_flow.sendable
    primestruct.semantics.calls_flow.atomics
    primestruct.semantics.calls_flow.mutexes
    primestruct.semantics.calls_flow.channels
    primestruct.semantics.enum
    primestruct.semantics.imports
    primestruct.semantics.lambdas
    primestruct.semantics.struct_methods
    primestruct.semantics.text_views
    primestruct.semantics.type_aliases
    primestruct.semantics.construction_only_fields
    primestruct.semantics.read_only_roots
    primestruct.semantics.maybe
    primestruct.semantics.traits
    primestruct.semantics.move
    primestruct.semantics.intra_body_call_diagnostics
    primestruct.semantics.on_error_handler_shape
    primestruct.semantics.effect_inference
    primestruct.semantics.collection_path_predicates
    primestruct.semantics.type_text
    primestruct.semantics.math_names
    primestruct.semantics.call_names
    primestruct.semantics.never_return
    primestruct.semantics.transitive_collection_imports
    primestruct.semantics.software_numeric
    primestruct.semantics.condensation_dag
    primestruct.semantics.scc
    primestruct.semantics.type_resolution_graph
    primestruct.semantics.uninitialized_fields
    primestruct.semantics
    primestruct.semantics.definition_partitioner
    primestruct.semantics.definition_prepass
    primestruct.semantics.symbol_interner
    primestruct.semantics.type_packs
    primestruct.semantics.type_resolution_return_solver
    primestruct.semantics.builtin_array_access_name_classifier
    primestruct.semantics.collection_spelling_classifier
    primestruct.semantics.receiver_element_family_classifier
    primestruct.semantics.trait_wrapper_helpers
  )

  set(PrimeStructTextFilterTestSuites
    primestruct.text_filters.pipeline.basics
    primestruct.text_filters.pipeline.rewrites
    primestruct.text_filters.pipeline.implicit_utf8
    primestruct.text_filters.pipeline.implicit_i32
    primestruct.text_filters.pipeline.collections
    primestruct.text_filters.offset_map
    primestruct.text_filters.helpers
  )

  set(PrimeStructParserTestSuites
    primestruct.parser.executions
    primestruct.parser.execution.whitespace
    primestruct.parser.basic
    primestruct.parser.errors
    primestruct.parser.errors.identifiers
    primestruct.parser.errors.punctuation
    primestruct.parser.errors.literals
    primestruct.parser.errors.named_args
    primestruct.parser.errors.transforms
    primestruct.parser.templates
    primestruct.stdlib_symbol_manifest
  )

  function(primeStructSelectDoctestTarget outVar suite)
    if (suite MATCHES "^primestruct\\.compile\\.run\\.")
      set(selectedTarget PrimeStruct_compile_run_tests)
    elseif(suite IN_LIST PrimeStructBackendRuntimeTestSuites)
      set(selectedTarget PrimeStruct_backend_runtime_tests)
    else()
      set(selectedTarget PrimeStruct_backend_ir_tests)
    endif()
    set(${outVar} "${selectedTarget}" PARENT_SCOPE)
  endfunction()

  function(addPrimeStructDoctestSuite suite)
    set(options)
    set(oneValueArgs TARGET TIMEOUT LABEL SHARD_NAME FIRST LAST SOURCE_FILE TEST_CASE TEST_CASE_EXCLUDE)
    cmake_parse_arguments(PrimeStructSuite "${options}" "${oneValueArgs}" "" ${ARGN})
    if (NOT PrimeStructSuite_TARGET)
      primeStructSelectDoctestTarget(PrimeStructSuite_TARGET "${suite}")
    endif()
    if (NOT PrimeStructSuite_TIMEOUT)
      # TODO-4711: 600s was an untuned, arbitrary default. Real per-suite
      # measurements (docs/TestRuntimeOptimization.md) show every suite
      # currently relying on this fallback measures well under 8s worst
      # case, so 30s (the repo's stated hard ceiling) gives ample margin.
      # Suites that genuinely need more pass an explicit TIMEOUT.
      set(PrimeStructSuite_TIMEOUT 30)
    endif()

    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    if (PrimeStructSuite_SHARD_NAME)
      set(shardId "${PrimeStructSuite_SHARD_NAME}")
    elseif (PrimeStructSuite_FIRST AND PrimeStructSuite_LAST)
      set(shardId "cases${PrimeStructSuite_FIRST}_${PrimeStructSuite_LAST}")
    endif()
    if (shardId)
      set(testName "${testName}_${shardId}")
    endif()

    set(commandArgs "--test-suite=${suite}" "--order-by=file")
    if (PrimeStructSuite_SOURCE_FILE)
      list(APPEND commandArgs "--source-file=${PrimeStructSuite_SOURCE_FILE}")
    endif()
    if (PrimeStructSuite_TEST_CASE)
      list(APPEND commandArgs "--test-case=${PrimeStructSuite_TEST_CASE}")
    endif()
    if (PrimeStructSuite_TEST_CASE_EXCLUDE)
      list(APPEND commandArgs "--test-case-exclude=${PrimeStructSuite_TEST_CASE_EXCLUDE}")
    endif()
    if (PrimeStructSuite_FIRST AND PrimeStructSuite_LAST)
      list(APPEND commandArgs "--first=${PrimeStructSuite_FIRST}"
                              "--last=${PrimeStructSuite_LAST}")
    endif()

    primestructDoctestTimeout(PrimeStructSuite_TIMEOUT ${PrimeStructSuite_TIMEOUT})
    primestructWatchedCommand(suiteCommand ${PrimeStructSuite_TIMEOUT}
                              $<TARGET_FILE:${PrimeStructSuite_TARGET}> ${commandArgs})
    add_test(NAME "${testName}" COMMAND ${suiteCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT "${PrimeStructSuite_TIMEOUT}")
    if (PrimeStructSuite_LABEL)
      set_tests_properties("${testName}" PROPERTIES LABELS "${PrimeStructSuite_LABEL}")
    endif()
  endfunction()

  function(addPrimeStructManagedDoctestSuite suite)
    set(options)
    set(oneValueArgs TARGET TIMEOUT LABEL SOURCE_FILE TEST_CASE TEST_CASE_EXCLUDE TOTAL_CASES SHARD_PREFIX CASES_PER_SHARD RANGE_FIRST RANGE_LAST)
    cmake_parse_arguments(PrimeStructManaged "${options}" "${oneValueArgs}" "" ${ARGN})
    if (NOT PrimeStructManaged_CASES_PER_SHARD)
      set(PrimeStructManaged_CASES_PER_SHARD 10)
    endif()
    if (NOT PrimeStructManaged_RANGE_FIRST)
      set(PrimeStructManaged_RANGE_FIRST 1)
    endif()
    if (PrimeStructManaged_RANGE_LAST AND NOT PrimeStructManaged_TOTAL_CASES)
      math(EXPR PrimeStructManaged_TOTAL_CASES
           "${PrimeStructManaged_RANGE_LAST} - ${PrimeStructManaged_RANGE_FIRST} + 1")
    endif()
    if (PrimeStructManaged_RANGE_LAST)
      set(rangeMax "${PrimeStructManaged_RANGE_LAST}")
    else()
      math(EXPR rangeMax
           "${PrimeStructManaged_RANGE_FIRST} + ${PrimeStructManaged_TOTAL_CASES} - 1")
    endif()

    set(commonArgs)
    if (PrimeStructManaged_TARGET)
      list(APPEND commonArgs TARGET "${PrimeStructManaged_TARGET}")
    endif()
    if (PrimeStructManaged_TIMEOUT)
      list(APPEND commonArgs TIMEOUT "${PrimeStructManaged_TIMEOUT}")
    endif()
    if (PrimeStructManaged_LABEL)
      list(APPEND commonArgs LABEL "${PrimeStructManaged_LABEL}")
    endif()
    if (PrimeStructManaged_SOURCE_FILE)
      list(APPEND commonArgs SOURCE_FILE "${PrimeStructManaged_SOURCE_FILE}")
    endif()
    if (PrimeStructManaged_TEST_CASE)
      list(APPEND commonArgs TEST_CASE "${PrimeStructManaged_TEST_CASE}")
    endif()
    if (PrimeStructManaged_TEST_CASE_EXCLUDE)
      list(APPEND commonArgs TEST_CASE_EXCLUDE "${PrimeStructManaged_TEST_CASE_EXCLUDE}")
    endif()
    if (NOT PrimeStructManaged_TOTAL_CASES OR
        PrimeStructManaged_TOTAL_CASES LESS_EQUAL PrimeStructManaged_CASES_PER_SHARD)
      set(singleShardArgs ${commonArgs})
      if (PrimeStructManaged_RANGE_LAST)
        list(APPEND singleShardArgs
             FIRST "${PrimeStructManaged_RANGE_FIRST}"
             LAST "${PrimeStructManaged_RANGE_LAST}")
      endif()
      if (PrimeStructManaged_SHARD_PREFIX)
        addPrimeStructDoctestSuite("${suite}" ${singleShardArgs}
                                   SHARD_NAME "${PrimeStructManaged_SHARD_PREFIX}")
      else()
        addPrimeStructDoctestSuite("${suite}" ${singleShardArgs})
      endif()
      return()
    endif()

    math(EXPR shardCount
         "(${PrimeStructManaged_TOTAL_CASES} + ${PrimeStructManaged_CASES_PER_SHARD} - 1) / ${PrimeStructManaged_CASES_PER_SHARD}")
    math(EXPR lastShardIndex "${shardCount} - 1")
    foreach(shardIndex RANGE ${lastShardIndex})
      math(EXPR first
           "${PrimeStructManaged_RANGE_FIRST} + ${shardIndex} * ${PrimeStructManaged_CASES_PER_SHARD}")
      math(EXPR last "${first} + ${PrimeStructManaged_CASES_PER_SHARD} - 1")
      if (last GREATER rangeMax)
        set(last "${rangeMax}")
      endif()
      set(firstLastSuffix "${first}_${last}")
      if (PrimeStructManaged_SHARD_PREFIX)
        set(shardName "${PrimeStructManaged_SHARD_PREFIX}_${firstLastSuffix}")
      else()
        set(shardName "cases_${firstLastSuffix}")
      endif()
      addPrimeStructDoctestSuite("${suite}" ${commonArgs}
                                 SHARD_NAME "${shardName}"
                                 FIRST "${first}"
                                 LAST "${last}")
    endforeach()
  endfunction()

  set(PrimeStructManagedMiscSuites)
  set(PrimeStructManagedBackendSuites)
  set(PrimeStructManagedSemanticsSuites)
  set(PrimeStructManagedTextFilterSuites)
  set(PrimeStructManagedParserSuites)
  set(PrimeStructManagedCompileRunSuites)
  include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedUnitBackendSuites.cmake" OPTIONAL)
  include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedSemanticsSuites.cmake" OPTIONAL)
  include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedParserTextMiscSuites.cmake" OPTIONAL)
  include("${CMAKE_SOURCE_DIR}/cmake/PrimeStructManagedCompileRunSuites.cmake" OPTIONAL)

  foreach(suite IN LISTS PrimeStructMiscTestSuites)
    if (suite IN_LIST PrimeStructManagedMiscSuites)
      continue()
    endif()
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_misc_tests> "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 600)
  endforeach()

  foreach(suite IN LISTS PrimeStructBackendTestSuites)
    if (suite IN_LIST PrimeStructManagedBackendSuites)
      continue()
    endif()
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    primeStructSelectDoctestTarget(suiteTarget "${suite}")
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:${suiteTarget}> "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()

  foreach(suite IN LISTS PrimeStructSemanticsTestSuites)
    if (suite IN_LIST PrimeStructManagedSemanticsSuites)
      continue()
    endif()
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    # TODO-4711: 600s/900s were untuned defaults. Real measurements
    # (docs/TestRuntimeOptimization.md) show every suite that actually
    # reaches this branch (math_imports/imports/operators are already
    # routed through PrimeStructManagedSemanticsSuites.cmake and never
    # reach here) measures well under 6s worst case, so 30s gives ample
    # margin.
    set(semanticsTimeout 30)
    set(semanticsLabels "parallel-safe")
    if (suite STREQUAL "primestruct.semantics.math_imports" OR
        suite STREQUAL "primestruct.semantics.imports")
      set(semanticsTimeout 900)
    elseif(suite STREQUAL "primestruct.semantics.result_helpers")
      set(semanticsTimeout 30)
    endif()
    if (suite STREQUAL "primestruct.semantics.operators")
      primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_semantics_tests>
                       "--test-suite=${suite}"
                       "--source-file=*test_semantics_entry_operators.cpp"
                       "--order-by=file"
                       "--first=1"
                       "--last=5")
      add_test(NAME "${testName}_matrix_and_shape_rules_core"
               COMMAND ${testCommand})
      primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_semantics_tests>
                       "--test-suite=${suite}"
                       "--source-file=*test_semantics_entry_operators.cpp"
                       "--order-by=file"
                       "--first=6"
                       "--last=10")
      add_test(NAME "${testName}_matrix_and_shape_rules_shapes"
               COMMAND ${testCommand})
      primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_semantics_tests>
                       "--test-suite=${suite}"
                       "--source-file=*test_semantics_entry_operators.cpp"
                       "--order-by=file"
                       "--first=11"
                       "--last=15")
      add_test(NAME "${testName}_matrix_and_shape_rules_products"
               COMMAND ${testCommand})
      primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_semantics_tests>
                       "--test-suite=${suite}"
                       "--source-file=*test_semantics_entry_operators.cpp"
                       "--order-by=file"
                       "--first=16"
                       "--last=29")
      add_test(NAME "${testName}_scalar_and_mixed_numeric_rules"
               COMMAND ${testCommand})
      # Semantics-only shards avoid the compile-run temp-artifact conflicts that still
      # require serialization elsewhere in the suite.
      set_tests_properties("${testName}_matrix_and_shape_rules_core" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
      set_tests_properties("${testName}_matrix_and_shape_rules_shapes" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
      set_tests_properties("${testName}_matrix_and_shape_rules_products" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
      set_tests_properties("${testName}_scalar_and_mixed_numeric_rules" PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
    else()
      primestructWatchedCommand(testCommand ${semanticsTimeout} $<TARGET_FILE:PrimeStruct_semantics_tests>
                                "--test-suite=${suite}")
      add_test(NAME "${testName}" COMMAND ${testCommand})
      set_tests_properties("${testName}" PROPERTIES TIMEOUT "${semanticsTimeout}" LABELS "${semanticsLabels}")
    endif()
  endforeach()

  foreach(suite IN LISTS PrimeStructTextFilterTestSuites)
    if (suite IN_LIST PrimeStructManagedTextFilterSuites)
      continue()
    endif()
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_text_filter_tests> "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  endforeach()

  foreach(suite IN LISTS PrimeStructParserTestSuites)
    if (suite IN_LIST PrimeStructManagedParserSuites)
      continue()
    endif()
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    add_test(NAME "${testName}" COMMAND $<TARGET_FILE:PrimeStruct_parser_tests> "--test-suite=${suite}")
    # TODO-4711: real measurements show suites reaching this branch run
    # well under 6s worst case (docs/TestRuntimeOptimization.md).
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 30 LABELS "parallel-safe")
  endforeach()

  add_test(
    NAME PrimeStruct_include_layers
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_include_layers.py
            --root ${CMAKE_SOURCE_DIR}
            --allowlist ${CMAKE_SOURCE_DIR}/scripts/include_layer_allowlist.txt
  )
  set_tests_properties(PrimeStruct_include_layers PROPERTIES TIMEOUT 60)

  # The lowerer helper headers live once under include/primec/ir_lowerer; this fails if a
  # second copy of one appears (the old hand-kept mirrors caused an ODR bug).
  add_test(
    NAME PrimeStruct_testing_mirror_structs
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_testing_mirror_structs.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_testing_mirror_structs PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_test_suite_naming
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_test_suite_naming.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_test_suite_naming PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_vector_surface_traces
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_vector_surface_traces.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_vector_surface_traces PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_vector_surface_trace_checker_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_vector_surface_traces.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_vector_surface_trace_checker_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_migrate_compile_run_cases_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_migrate_compile_run_cases.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_migrate_compile_run_cases_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_adapter_traces
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_map_adapter_traces.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_map_adapter_traces PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_adapter_trace_checker_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_adapter_traces.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_map_adapter_trace_checker_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_semantic_map_wrapper_traces
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_semantic_map_wrapper_traces.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_semantic_map_wrapper_traces PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_semantic_map_wrapper_trace_checker_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_map_wrapper_traces.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_semantic_map_wrapper_trace_checker_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_backing_traces
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_map_backing_traces.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_map_backing_traces PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_backing_trace_checker_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_backing_traces.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_map_backing_trace_checker_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_vector_compiler_knowledge_zero_audit
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_map_vector_compiler_knowledge.py
            --root ${CMAKE_SOURCE_DIR}
            --enforce-zero
  )
  set_tests_properties(PrimeStruct_map_vector_compiler_knowledge_zero_audit PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_vector_compiler_knowledge_zero_audit_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_vector_compiler_knowledge.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_map_vector_compiler_knowledge_zero_audit_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_surface_strict_audit
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_map_surface_strict_audit.py
            --root ${CMAKE_SOURCE_DIR}
            --enforce-zero
  )
  set_tests_properties(PrimeStruct_map_surface_strict_audit PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_map_surface_strict_audit_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_map_surface_strict_audit.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_map_surface_strict_audit_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_soa_surface_trace_zero_audit
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_soa_surface_trace_inventory.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_soa_surface_trace_zero_audit PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_soa_surface_trace_zero_audit_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_soa_surface_trace_inventory.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_soa_surface_trace_zero_audit_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_collection_helper_literals
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_collection_helper_literals.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_collection_helper_literals PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_collection_helper_literals_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_collection_helper_literals.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_collection_helper_literals_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_collection_audit_exemption_count_ratchet
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_collection_audit_exemption_count.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_collection_audit_exemption_count_ratchet PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_collection_audit_exemption_count_ratchet_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_collection_audit_exemption_count.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_collection_audit_exemption_count_ratchet_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_benchmark_report_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_benchmark_report.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_benchmark_report_self_test PROPERTIES TIMEOUT 120)

  # The load generator of benchmarks/http: its exit codes and messages only. Nothing in the gate measures time or
  # throughput; the measurements are made by hand (benchmarks/http/README.md).
  add_test(
    NAME PrimeStruct_http_load_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_http_load.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_http_load_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_graph_budget_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_graph_budget.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_graph_budget_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_include_layers_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_include_layers.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_include_layers_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_semantic_memory_budget_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_memory_budget.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_semantic_memory_budget_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_semantic_memory_phase_one_success_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_memory_phase_one_success.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_semantic_memory_phase_one_success_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_semantic_memory_trend_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_semantic_memory_trend.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_semantic_memory_trend_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_test_duration_budget_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_test_duration_budget.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_test_duration_budget_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_test_suite_naming_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_test_suite_naming.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_test_suite_naming_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_testing_mirror_structs_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_testing_mirror_structs.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_testing_mirror_structs_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_callback_alias_count
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_callback_alias_count.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_callback_alias_count PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_callback_alias_count_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_callback_alias_count.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_callback_alias_count_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_check_format_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_format.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_check_format_self_test PROPERTIES TIMEOUT 120)

  add_test(
    NAME PrimeStruct_no_direct_stdio_audit
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_no_direct_stdio.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_no_direct_stdio_audit PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_no_direct_stdio_audit_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_no_direct_stdio.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_no_direct_stdio_audit_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_new_collection_zero_cpp_gate_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_new_collection_zero_cpp.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_new_collection_zero_cpp_gate_self_test PROPERTIES TIMEOUT 60)

  add_test(
    NAME PrimeStruct_architecture_health_dashboard_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_architecture_health_dashboard.py
            --repo-root ${CMAKE_SOURCE_DIR}
            --scratch-dir ${CMAKE_BINARY_DIR}/architecture_health_dashboard_self_test
  )
  set_tests_properties(PrimeStruct_architecture_health_dashboard_self_test PROPERTIES TIMEOUT 60)

  add_custom_target(
    primestruct_graph_budget_check
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_graph_budget.py
            --primec $<TARGET_FILE:primec>
            --repo-root ${CMAKE_SOURCE_DIR}
            --baseline ${CMAKE_SOURCE_DIR}/benchmarks/type_graph_budget_baseline.json
    DEPENDS primec
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Checking type-graph budget thresholds"
    VERBATIM
  )

  add_test(
    NAME PrimeStruct_graph_budget
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_graph_budget.py
            --primec $<TARGET_FILE:primec>
            --repo-root ${CMAKE_SOURCE_DIR}
            --baseline ${CMAKE_SOURCE_DIR}/benchmarks/type_graph_budget_baseline.json
  )
  set_tests_properties(PrimeStruct_graph_budget PROPERTIES TIMEOUT 120 LABELS "parallel-safe")

  set(PRIMESTRUCT_SEMANTIC_MEMORY_POLICY
      ${CMAKE_SOURCE_DIR}/benchmarks/semantic_memory_budget_policy.json)
  if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(PRIMESTRUCT_SEMANTIC_MEMORY_POLICY
        ${CMAKE_SOURCE_DIR}/benchmarks/semantic_memory_budget_policy_debug.json)
  endif()

  add_custom_target(
    primestruct_semantic_memory_benchmark
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/semantic_memory_ci_artifacts.py
            --mode benchmark
            --skip-budget-check-in-benchmark
            --run-label semantic_memory_benchmark
            --primec $<TARGET_FILE:primec>
            --repo-root ${CMAKE_SOURCE_DIR}
            --runs 3
            --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
            --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
            --history-limit 2
            --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
            --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
            --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_trend_report.json
            --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
    DEPENDS primec
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running semantic memory benchmark artifact collection"
    VERBATIM
  )

  add_test(
    NAME PrimeStruct_semantic_memory_benchmark
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/semantic_memory_ci_artifacts.py
            --mode benchmark
            --skip-budget-check-in-benchmark
            --run-label semantic_memory_benchmark
            --primec $<TARGET_FILE:primec>
            --repo-root ${CMAKE_SOURCE_DIR}
            --runs 3
            --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
            --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
            --history-limit 2
            --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
            --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
            --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_trend_report.json
            --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
  )
  set_tests_properties(
    PrimeStruct_semantic_memory_benchmark
    PROPERTIES
      RUN_SERIAL TRUE
      TIMEOUT 1800)

  add_custom_target(
    primestruct_semantic_memory_definition_worker_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/semantic_memory_ci_artifacts.py
            --mode benchmark
            --skip-budget-check-in-benchmark
            --run-label semantic_memory_definition_worker_parity
            --primec $<TARGET_FILE:primec>
            --repo-root ${CMAKE_SOURCE_DIR}
            --runs 3
            --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
            --benchmark-definition-validation-workers both
            --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_history
            --history-limit 2
            --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_report.json
            --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_budget_check_report.json
            --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_trend_report.json
            --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_artifacts
    DEPENDS primec
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running semantic memory definition-worker parity artifact collection"
    VERBATIM
  )

  # The parity check compares deterministic output between worker counts, so a
  # single run is enough (TODO-5379); the custom target above keeps 3 runs for
  # benchmark-quality medians.
  add_test(
    NAME PrimeStruct_semantic_memory_definition_worker_parity
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/semantic_memory_ci_artifacts.py
            --mode benchmark
            --skip-budget-check-in-benchmark
            --run-label semantic_memory_definition_worker_parity
            --primec $<TARGET_FILE:primec>
            --repo-root ${CMAKE_SOURCE_DIR}
            --runs 1
            --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
            --benchmark-definition-validation-workers both
            --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_history
            --history-limit 2
            --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_report.json
            --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_budget_check_report.json
            --trend-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_trend_report.json
            --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_definition_worker_parity_artifacts
  )
  set_tests_properties(
    PrimeStruct_semantic_memory_definition_worker_parity
    PROPERTIES
      RUN_SERIAL TRUE
      TIMEOUT 1800)

  add_custom_target(
    primestruct_semantic_memory_trend_check
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/semantic_memory_ci_artifacts.py
            --mode trend
            --run-label semantic_memory_trend
            --primec $<TARGET_FILE:primec>
            --runs 3
            --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
            --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
            --history-limit 2
            --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
            --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
            --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
            --repo-root ${CMAKE_SOURCE_DIR}
    DEPENDS primec primestruct_semantic_memory_benchmark
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Checking semantic memory sustained trend policy with artifact capture"
    VERBATIM
  )

  add_test(
    NAME PrimeStruct_semantic_memory_trend
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/semantic_memory_ci_artifacts.py
            --mode trend
            --run-label semantic_memory_trend
            --primec $<TARGET_FILE:primec>
            --runs 3
            --policy ${PRIMESTRUCT_SEMANTIC_MEMORY_POLICY}
            --history-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_history
            --history-limit 2
            --benchmark-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_report.json
            --budget-report ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_budget_check_report.json
            --artifacts-dir ${CMAKE_BINARY_DIR}/benchmarks/semantic_memory_artifacts
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(
    PrimeStruct_semantic_memory_trend
    PROPERTIES DEPENDS PrimeStruct_semantic_memory_benchmark TIMEOUT 600)

  set(PrimeStructCompileRunSuites
    primestruct.compile.run.generic_requirements
    primestruct.compile.run.smoke
    primestruct.compile.run.vm.core
    primestruct.compile.run.vm.collections
    primestruct.compile.run.vm.bounds
    primestruct.compile.run.vm.cursor
    primestruct.compile.run.vm.reference_capability
    primestruct.compile.run.vm.slice_capability
    primestruct.compile.run.vm.maps
    primestruct.compile.run.vm.math
    primestruct.compile.run.vm.outputs
    primestruct.compile.run.vm.uninitialized
    primestruct.compile.run.vm.temporaries
    primestruct.compile.run.vm.maybe
    primestruct.compile.run.vm.gpu
    primestruct.compile.run.emitters.cpp
    primestruct.compile.run.math_conformance
    primestruct.compile.run.glsl
    primestruct.compile.run.native_backend.collections
    primestruct.compile.run.reflection_codegen
    primestruct.compile.run.benchmark_harness
    primestruct.compile.run.imports
    primestruct.compile.run.text_filters
    primestruct.compile.run.bindings
    primestruct.compile.run.examples
    primestruct.compile.run.lazy_stdlib_imports
  )
  if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    list(APPEND PrimeStructCompileRunSuites
      primestruct.compile.run.native_backend.core
      primestruct.compile.run.native_backend.math_numeric
    )
  endif()
  # These suites' own source-level platform guards (see
  # test_compile_run_native_backend_{argv,control,imports,maybe,pointers,
  # uninitialized}.cpp) also accept Linux/x86_64 now that a working native
  # backend exists there; native_backend.core and .math_numeric stay
  # Apple/arm64-only above because they hit a pre-existing, architecture-
  # agnostic Result<T,E>.why() hang (reproduces on --emit=vm too, so it's
  # unrelated to either native backend) - their guards were deliberately
  # left disabled everywhere else.
  if((APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$") OR
     (CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$"))
    list(APPEND PrimeStructCompileRunSuites
      primestruct.compile.run.native_backend.uninitialized
      primestruct.compile.run.native_backend.maybe
      primestruct.compile.run.native_backend.argv
      primestruct.compile.run.native_backend.control
      primestruct.compile.run.native_backend.pointers
      primestruct.compile.run.native_backend.imports
    )
  endif()

  # The arm64 native backend suites are compiled only on Apple/arm64 (see the
  # source-level guards in tests/unit/compile_run/native_backend), so their
  # shards are registered only there; they do not exist in Linux/x86_64 builds.
  if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
    # Cases 71 to 100 took 78 to 108 s per ten in a loaded gate, so they are shards of five.
    foreach(appleCoreRange "1;70;10" "71;100;5" "101;190;10")
      list(GET appleCoreRange 0 appleCoreFirst)
      list(GET appleCoreRange 1 appleCoreLast)
      list(GET appleCoreRange 2 appleCorePerShard)
      addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.core"
                                        TIMEOUT 300
                                        SHARD_PREFIX "apple_core"
                                        RANGE_FIRST ${appleCoreFirst}
                                        RANGE_LAST ${appleCoreLast}
                                        CASES_PER_SHARD ${appleCorePerShard})
    endforeach()
    addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.math_numeric"
                                      TIMEOUT 300
                                      SHARD_PREFIX "apple_math_numeric"
                                      TOTAL_CASES 50
                                      CASES_PER_SHARD 10)
    # The one case in test_compile_run_native_backend_collections.cpp has its own
    # shard (array_slice) in PrimeStructManagedCompileRunNativeOtherSuites.cmake.
    # Cases 221 to 230 took 11 s alone (TODO-6027): shards of five there, of ten elsewhere.
    foreach(appleCollectionsRange "1;220;10" "221;230;5" "231;508;10")
      list(GET appleCollectionsRange 0 appleCollectionsFirst)
      list(GET appleCollectionsRange 1 appleCollectionsLast)
      list(GET appleCollectionsRange 2 appleCollectionsPerShard)
      addPrimeStructManagedDoctestSuite("primestruct.compile.run.native_backend.collections"
                                        TIMEOUT 300
                                        SHARD_PREFIX "apple_collections"
                                        SOURCE_FILE "*test_compile_run_native_backend_collections_*"
                                        RANGE_FIRST ${appleCollectionsFirst}
                                        RANGE_LAST ${appleCollectionsLast}
                                        CASES_PER_SHARD ${appleCollectionsPerShard})
    endforeach()
  endif()

  foreach(suite IN LISTS PrimeStructCompileRunSuites)
    if (suite IN_LIST PrimeStructManagedCompileRunSuites)
      continue()
    endif()
    if (suite STREQUAL "primestruct.compile.run.vm.core")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_01a"
                                 SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 1 LAST 14)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_01b"
                                 SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 15 LAST 28)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_02"
                                 SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 29 LAST 56)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_03a"
                                 SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 57 LAST 70)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_03b"
                                 SOURCE_FILE "*test_compile_run_vm_core_*.cpp" FIRST 71 LAST 83)
    elseif(suite STREQUAL "primestruct.compile.run.vm.collections")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "alias_and_basics"
                                 SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 1 LAST 60)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "templated_wrapper_parity"
                                 SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 61 LAST 138)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims"
                                 SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 139 LAST 254)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "user_shadow_and_receiver_precedence"
                                 SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 255 LAST 331)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "growth_limits_and_syntax"
                                 SOURCE_FILE "*test_compile_run_vm_collections_*.cpp" FIRST 332 LAST 352)
    elseif(suite STREQUAL "primestruct.compile.run.vm.bounds")
      # TODO-5838: one 35-case entry took 2.7 s alone and 10 s in a loaded gate (30 s timeout).
      # Cases 1 to 18 took 18 s in a loaded gate (30 s timeout) and two shards of six timed out in the TODO-5981 gate
      # rerun (load average over 100): shards of three.
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_1_3"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 1 LAST 3)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_4_6"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 4 LAST 6)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_7_9"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 7 LAST 9)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_10_12"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 10 LAST 12)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_13_15"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 13 LAST 15)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_16_18"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 16 LAST 18)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 SHARD_NAME "bounds_and_safety_19_35"
                                 SOURCE_FILE "*test_compile_run_vm_bounds.cpp" FIRST 19 LAST 35)
    elseif(suite STREQUAL "primestruct.compile.run.vm.cursor")
      # 14 cases, 21 s in a loaded gate and past the 60 s timeout in a heavier one: two shards.
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "forward_traversal_1_3"
                                 SOURCE_FILE "*test_compile_run_vm_cursor.cpp" FIRST 1 LAST 3)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "forward_traversal_4_7"
                                 SOURCE_FILE "*test_compile_run_vm_cursor.cpp" FIRST 4 LAST 7)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "forward_traversal_8_14"
                                 SOURCE_FILE "*test_compile_run_vm_cursor.cpp" FIRST 8 LAST 14)
    elseif(suite STREQUAL "primestruct.compile.run.vm.reference_capability")
      # 10 cases, 41 s in a loaded gate (30 s timeout): shards of two.
      foreach(firstCase RANGE 1 9 2)
        math(EXPR lastCase "${firstCase} + 1")
        addPrimeStructDoctestSuite("${suite}" TIMEOUT 30
                                   SHARD_NAME "capability_parameterized_references_${firstCase}_${lastCase}"
                                   SOURCE_FILE "*test_compile_run_vm_reference_capability.cpp"
                                   FIRST ${firstCase} LAST ${lastCase})
      endforeach()
    elseif(suite STREQUAL "primestruct.compile.run.vm.slice_capability")
      # 13 cases, 31 s in a loaded gate (30 s timeout): shards of three.
      foreach(firstCase RANGE 1 13 3)
        math(EXPR lastCase "${firstCase} + 2")
        if(lastCase GREATER 13)
          set(lastCase 13)
        endif()
        addPrimeStructDoctestSuite("${suite}" TIMEOUT 30
                                   SHARD_NAME "capability_parameterized_slices_${firstCase}_${lastCase}"
                                   SOURCE_FILE "*test_compile_run_vm_slice_capability.cpp"
                                   FIRST ${firstCase} LAST ${lastCase})
      endforeach()
    elseif(suite STREQUAL "primestruct.compile.run.vm.maps")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_1"
                                 SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 1 LAST 4)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_2"
                                 SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 5 LAST 9)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_3"
                                 SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 10 LAST 13)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 60 SHARD_NAME "map_helpers_4"
                                 SOURCE_FILE "*test_compile_run_vm_maps.cpp" FIRST 14 LAST 18)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 300 SHARD_NAME "map_wrapper"
                                 SOURCE_FILE "*test_compile_run_vm_map_wrapper.cpp")
    elseif(suite STREQUAL "primestruct.compile.run.vm.math")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "math_helpers"
                                 SOURCE_FILE "*test_compile_run_vm_math.cpp")
    elseif(suite STREQUAL "primestruct.compile.run.vm.outputs")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_basics"
                                 SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 1 LAST 22)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_emitters"
                                 SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 23 LAST 44)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_exe_backend"
                                 SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 45 LAST 66)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "ir_and_output_modes_argv_arrays"
                                 SOURCE_FILE "*test_compile_run_vm_outputs.cpp" FIRST 67 LAST 88)
    elseif(suite STREQUAL "primestruct.compile.run.native_backend.core")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "01a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 1 LAST 10)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "01b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 11 LAST 20)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "02a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 21 LAST 30)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "02b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 31 LAST 40)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "03a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 41 LAST 50)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "03b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 51 LAST 60)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "04a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 61 LAST 70)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "04b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 71 LAST 80)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "05a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 81 LAST 90)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "05b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 91 LAST 100)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "06a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 101 LAST 110)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "06b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 111 LAST 120)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "07a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 121 LAST 130)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "07b"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 131 LAST 140)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "08a"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 141 LAST 147)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "08b1"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 148 LAST 151)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 1800 SHARD_NAME "08b2"
                                 SOURCE_FILE "*test_compile_run_native_backend_core_*.cpp" FIRST 152 LAST 154)
    elseif(suite STREQUAL "primestruct.compile.run.emitters.cpp")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "lambda_and_mutator_resolution"
                                 SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 1 LAST 45)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "collection_access_and_alias_forwarding"
                                 SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 46 LAST 100)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "map_wrapper_and_fallback_inference"
                                 SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 101 LAST 160)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "numeric_math_and_control_flow_core"
                                 SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 161 LAST 176)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "numeric_math_and_control_flow_loops"
                                 SOURCE_FILE "*test_compile_run_emitters_*.cpp" FIRST 177 LAST 192)
    elseif(suite STREQUAL "primestruct.compile.run.math_conformance")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "harness_and_docs"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 1 LAST 4)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                                 SHARD_NAME "scalar_basics"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 5 LAST 8)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "trig_quadrant_axes"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 9 LAST 9)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "trig_quadrant_symmetries"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 10 LAST 10)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "trig_quadrant_range_reduction"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 11 LAST 11)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_parser_helpers"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 12 LAST 13)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "trig_basics"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 14 LAST 14)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "inverse_trig_and_atan2"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 15 LAST 15)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "hyperbolic"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 16 LAST 16)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "inverse_hyperbolic"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 17 LAST 17)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "exp_and_log"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 18 LAST 18)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "exp_log_domains"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 19 LAST 19)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float64_basics"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 20 LAST 20)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float64_inverse_trig_logs"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 21 LAST 21)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float64_hyperbolic"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 22 LAST 22)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float64_grids"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 23 LAST 23)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float64_rounding"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 24 LAST 24)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                                 SHARD_NAME "roots_rounding_and_misc"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 25 LAST 27)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "stress_grid"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 28 LAST 28)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_baseline_trigonometric"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 29 LAST 29)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_baseline_transcendental"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 30 LAST 30)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_baseline_composition"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 31 LAST 31)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_grid_sin"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 32 LAST 32)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_grid_cos"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 33 LAST 33)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_grid_exp_log"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 34 LAST 34)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "float_grid_hypot"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 35 LAST 35)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "native_approximation_limits"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 36 LAST 36)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "heavy_trig_workload"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 37 LAST 37)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 30 LABEL "math-conformance"
                                 SHARD_NAME "heavy_exp_log_workload"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 38 LAST 38)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                                 SHARD_NAME "array_dense_and_deterministic"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 39 LAST 41)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                                 SHARD_NAME "deterministic_and_conversions"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 42 LAST 44)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 600 LABEL "math-conformance"
                                 SHARD_NAME "policy_and_edge_cases"
                                 SOURCE_FILE "*test_compile_run_math_conformance.cpp" FIRST 45 LAST 49)
    elseif(suite STREQUAL "primestruct.compile.run.native_backend.collections")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "core_aliases_and_wrappers"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 1 LAST 63)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "templated_wrapper_parity"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 64 LAST 141)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 142 LAST 180)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims_extended"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 181 LAST 218)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "stdlib_collection_shims_accessors"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 219 LAST 257)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "user_shadow_and_receiver_precedence_core"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 258 LAST 296)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "user_shadow_and_receiver_precedence_advanced"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 297 LAST 335)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "growth_limits_and_map_access"
                                 SOURCE_FILE "*test_compile_run_native_backend_collections_*.cpp"
                                 FIRST 336 LAST 380)
    elseif(suite STREQUAL "primestruct.compile.run.native_backend.math_numeric")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "math_builtins"
                                 SOURCE_FILE "*test_compile_run_native_backend_math_numeric.cpp"
                                 FIRST 1 LAST 22)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "numeric_and_boolean_flow"
                                 SOURCE_FILE "*test_compile_run_native_backend_math_numeric.cpp"
                                 FIRST 23 LAST 34)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "conversions_and_rejections"
                                 SOURCE_FILE "*test_compile_run_native_backend_math_numeric.cpp"
                                 FIRST 35 LAST 45)
    elseif(suite STREQUAL "primestruct.compile.run.imports")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "versioned_import_resolution"
                                 SOURCE_FILE "*test_compile_run_imports_versions.cpp")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "block_and_operator_rewrites"
                                 SOURCE_FILE "*test_compile_run_imports_blocks.cpp")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "operations_and_collections"
                                 SOURCE_FILE "*test_compile_run_imports_operations.cpp")
    elseif(suite STREQUAL "primestruct.compile.run.text_filters")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "flag_and_transform_basics"
                                 SOURCE_FILE "*test_compile_run_text_filters_core_lists.cpp" FIRST 1 LAST 28)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "semantic_transform_rules"
                                 SOURCE_FILE "*test_compile_run_text_filters_semantic_rules.cpp")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "text_transform_rules"
                                 SOURCE_FILE "*test_compile_run_text_filters_text_rules.cpp")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "misc_language_and_diagnostics_basics"
                                 SOURCE_FILE "*test_compile_run_text_filters_misc.cpp" FIRST 1 LAST 18)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "misc_language_and_diagnostics_extended"
                                 SOURCE_FILE "*test_compile_run_text_filters_misc.cpp" FIRST 19 LAST 35)
    elseif(suite STREQUAL "primestruct.compile.run.examples")
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "spinning_cube_pipeline_and_scripts"
                                 SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                 FIRST 1 LAST 23)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "spinning_cube_argument_validation"
                                 SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                 FIRST 24 LAST 47)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "native_window_launcher_and_preflight"
                                 SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                 FIRST 48 LAST 62)
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900
                                 SHARD_NAME "metal_pipeline_and_borrow_checker"
                                 SOURCE_FILE "*test_compile_run_examples_*.cpp"
                                 FIRST 63 LAST 68)
    elseif(suite STREQUAL "primestruct.compile.run.benchmark_harness")
      # TODO-6027: one entry of 61 cases took 13 s alone; one entry per source file.
      foreach(harnessPart "" "_part2" "_part3")
        string(REPLACE "_" "" harnessShard "harness${harnessPart}")
        addPrimeStructDoctestSuite("${suite}" TIMEOUT 900 SHARD_NAME "${harnessShard}"
                                   SOURCE_FILE "*test_compile_run_benchmark_harness${harnessPart}.cpp")
      endforeach()
    else()
      addPrimeStructDoctestSuite("${suite}" TIMEOUT 900)
    endif()
  endforeach()

  # VM compile-run coverage is broader than the current VM runtime surface.
  # Keep the unsupported shards disabled until image IO, GPU dispatch fallback,
  # and the stdlib/experimental map shim paths are implemented for the VM.
  function(addPrimeStructSuiteRegistration testName target expectedSuitesFileName)
    set(expectedSuitesFile "${CMAKE_CURRENT_BINARY_DIR}/${expectedSuitesFileName}")
    file(WRITE "${expectedSuitesFile}" "")
    foreach(suite IN LISTS ARGN)
      file(APPEND "${expectedSuitesFile}" "${suite}\n")
    endforeach()
    add_test(
      NAME "${testName}"
      COMMAND ${CMAKE_COMMAND}
              -DTEST_BINARY=$<TARGET_FILE:${target}>
              -DEXPECTED_SUITES_FILE=${expectedSuitesFile}
              -P ${CMAKE_SOURCE_DIR}/cmake/CheckDoctestSuites.cmake
    )
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 60)
  endfunction()

  addPrimeStructSuiteRegistration(
    PrimeStruct_misc_suite_registration
    PrimeStruct_misc_tests
    expected_misc_doctest_suites.txt
    ${PrimeStructMiscTestSuites}
  )
  set(PrimeStructIrCfgTestSuites
    primestruct.ir.cfg
    primestruct.ir.cfg.stack_effects
  )
  foreach(suite IN LISTS PrimeStructIrCfgTestSuites)
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_ir_cfg_tests> "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 300)
  endforeach()
  addPrimeStructSuiteRegistration(
    PrimeStruct_ir_cfg_suite_registration
    PrimeStruct_ir_cfg_tests
    expected_ir_cfg_doctest_suites.txt
    ${PrimeStructIrCfgTestSuites}
  )
  set(PrimeStructIrOptimizerTestSuites
    primestruct.ir.pure_semantics
    primestruct.ir.local_escape
    primestruct.ir.module_printer
    primestruct.ir.passes
    primestruct.ir.optimizer_random
    primestruct.ir.optimizer_cli
    primestruct.ir.optexe
    primestruct.ir.optexe_tasks
    primestruct.ir.wasm_heap
    primestruct.ir.vm_fast_kernel
    primestruct.ir.native_codegen
    primestruct.ir.register_locals
  )
  # The x86-64 native JIT tests are compiled only on Linux/x86_64 (see the
  # source-level guard in test_ir_native_jit.cpp).
  if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
    list(APPEND PrimeStructIrOptimizerTestSuites primestruct.ir.native_jit)
  endif()
  foreach(suite IN LISTS PrimeStructIrOptimizerTestSuites)
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    if(suite STREQUAL "primestruct.ir.optexe")
      # 12 cases that each build optexe programs: 66 to 111 s in loaded gates as one entry; shards of two timed out at
      # 300 s in the TODO-5981 gate (ir_optexe_7_8), so one case per shard (the fault programs are two cases,
      # TODO-6027).
      primestructAddDoctestShards("${testName}" PrimeStruct_ir_optimizer_tests 12 1 300 "--test-suite=${suite}")
      continue()
    endif()
    if(suite STREQUAL "primestruct.ir.optexe_tasks")
      # 21 cases, most of which build one or two optexe programs with the host compiler: shards of two as above.
      primestructAddDoctestShards("${testName}" PrimeStruct_ir_optimizer_tests 21 2 300 "--test-suite=${suite}")
      continue()
    endif()
    if(suite STREQUAL "primestruct.ir.native_codegen")
      # TODO-6027: 35 cases (macOS arm64) took 11 s alone as one entry: shards of 8.
      primestructAddDoctestShards("${testName}" PrimeStruct_ir_optimizer_tests 35 8 300 "--test-suite=${suite}")
      continue()
    endif()
    primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_ir_optimizer_tests> "--test-suite=${suite}")
    add_test(NAME "${testName}" COMMAND ${testCommand})
    set_tests_properties("${testName}" PROPERTIES TIMEOUT 300)
  endforeach()
  addPrimeStructSuiteRegistration(
    PrimeStruct_ir_optimizer_suite_registration
    PrimeStruct_ir_optimizer_tests
    expected_ir_optimizer_doctest_suites.txt
    ${PrimeStructIrOptimizerTestSuites}
  )
  set(PrimeStructProgramMatrixTestSuites
    primestruct.program_matrix.array_fields
    primestruct.program_matrix.atomics
    primestruct.program_matrix.channels
    primestruct.program_matrix.closures
    primestruct.program_matrix.closures_callables
    primestruct.program_matrix.closures_references
    primestruct.program_matrix.closures_fields
    primestruct.program_matrix.closures_routers
    primestruct.program_matrix.container_copies
    primestruct.program_matrix.control
    primestruct.program_matrix.conversions
    primestruct.program_matrix.early_returns
    primestruct.program_matrix.error_handlers
    primestruct.program_matrix.element_assign
    primestruct.program_matrix.element_copies
    primestruct.program_matrix.element_receivers
    primestruct.program_matrix.indirect_calls
    primestruct.program_matrix.frontend_accept
    primestruct.program_matrix.lifecycle
    primestruct.program_matrix.math
    primestruct.program_matrix.runtime_faults
    primestruct.program_matrix.mutexes
    primestruct.program_matrix.uninitialized_slots
    primestruct.program_matrix.rwlocks
    primestruct.program_matrix.optimizer
    primestruct.program_matrix.pack_owners
    primestruct.program_matrix.parameter_modes
    primestruct.program_matrix.pick_returns
    primestruct.program_matrix.pick_value_arms
    primestruct.program_matrix.pick_subjects
    primestruct.program_matrix.pick_values
    primestruct.program_matrix.recursion
    primestruct.program_matrix.results
    primestruct.program_matrix.float_text
    primestruct.program_matrix.shared_programs
    primestruct.program_matrix.shared_strings
    primestruct.program_matrix.string_arenas
    primestruct.program_matrix.struct_methods
    primestruct.program_matrix.sum_owners
    primestruct.program_matrix.tasks
    primestruct.program_matrix.text_views
    primestruct.program_matrix.user_at_sources
    primestruct.program_matrix.user_shadows
    primestruct.program_matrix.integer_literals
    primestruct.program_matrix.variadic_packs
    primestruct.program_matrix.vector_owners
    primestruct.program_matrix.vm_threads
    primestruct.program_matrix.vm_sync_replay
  )
  # Every program runs through each execution config (several compiles per case), so a whole suite took 60 to 110 s
  # in loaded gates (load 40 to 140). Each suite is shards of one case (primestructAddDoctestShards); the number
  # after the suite is its case count, which ctest PrimeStruct_test_registration checks.
  set(PrimeStructProgramMatrixCaseCounts
    float_text=5 array_fields=12 atomics=5 channels=11 closures=13 closures_callables=11 closures_references=10 closures_fields=18 closures_routers=11 container_copies=22
    control=38 conversions=8 early_returns=10 error_handlers=8 element_assign=6 element_copies=17 element_receivers=18 indirect_calls=16 frontend_accept=11 lifecycle=29 math=4 runtime_faults=5 mutexes=12 uninitialized_slots=8 rwlocks=5 optimizer=16 pack_owners=5 parameter_modes=11 pick_returns=8 pick_value_arms=6 pick_subjects=21 pick_values=24 recursion=6 results=27 shared_programs=17
    shared_strings=5 string_arenas=12 struct_methods=13 sum_owners=12 tasks=34 text_views=8 user_at_sources=7 user_shadows=16 integer_literals=2 variadic_packs=5 vector_owners=52 vm_threads=4 vm_sync_replay=2)
  foreach(suite IN LISTS PrimeStructProgramMatrixTestSuites)
    string(REPLACE "." "_" suiteId "${suite}")
    set(testName "PrimeStruct_${suiteId}")
    string(REPLACE "primestruct.program_matrix." "" suiteShort "${suite}")
    set(suiteCases "")
    foreach(entry IN LISTS PrimeStructProgramMatrixCaseCounts)
      if(entry MATCHES "^${suiteShort}=([0-9]+)$")
        set(suiteCases "${CMAKE_MATCH_1}")
      endif()
    endforeach()
    if(suiteCases STREQUAL "")
      message(FATAL_ERROR "program matrix suite ${suite} has no case count in PrimeStructProgramMatrixCaseCounts")
    endif()
    # Every case is a shard of its own: a case runs each program through several configs and builds optexe
    # binaries, so it takes 5 to 25 s alone, and a loaded gate (load 40 to 140) stretched shards of three cases
    # to 70 to 154 s and, for closures_routers and container_copies, past the 300 s limit.
    set(suiteShardCases 1)
    primestructAddDoctestShards("${testName}" PrimeStruct_program_matrix_tests ${suiteCases} ${suiteShardCases} 300
                                "--test-suite=${suite}")
  endforeach()
  # The slow configs of the matrix (TODO-6326): `optexe-O2` and `exe` compile every program with the host C++
  # compiler, about 25 core-minutes for the whole matrix, so the entries above leave them out. These entries rerun the
  # same cases with PRIMESTRUCT_MATRIX_CONFIGS=slow (the oracle config plus the slow configs only) in shards of
  # PrimeStructProgramMatrixSlowShardCases cases, each under the liveness watchdog like the entries above, so ctest's
  # parallelism spreads them. A program that fails to compile or runs wrong on either config fails its shard.
  set(PrimeStructProgramMatrixSlowShardCases 3)
  foreach(suite IN LISTS PrimeStructProgramMatrixTestSuites)
    string(REPLACE "." "_" suiteId "${suite}")
    string(REPLACE "primestruct.program_matrix." "" suiteShort "${suite}")
    set(suiteCases "")
    foreach(entry IN LISTS PrimeStructProgramMatrixCaseCounts)
      if(entry MATCHES "^${suiteShort}=([0-9]+)$")
        set(suiteCases "${CMAKE_MATCH_1}")
      endif()
    endforeach()
    math(EXPR lastSlowShard "(${suiteCases} + ${PrimeStructProgramMatrixSlowShardCases} - 1) / ${PrimeStructProgramMatrixSlowShardCases} - 1")
    foreach(index RANGE ${lastSlowShard})
      math(EXPR first "${index} * ${PrimeStructProgramMatrixSlowShardCases} + 1")
      math(EXPR last "${first} + ${PrimeStructProgramMatrixSlowShardCases} - 1")
      if(last GREATER suiteCases)
        set(last ${suiteCases})
      endif()
      primestructWatchedCommand(slowShardCommand 300 $<TARGET_FILE:PrimeStruct_program_matrix_tests>
                                "--test-suite=${suite}" "--order-by=file" "--first=${first}" "--last=${last}")
      set(slowTestName "PrimeStruct_${suiteId}_slow_${first}_${last}")
      add_test(NAME ${slowTestName} COMMAND ${slowShardCommand})
      set_tests_properties(${slowTestName} PROPERTIES TIMEOUT 300 LABELS "parallel-safe"
                           ENVIRONMENT "PRIMESTRUCT_MATRIX_CONFIGS=slow")
    endforeach()
  endforeach()
  # The concurrent corpus (TODO-5900, tests/vm_threads_corpus.txt): every concurrent program runs on the eager
  # schedule and under `primevm --vm-threads` PrimeStructVmThreadsCorpusRepeats times, each threads run printing what
  # the eager run printed. A `matrix` entry is one case: one primevm process compiles the program once and runs the
  # module all 20 times (`--vm-repeat`, runThreadsCorpus in tests/unit/program_matrix/program_matrix.h), so the
  # front end (0.1 to 1.1 s) is paid twice per program (the eager run and the threads run), not 21 times, and no
  # entry takes more than a second or two alone. A `cases` entry runs a compile-run case whose runs are separate
  # `primec --emit=vm` processes, a few per entry and the rest in further rounds (entries stay below the 5 s
  # guardrail; a loaded gate stretches them, so no entry is made longer). `matrix`
  # lines are program-matrix suites, `cases` lines single doctest cases. scripts/check_vm_threads_corpus.py (a ctest
  # entry below) keeps the list complete; scripts/tsan_vm_check.sh runs the same list against a ThreadSanitizer build.
  set(PrimeStructVmThreadsCorpusRepeats 20)
  set(PrimeStructVmThreadsCorpusCaseRepeatsPerEntry 4)
  # A program whose own run is long (not its front end) takes fewer threads runs per entry and more rounds:
  # <suite>_<case index>=<runs per entry>. tasks_25 is task_heap_churn, about 1 s a run.
  set(PrimeStructVmThreadsCorpusRunsPerEntry tasks_25=2)
  set(PrimeStructVmThreadsCorpusList "${CMAKE_SOURCE_DIR}/tests/vm_threads_corpus.txt")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PrimeStructVmThreadsCorpusList}")
  file(STRINGS "${PrimeStructVmThreadsCorpusList}" PrimeStructVmThreadsCorpusLines)
  function(primeStructAddCorpusRounds namePrefix perEntry)
    math(EXPR rounds "(${PrimeStructVmThreadsCorpusRepeats} + ${perEntry} - 1) / ${perEntry}")
    foreach(round RANGE 1 ${rounds})
      primestructWatchedCommand(corpusCommand 300 ${ARGN})
      add_test(NAME ${namePrefix}_r${round} COMMAND ${corpusCommand})
      set_tests_properties(${namePrefix}_r${round} PROPERTIES
        TIMEOUT 300 LABELS "parallel-safe"
        ENVIRONMENT "PRIMESTRUCT_VM_THREADS_CORPUS=${perEntry}")
    endforeach()
  endfunction()
  set(primeStructCorpusCaseIndex 0)
  foreach(corpusLine IN LISTS PrimeStructVmThreadsCorpusLines)
    string(REGEX REPLACE "#.*$" "" corpusLine "${corpusLine}")
    string(STRIP "${corpusLine}" corpusLine)
    if(corpusLine STREQUAL "")
      continue()
    endif()
    string(REPLACE "|" ";" corpusFields "${corpusLine}")
    list(GET corpusFields 0 corpusKind)
    list(GET corpusFields 1 corpusSuite)
    if(corpusKind STREQUAL "matrix")
      list(GET corpusFields 3 corpusPerEntry)
      string(REPLACE "primestruct.program_matrix." "" corpusShort "${corpusSuite}")
      set(corpusCases "")
      foreach(entry IN LISTS PrimeStructProgramMatrixCaseCounts)
        if(entry MATCHES "^${corpusShort}=([0-9]+)$")
          set(corpusCases "${CMAKE_MATCH_1}")
        endif()
      endforeach()
      if(corpusCases STREQUAL "")
        message(FATAL_ERROR "corpus suite ${corpusSuite} has no case count in PrimeStructProgramMatrixCaseCounts")
      endif()
      foreach(index RANGE 1 ${corpusCases})
        set(corpusEntryRuns ${corpusPerEntry})
        foreach(entry IN LISTS PrimeStructVmThreadsCorpusRunsPerEntry)
          if(entry MATCHES "^${corpusShort}_${index}=([0-9]+)$")
            set(corpusEntryRuns "${CMAKE_MATCH_1}")
          endif()
        endforeach()
        primeStructAddCorpusRounds("PrimeStruct_vm_threads_corpus_${corpusShort}_${index}" ${corpusEntryRuns}
          $<TARGET_FILE:PrimeStruct_program_matrix_tests> "--test-suite=${corpusSuite}" "--order-by=file"
          "--first=${index}" "--last=${index}")
      endforeach()
    elseif(corpusKind STREQUAL "cases")
      list(GET corpusFields 3 corpusCaseName)
      math(EXPR primeStructCorpusCaseIndex "${primeStructCorpusCaseIndex} + 1")
      primeStructSelectDoctestTarget(corpusTarget "${corpusSuite}")
      primeStructAddCorpusRounds("PrimeStruct_vm_threads_corpus_cases_${primeStructCorpusCaseIndex}"
        ${PrimeStructVmThreadsCorpusCaseRepeatsPerEntry}
        $<TARGET_FILE:${corpusTarget}> "--test-suite=${corpusSuite}" "--test-case=${corpusCaseName}"
        "--order-by=file")
    endif()
  endforeach()
  add_test(
    NAME PrimeStruct_vm_threads_corpus_registration
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_vm_threads_corpus.py --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_vm_threads_corpus_registration PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_vm_threads_corpus_registration_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_vm_threads_corpus.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_vm_threads_corpus_registration_self_test PROPERTIES TIMEOUT 60)
  addPrimeStructSuiteRegistration(
    PrimeStruct_program_matrix_suite_registration
    PrimeStruct_program_matrix_tests
    expected_program_matrix_doctest_suites.txt
    ${PrimeStructProgramMatrixTestSuites}
  )
  addPrimeStructSuiteRegistration(
    PrimeStruct_backend_ir_suite_registration
    PrimeStruct_backend_ir_tests
    expected_backend_ir_doctest_suites.txt
    ${PrimeStructBackendIrTestSuites}
  )
  addPrimeStructSuiteRegistration(
    PrimeStruct_backend_runtime_suite_registration
    PrimeStruct_backend_runtime_tests
    expected_backend_runtime_doctest_suites.txt
    ${PrimeStructBackendRuntimeTestSuites}
  )
  addPrimeStructSuiteRegistration(
    PrimeStruct_compile_run_suite_registration
    PrimeStruct_compile_run_tests
    expected_compile_run_doctest_suites.txt
    ${PrimeStructCompileRunSuites}
  )
  addPrimeStructSuiteRegistration(
    PrimeStruct_parser_suite_registration
    PrimeStruct_parser_tests
    expected_parser_doctest_suites.txt
    ${PrimeStructParserTestSuites}
  )
  addPrimeStructSuiteRegistration(
    PrimeStruct_semantics_suite_registration
    PrimeStruct_semantics_tests
    expected_semantics_doctest_suites.txt
    ${PrimeStructSemanticsTestSuites}
  )
  addPrimeStructSuiteRegistration(
    PrimeStruct_text_filter_suite_registration
    PrimeStruct_text_filter_tests
    expected_text_filter_doctest_suites.txt
    ${PrimeStructTextFilterTestSuites}
  )

  # TODO-5366 / TODO-5367: finished-TODO index and failing-tests registry hygiene.
  add_test(
    NAME PrimeStruct_todo_finished_index
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/archive_todo_finished.py
            --root ${CMAKE_SOURCE_DIR} --check
  )
  set_tests_properties(PrimeStruct_todo_finished_index PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_todo_finished_index_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_archive_todo_finished.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_todo_finished_index_self_test PROPERTIES TIMEOUT 60)
  # TODO-6380: a stopped ctest run must not publish the previous run's failures (cmake/ResetCTestLogs.cmake).
  add_custom_target(primestruct_reset_ctest_logs ALL
    COMMAND ${CMAKE_COMMAND} -DBUILD_DIR=${CMAKE_BINARY_DIR} -P ${CMAKE_SOURCE_DIR}/cmake/ResetCTestLogs.cmake
    COMMENT "Removing the previous ctest run's logs"
    VERBATIM)
  add_test(
    NAME PrimeStruct_ctest_scratch_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_ctest_scratch.py
            --repo-root ${CMAKE_SOURCE_DIR} --ctest ${CMAKE_CTEST_COMMAND}
  )
  set_tests_properties(PrimeStruct_ctest_scratch_self_test PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_failing_tests_doc
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_failing_tests_doc.py
            --build-dir ${CMAKE_BINARY_DIR} --root ${CMAKE_SOURCE_DIR} --ctest ${CMAKE_CTEST_COMMAND}
  )
  set_tests_properties(PrimeStruct_failing_tests_doc PROPERTIES TIMEOUT 120)
  add_test(
    NAME PrimeStruct_failing_tests_doc_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_failing_tests_doc.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_failing_tests_doc_self_test PROPERTIES TIMEOUT 60)

  # TODO-5364: every VM string lookup goes through resolveVmString.
  add_test(
    NAME PrimeStruct_vm_string_lookups
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_vm_string_lookups.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_vm_string_lookups PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_vm_string_lookups_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_vm_string_lookups.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_vm_string_lookups_self_test PROPERTIES TIMEOUT 60)
  # TODO-5361: one table row per IR opcode.
  add_test(
    NAME PrimeStruct_ir_opcode_table
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_ir_opcode_table.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_ir_opcode_table PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_ir_opcode_table_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_ir_opcode_table.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_ir_opcode_table_self_test PROPERTIES TIMEOUT 60)
  # TODO-5353: src/semantics files stay under 1200 lines (allowlist only shrinks).
  add_test(
    NAME PrimeStruct_source_file_sizes
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_source_file_sizes.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_source_file_sizes PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_source_file_sizes_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_source_file_sizes.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_source_file_sizes_self_test PROPERTIES TIMEOUT 60)

  # TODO-6469: the StepByStep word pictures (examples/apps/hsk1_tutor/course/images/*.svg) are small inert SVG files that
  # the vocabulary names, and their contact sheet is current.
  add_test(
    NAME PrimeStruct_hsk1_images
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_hsk1_images.py
  )
  set_tests_properties(PrimeStruct_hsk1_images PROPERTIES TIMEOUT 60)
  # The StepByStep course data (examples/apps/hsk1_tutor/course/*.json): every file parses, ids are unique and references
  # resolve. It replaced the VM check programs on 2026-12-04 (owner's decision: fast JSON checks only).
  add_test(
    NAME PrimeStruct_hsk1_course
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_hsk1_course.py)
  set_tests_properties(PrimeStruct_hsk1_course PROPERTIES TIMEOUT 60)

  # TODO-5368: docs/PrimeStruct.md is an index of docs/spec/*.md parts.
  add_test(
    NAME PrimeStruct_spec_docs
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_spec_docs.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_spec_docs PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_spec_docs_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_spec_docs.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_spec_docs_self_test PROPERTIES TIMEOUT 60)

  # The tracked stdlib symbol manifests must equal what the generator writes.
  add_test(
    NAME PrimeStruct_stdlib_manifests_fresh
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_stdlib_manifests.py
            --root ${CMAKE_SOURCE_DIR}
            --generator $<TARGET_FILE:generate_stdlib_manifest>
            --scratch ${CMAKE_BINARY_DIR}
  )
  set_tests_properties(PrimeStruct_stdlib_manifests_fresh PROPERTIES TIMEOUT 60)

  # TODO-5374: string-tagged collection family comparisons may only shrink.
  add_test(
    NAME PrimeStruct_collection_family_compares
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_collection_family_compares.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_collection_family_compares PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_collection_family_compares_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_collection_family_compares.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_collection_family_compares_self_test PROPERTIES TIMEOUT 60)

  # TODO-5396: TODO-id citations in production comments must resolve.
  add_test(
    NAME PrimeStruct_todo_references
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_todo_references.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_todo_references PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_todo_references_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_todo_references.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_todo_references_self_test PROPERTIES TIMEOUT 60)

  # The test watchdog wrapper (docs/TestWatchdog.md) has fixture tests that drive fake children with an injected clock.
  add_test(
    NAME PrimeStruct_test_watchdog_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_test_watchdog.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_test_watchdog_self_test PROPERTIES TIMEOUT 120)

  # TODO-5418: refactor helpers and the finish-TODO flow have fixture tests.
  add_test(
    NAME PrimeStruct_finish_todo_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_finish_todo.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_finish_todo_self_test PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_refactor_tools_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_refactor_tools.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_refactor_tools_self_test PROPERTIES TIMEOUT 60)

  # TODO-5354: guard CTest registration of the doctest binaries and keep the
  # generated test inventory current.
  add_test(
    NAME PrimeStruct_test_registration
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_test_registration.py
            --build-dir ${CMAKE_BINARY_DIR} --root ${CMAKE_SOURCE_DIR} --ctest ${CMAKE_CTEST_COMMAND}
  )
  set_tests_properties(PrimeStruct_test_registration PROPERTIES TIMEOUT 300)
  add_test(
    NAME PrimeStruct_test_registration_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_test_registration.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_test_registration_self_test PROPERTIES TIMEOUT 60)
  # TODO-5355: dump comparisons must normalize wall-clock values.
  add_test(
    NAME PrimeStruct_dump_comparison_audit
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/check_dump_comparisons.py
            --root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_dump_comparison_audit PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_dump_comparison_audit_self_test
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/scripts/test_check_dump_comparisons.py
            --repo-root ${CMAKE_SOURCE_DIR}
  )
  set_tests_properties(PrimeStruct_dump_comparison_audit_self_test PROPERTIES TIMEOUT 60)
  add_test(
    NAME PrimeStruct_test_inventory
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/generate_test_inventory.py
            --root ${CMAKE_SOURCE_DIR} --check
  )
  set_tests_properties(PrimeStruct_test_inventory PROPERTIES TIMEOUT 60)

  # Attach each CTest test name to its environment so helper wrappers can
  # attribute runtime/memory observations to the owning CTest registration.
  get_property(allPrimeStructTests DIRECTORY PROPERTY TESTS)
  foreach(testName IN LISTS allPrimeStructTests)
    set_property(TEST "${testName}" APPEND PROPERTY ENVIRONMENT
                 "PRIMESTRUCT_CURRENT_CTEST_NAME=${testName}")
  endforeach()
endif()
