set(PRIMESTRUCT_IR_SOURCES
  ${CMAKE_SOURCE_DIR}/src/ast/AstMemory.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildCache.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildCopyStep.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildFunctionSteps.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildLibraryCutoff.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildLibraryLinks.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildStepScheduler.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildCommand.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildSubprojects.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildGraphJson.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildOptions.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildRunner.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/BuildScriptCache.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CliDriver.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/DiagnosticSnippets.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CliUsage.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CompilePipeline.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CompilePipelineSource.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CompilePipelineStdlib.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/OperatorHelperPrediction.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/EmitDeps.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/EmbedFileConstants.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/LibraryUses.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/DeclarationText.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/DefinitionDump.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/DefinitionHash.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/DefinitionReferences.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/ImportedDeclarations.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/LibraryArchive.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/LibraryBuild.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/LibraryLink.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/LibraryOwnership.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/InterfaceGenerics.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/ModuleInterface.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/OutlineLevel.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/OutlineCoverage.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/ProgramOutline.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CanonicalProgramText.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/FormatCommand.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/FormatLintCommand.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/SourceFormatter.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLint.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintCommand.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/TestCommand.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/TestCoverage.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintExemptions.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintInference.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintMethodCalls.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintOperators.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintRender.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintSyntax.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintRules.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/RaiseLintScan.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/CompilePipelineStages.cpp
  ${CMAKE_SOURCE_DIR}/src/pipeline/StdlibBareTypeNames.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrBackendProfiles.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrInliner.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrFmaExpansion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrIndirectCallExpansion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrOptimizer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassCfgSimplify.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassLoopRotate.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassIfConvert.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassConstFold.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassCopyProp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassLocalSroa.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassDeadStore.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/optimizer/IrPassPeephole.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrPrinterHelpers.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrPreparation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrPrinter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrVirtualRegisterAllocator.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrVirtualRegisterLiveness.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrVirtualRegisterScheduler.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrVirtualRegisterSpillInsertion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/IrVirtualRegisterVerifier.cpp
  ${PRIMESTRUCT_IR_LOWERER_SOURCES}
)

# IR container pieces a runtime-only host needs: bytecode (de)serialization and
# VM-target validation. Deliberately free of parser/semantics/lowerer code.
add_library(primec_ir_core_lib IrCfg.cpp IrLinkFiles.cpp IrLinker.cpp IrLocalEscape.cpp IrModulePrinter.cpp IrSerializer.cpp IrValidation.cpp
            IrVirtualRegisterLowering.cpp)
target_include_directories(primec_ir_core_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ir_core_lib PUBLIC primec_support_lib)
primestructEnableWarnings(primec_ir_core_lib)


add_library(primec_ir_lib ${PRIMESTRUCT_IR_SOURCES})
target_include_directories(primec_ir_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ir_lib PUBLIC primec_ir_core_lib primec_hir_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_ir_lib)


install(TARGETS primec_ir_core_lib primec_ir_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
