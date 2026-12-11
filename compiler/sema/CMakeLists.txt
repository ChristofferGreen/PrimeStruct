set(_primestruct_semantics_sources
  src/helpers/SemanticsBindingTypeHelpers.cpp
  src/helpers/SemanticsBuiltinPathHelpers.cpp
  src/helpers/SemanticsBuiltinPathHelpersRewrites.cpp
  src/helpers/SemanticsBuiltinPathHelpersSoa.cpp
  src/helpers/SemanticsCallPathHelpers.cpp
  src/pipeline/SemanticsDefinitionPrepass.cpp
  src/pipeline/SemanticsDefinitionPartitioner.cpp
  src/pipeline/SemanticValidationResult.cpp
  src/pipeline/SemanticValidationPlan.cpp
  src/helpers/SemanticsReturnKindHelpers.cpp
  src/graph/SemanticReturnDependencyOrder.cpp
  src/helpers/SemanticsHelpersCore.cpp
  src/helpers/SemanticsHelpersValidation.cpp
  src/helpers/SemanticsArgumentOrdering.cpp
  src/monomorph/TemplateMonomorph.cpp
  src/monomorph/TemplateMonomorphContext.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorPaths.cpp
  src/monomorph/OverloadTypeMatching.cpp
  src/monomorph/TemplateMonomorphCoreUtilities.cpp
  src/monomorph/TemplateMonomorphSetupUtilities.cpp
  src/monomorph/collections/TemplateMonomorphCollectionCompatibilityPaths.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionTypeHelpers.cpp
  src/monomorph/TemplateMonomorphSourceDefinitionSetup.cpp
  src/monomorph/TemplateMonomorphFallbackTypeInference.cpp
  src/monomorph/TemplateMonomorphMethodTargets.cpp
  src/monomorph/TemplateMonomorphBindingCallInference.cpp
  src/monomorph/TemplateMonomorphAutoResultBindings.cpp
  src/monomorph/TemplateMonomorphBindingBlockInference.cpp
  src/monomorph/TemplateMonomorphTypeResolution.cpp
  src/monomorph/TemplateMonomorphAssignmentTargetResolution.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionArgumentRewrites.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionConstructorRewrites.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionTargetValueRewrites.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionValueRewrites.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionReceiverResolution.cpp
  src/monomorph/collections/TemplateMonomorphExperimentalCollectionReturnSetup.cpp
  src/monomorph/TemplateMonomorphDefinitionBindingSetup.cpp
  src/monomorph/TemplateMonomorphDefinitionReturnOrchestration.cpp
  src/monomorph/collections/TemplateMonomorphDefinitionExperimentalCollectionRewrites.cpp
  src/monomorph/rewrites/TemplateMonomorphExecutionRewrites.cpp
  src/monomorph/rewrites/TemplateMonomorphDefinitionRewrites.cpp
  src/monomorph/TemplateMonomorphTemplateSpecialization.cpp
  src/monomorph/TemplateMonomorphImplicitTemplateInference.cpp
  src/monomorph/TemplateMonomorphImplicitTemplateInferencePacks.cpp
  src/monomorph/TemplateMonomorphImplicitTemplateInferenceSoa.cpp
  src/monomorph/collections/TemplateMonomorphBorrowedVectorRewrites.cpp
  src/monomorph/rewrites/TemplateMonomorphExpressionRewrite.cpp
  src/monomorph/rewrites/TemplateMonomorphTextConcat.cpp
  src/monomorph/rewrites/TemplateMonomorphCallableRewrites.cpp
  src/monomorph/rewrites/TemplateMonomorphExpectedTypeSites.cpp
  src/monomorph/rewrites/TemplateMonomorphIntegerLiteralConversion.cpp
  src/monomorph/rewrites/TemplateMonomorphTextViewConversions.cpp
  src/monomorph/rewrites/TemplateMonomorphPrintTextRewrite.cpp
  src/monomorph/rewrites/TemplateMonomorphRewriteReceiverResolution.cpp
  src/monomorph/rewrites/TemplateMonomorphRewriteHelperPaths.cpp
  src/monomorph/rewrites/TemplateMonomorphRewriteConstructorValues.cpp
  src/monomorph/rewrites/TemplateMonomorphRewriteNameRules.cpp
  src/monomorph/rewrites/TemplateMonomorphRewriteCallRules.cpp
  src/monomorph/rewrites/TemplateMonomorphReferenceConstructorRules.cpp
  src/monomorph/rewrites/TemplateMonomorphReferenceHelperRules.cpp
  src/monomorph/TemplateMonomorphFinalOrchestration.cpp
  src/graph/CondensationDag.cpp
  src/graph/StronglyConnectedComponents.cpp
  src/graph/TypeResolutionGraph.cpp
  src/graph/TypeResolutionGraphPreparation.cpp
  src/product/SemanticPublicationBuilders.cpp
  src/product/SemanticPublicationBuildersSupport.cpp
  src/product/SemanticPublicationBuildersRouting.cpp
  src/product/SemanticPublicationBuildersRequirements.cpp
  src/product/SemanticPublicationBuildersFacts.cpp
  src/pipeline/SemanticsValidationBenchmarkOrchestration.cpp
  src/pipeline/SemanticsValidationPublicationOrchestration.cpp
  src/effects/EffectCeiling.cpp
  src/effects/EffectChecker.cpp
  src/effects/EffectInference.cpp
  src/effects/PurityAnalysis.cpp
  src/effects/PurityAssertions.cpp
  src/TestTransform.cpp
  src/pipeline/SemanticsValidate.cpp
  src/SemanticsValidateKeyValueRewrites.cpp
  src/SemanticsValidateBuiltinSoaMetadata.cpp
  src/SemanticsValidateBuiltinSoaRewrites.cpp
  src/SemanticsValidateBuiltinSoaRewritesAccessCountRewrites.cpp
  src/SemanticsValidateBuiltinSoaRewritesMutatorRewrites.cpp
  src/SemanticsValidateSoaRewriteSupport.cpp
  src/SemanticsValidateSoaFieldViewReceiver.cpp
  src/SemanticsValidateCompileTimeIf.cpp
  src/SemanticsValidateExperimentalSoaFieldViewRewrites.cpp
  src/SemanticsValidateExperimentalSoaFieldViewRewritesHelperRewrites.cpp
  src/SemanticsValidateExperimentalSoaFieldViewRewritesCarrierRewrites.cpp
  src/SemanticsValidateExperimentalSoaMethodRewrites.cpp
  src/SemanticsValidateExperimentalSoaMethodRewritesBorrowedHelpers.cpp
  src/SemanticsValidateConvertConstructors.cpp
  src/SemanticsSliceLoanCallHelpers.cpp
  src/SemanticsSliceLoanParameterUse.cpp
  src/SemanticsSoaFieldReceivers.cpp
  src/SemanticsValidateSliceLoans.cpp
  src/SemanticsBorrowedParameterMessages.cpp
  src/definitions/SemanticsFieldModifiers.cpp
  src/SemanticsReadOnlyRoots.cpp
  src/SemanticsVectorElementPlaces.cpp
  src/SemanticsSendable.cpp
  src/SemanticsSummaryTransform.cpp
  src/SemanticsValidateExperimentalGfxConstructors.cpp
  src/SemanticsValidateLambdaClosures.cpp
  src/SemanticsValidateFunctionTypeRewrite.cpp
  src/SemanticsValidateFunctionForwarders.cpp
  src/SemanticsValidateFunctionValues.cpp
  src/SemanticsValidateTypeAliases.cpp
  src/SemanticsRangeForLoops.cpp
  src/SemanticsValidateExperimentalGfxConstructorsContext.cpp
  src/SemanticsValidateOmittedStructInitializers.cpp
  src/helpers/SemanticsAstBuilders.cpp
  src/SemanticsValidateReflectionGeneratedHelpersCloneDebug.cpp
  src/SemanticsValidateReflectionGeneratedHelpersCompare.cpp
  src/SemanticsValidateReflectionGeneratedHelpers.cpp
  src/SemanticsValidateReflectionGeneratedHelpersSerialization.cpp
  src/SemanticsValidateReflectionGeneratedHelpersState.cpp
  src/SemanticsValidateReflectionGeneratedHelpersValidate.cpp
  src/SemanticsValidateReflectionMetadataContext.cpp
  src/SemanticsValidateReflectionMetadata.cpp
  src/SemanticsValidateSoaBindingExtraction.cpp
  src/SemanticsValidateTransformsEnums.cpp
  src/SemanticsValidateTransforms.cpp
  src/inference/SemanticsValidatorGraphLocalAuto.cpp
  src/pipeline/SemanticsWorkerSymbolMerge.cpp
  src/typecheck/NameResolver.cpp
  src/typecheck/TypeCheckerInference.cpp
  src/typecheck/TypeChecker.cpp
  src/validator/SemanticsValidator.cpp
  src/product/SemanticsValidatorSnapshots.cpp
  src/product/SemanticsValidatorSnapshotsFacts.cpp
  src/product/SemanticsValidatorSnapshotsPublicationFacts.cpp
  src/product/SemanticsValidatorSnapshotLocals.cpp
  src/validator/SemanticsValidatorValidationContext.cpp
  src/validator/SemanticsValidatorDiagnostics.cpp
  src/BorrowChecker.cpp
  src/BorrowCheckerEscapes.cpp
  src/BorrowCheckerTaskHandles.cpp
  src/validator/SemanticsValidatorResultHelpers.cpp
  src/definitions/SemanticsValidatorBuild.cpp
  src/definitions/SemanticsValidatorBuildTransforms.cpp
  src/definitions/SemanticsValidatorBuildRequirements.cpp
  src/definitions/SemanticsValidatorDefinitionPathIndex.cpp
  src/definitions/SemanticsValidatorBuildImports.cpp
  src/definitions/SemanticsValidatorBuildReturnKinds.cpp
  src/definitions/SemanticsValidatorBuildLifecycle.cpp
  src/definitions/SemanticsValidatorBuildParameters.cpp
  src/definitions/SemanticsValidatorBuildCallResolution.cpp
  src/definitions/SemanticsValidatorBuildStructFields.cpp
  src/definitions/SemanticsValidatorBuildUninitialized.cpp
  src/definitions/SemanticsValidatorBuildUtility.cpp
  src/definitions/SemanticsValidatorBuildDirectCallBinding.cpp
  src/definitions/SemanticsValidatorBuildInitializerInference.cpp
  src/definitions/SemanticsValidatorBuildInitializerInferenceSoaHelpers.cpp
  src/definitions/SemanticsValidatorBuildInitializerInferenceBindings.cpp
  src/definitions/SemanticsValidatorBuildInitializerInferenceCalls.cpp
  src/effects/SemanticsValidatorEffectFreeCollections.cpp
  src/expr/SemanticsValidatorExprBlock.cpp
  src/expr/SemanticsValidatorExprCaptureSplitStep.cpp
  src/expr/SemanticsValidatorExprBodyArguments.cpp
  src/expr/SemanticsValidatorExprControlFlow.cpp
  src/expr/calls/SemanticsValidatorExprDispatchBootstrap.cpp
  src/expr/calls/SemanticsValidatorExprPreDispatchDirectCalls.cpp
  src/expr/calls/SemanticsValidatorExprMethodCompatibilitySetup.cpp
  src/expr/collections/SemanticsValidatorExprCollectionDispatchSetup.cpp
  src/expr/collections/SemanticsValidatorExprCollectionAccessSetup.cpp
  src/expr/calls/SemanticsValidatorExprMethodTargetResolution.cpp
  src/expr/calls/SemanticsValidatorExprMethodTargetResolutionGenericFallback.cpp
  src/expr/calls/SemanticsValidatorExprMethodTargetResolutionResolve.cpp
  src/inference/method_targets/SemanticsValidatorMethodTargetResolutionDetail.cpp
  src/inference/method_targets/SemanticsValidatorMethodTargetVectorResolvers.cpp
  src/inference/method_targets/SemanticsValidatorMethodTargetStringResolver.cpp
  src/inference/method_targets/SemanticsValidatorMethodTargetKeyValueResolvers.cpp
  src/inference/method_targets/SemanticsValidatorMethodTargetArgsPackResolvers.cpp
  src/inference/method_targets/SemanticsValidatorMethodTargetStructSumResolvers.cpp
  src/expr/collections/SemanticsValidatorExprDirectCollectionFallbacks.cpp
  src/expr/calls/SemanticsValidatorExprPostAccessPrechecks.cpp
  src/expr/calls/SemanticsValidatorExprBuiltinContextSetup.cpp
  src/expr/collections/SemanticsValidatorExprCollectionAccess.cpp
  src/expr/collections/SemanticsValidatorExprCollectionAccessValidation.cpp
  src/expr/collections/SemanticsValidatorExprCollectionCountCapacity.cpp
  src/expr/collections/SemanticsValidatorExprCountCapacityBuiltins.cpp
  src/expr/collections/SemanticsValidatorExprLateCollectionAccessFallbacks.cpp
  src/expr/SemanticsValidatorExprLateFallbackBuiltins.cpp
  src/expr/collections/SemanticsValidatorExprCollectionPredicates.cpp
  src/expr/collections/SemanticsValidatorExprCollectionLiterals.cpp
  src/expr/SemanticsValidatorExprFieldResolution.cpp
  src/expr/SemanticsValidatorExprGpuBuffer.cpp
  src/expr/SemanticsValidatorExprLambda.cpp
  src/expr/SemanticsValidatorExprLateCallCompatibility.cpp
  src/expr/collections/SemanticsValidatorExprMapSoaBuiltins.cpp
  src/expr/calls/SemanticsValidatorExprMethodResolution.cpp
  src/expr/SemanticsValidatorExprNumeric.cpp
  src/expr/SemanticsValidatorExprNumericPredicates.cpp
  src/expr/calls/SemanticsValidatorExprArgumentValidation.cpp
  src/expr/collections/SemanticsValidatorExprArgumentValidationCollections.cpp
  src/expr/SemanticsValidatorExprLateBuiltins.cpp
  src/expr/collections/SemanticsValidatorExprLateMapSoaBuiltins.cpp
  src/expr/SemanticsValidatorExprLateUnknownTargetFallbacks.cpp
  src/expr/calls/SemanticsValidatorExprNamedArgumentBuiltins.cpp
  src/typecheck/AssignScalarTypeCheck.cpp
  src/expr/SemanticsValidatorExprMutationBorrows.cpp
  src/expr/SemanticsValidatorExprPointerLike.cpp
  src/effects/ReferenceParameterEffects.cpp
  src/validator/SemanticsValidatorValueTypeMismatch.cpp
  src/expr/calls/SemanticsValidatorExprReceiverPaths.cpp
  src/validator/SemanticsValidatorCollectionHelperRewrites.cpp
  src/expr/SemanticsValidatorExprResultFile.cpp
  src/expr/SemanticsValidatorExprScalarPointerMemory.cpp
  src/expr/calls/SemanticsValidatorExprResolvedCallSetup.cpp
  src/expr/calls/SemanticsValidatorExprResolvedCallArguments.cpp
  src/expr/SemanticsValidatorExprStructConstructors.cpp
  src/definitions/SemanticsPrivateDefinitionAccess.cpp
  src/definitions/SemanticsPrivateFieldAccess.cpp
  src/expr/SemanticsValidatorExprSumConstructors.cpp
  src/expr/SemanticsValidatorExprPick.cpp
  src/expr/SemanticsValidatorExprTry.cpp
  src/expr/collections/SemanticsValidatorExprVectorHelpers.cpp
  src/expr/calls/SemanticsValidatorExprCallResolution.cpp
  src/expr/SemanticsValidatorExpr.cpp
  src/expr/calls/SemanticsValidatorExprCallFormRules.cpp
  src/expr/calls/SemanticsValidatorExprCallVectorRules.cpp
  src/expr/calls/SemanticsValidatorExprCallTargetRules.cpp
  src/expr/calls/SemanticsValidatorExprCallResolveRules.cpp
  src/inference/collections/SemanticsValidatorInferCollectionCompatibility.cpp
  src/inference/collections/SemanticsValidatorInferCollectionCompatibilityDirects.cpp
  src/inference/collections/SemanticsValidatorInferCollectionCallResolution.cpp
  src/inference/collections/SemanticsValidatorInferCollectionReturnInference.cpp
  src/inference/collections/SemanticsValidatorInferCollectionReturnInferenceQuery.cpp
  src/inference/collections/SemanticsValidatorInferCollectionBufferAndMapResolvers.cpp
  src/inference/collections/SemanticsValidatorInferCollectionStringResolver.cpp
  src/inference/collections/SemanticsValidatorInferCollectionCountCapacity.cpp
  src/inference/collections/SemanticsValidatorInferCollectionDirectCountCapacity.cpp
  src/inference/collections/SemanticsValidatorInferCollectionDispatch.cpp
  src/inference/collections/SemanticsValidatorInferCollectionDispatchSetup.cpp
  src/inference/SemanticsValidatorInferLateFallbackBuiltins.cpp
  src/inference/collections/SemanticsValidatorInferCollections.cpp
  src/inference/SemanticsValidatorInferControlFlow.cpp
  src/inference/SemanticsValidatorInferDefinition.cpp
  src/inference/SemanticsValidatorInferGraph.cpp
  src/inference/SemanticsValidatorInferMethodResolution.cpp
  src/inference/SemanticsValidatorInferMethodResolutionHelpers.cpp
  src/inference/SemanticsValidatorInferPreDispatchCalls.cpp
  src/inference/SemanticsValidatorInferResolvedCalls.cpp
  src/inference/SemanticsValidatorInferScalarBuiltins.cpp
  src/inference/SemanticsValidatorInferStructReturnHelpers.cpp
  src/inference/SemanticsValidatorInferTargetResolution.cpp
  src/inference/SemanticsValidatorInferUtility.cpp
  src/inference/SemanticsValidatorInferStructReturn.cpp
  src/inference/SemanticsValidatorInfer.cpp
  src/pipeline/SemanticsValidatorPassesDiagnostics.cpp
  src/pipeline/SemanticsValidatorPassesDefinitions.cpp
  src/definitions/SemanticsFunctionAddressDeclarations.cpp
  src/definitions/SemanticsFunctionRoutines.cpp
  src/pipeline/SemanticsValidatorPassesEffectFree.cpp
  src/pipeline/SemanticsValidatorPassesExecutions.cpp
  src/pipeline/SemanticsValidatorPassesOmittedInitializers.cpp
  src/pipeline/SemanticsValidatorPassesStructLayouts.cpp
  src/pipeline/SemanticsValidatorPassesUninitialized.cpp
  src/pipeline/SemanticsValidatorPasses.cpp
  src/bindings/SemanticsValidatorBindingHelpers.cpp
  src/bindings/SemanticsValidatorBindingFormRules.cpp
  src/bindings/SemanticsValidatorBindingInitializerRules.cpp
  src/bindings/SemanticsValidatorBindingStorageRules.cpp
  src/effects/SemanticsArrayCopyEffect.cpp
  src/typecheck/SemanticsInferredCollectionReturn.cpp
  src/bindings/SemanticsValidatorBindingReferenceResolver.cpp
  src/bindings/SemanticsValidatorBindingReferenceRules.cpp
  src/bindings/SemanticsValidatorBindingRecordRules.cpp
  src/statements/SemanticsValidatorStatementBodyArguments.cpp
  src/statements/SemanticsValidatorStatementBuiltins.cpp
  src/statements/SemanticsValidatorStatementContainerHelpers.cpp
  src/statements/SemanticsValidatorStatementControlFlow.cpp
  src/definitions/SemanticsValidatorRangeForElementType.cpp
  src/statements/SemanticsValidatorStatementLoopCountStep.cpp
  src/statements/SemanticsValidatorStatementPrintability.cpp
  src/statements/SemanticsValidatorStatementReturns.cpp
  src/statements/SemanticsValidatorStatementReturnsAlways.cpp
  src/statements/SemanticsValidatorStatement.cpp
  src/validator/SemanticsValidatorTraits.cpp
  src/product/RequirementPredicateFacts.cpp
  src/product/RequirementPredicateFactsCore.cpp
  src/product/RequirementPredicateFactsOperands.cpp
  src/product/RequirementPredicateFactsPredicates.cpp
)
list(TRANSFORM _primestruct_semantics_sources PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")

add_library(primec_sema_lib ${_primestruct_semantics_sources})
target_include_directories(primec_sema_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
# The private headers sit in domain directories of src/ and are included as "<domain>/Header.h".
target_include_directories(primec_sema_lib PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(primec_sema_lib PUBLIC primec_syntax_lib primec_support_lib)
primestructEnableWarnings(primec_sema_lib)

# TODO-5352: SemanticsValidator.h (and the standard headers it pulls in) is
# about a third of the compile time of each of the ~120 translation units that
# include it. Precompile it for exactly those units; every other semantics unit
# skips the precompiled header. Detected from the sources so a new unit that
# includes the header is picked up without editing this block.
if(PRIMESTRUCT_SEMANTICS_PCH)
  # With the precompiled header GCC 13 changes inlining enough to report
  # -Warray-bounds/-Wstringop-overflow false positives inside std::string operator+ chains (the
  # memcpy "bounds" are the temporaries' own SSO buffers); the same code builds
  # clean without the PCH. Scoped to this library and GCC only.
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(primec_sema_lib PRIVATE -Wno-array-bounds -Wno-stringop-overflow)
  endif()
  target_precompile_headers(primec_sema_lib PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/validator/SemanticsPch.h")
  foreach(_primestruct_semantics_source IN LISTS _primestruct_semantics_sources)
    file(STRINGS "${_primestruct_semantics_source}"
         _primestruct_includes_validator
         REGEX "^#include \"([a-z_/]*/)?(SemanticsValidator|NameResolver|TypeChecker|SemanticDiagnostics|EffectChecker|BorrowChecker).*\\.h\"")
    if(NOT _primestruct_includes_validator)
      set_source_files_properties("${_primestruct_semantics_source}"
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
  endforeach()
endif()

# The front end as one library: the syntax library and the semantics on top of it.
add_library(primec_frontend_lib INTERFACE)
target_include_directories(primec_frontend_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_frontend_lib INTERFACE primec_sema_lib)

install(TARGETS primec_sema_lib primec_frontend_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
