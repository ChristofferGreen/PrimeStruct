# hir/ and lowerer/ are part of this component; the lowerer hands its source list up to this scope.
add_subdirectory(hir)
add_subdirectory(lowerer)

set(PRIMESTRUCT_IR_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/ast/AstMemory.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildCache.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildCopyStep.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildFunctionSteps.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildLibraryCutoff.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildLibraryLinks.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildStepScheduler.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildCommand.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildSubprojects.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildGraphJson.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildOptions.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildRunner.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildScriptCache.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CliDriver.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/DiagnosticSnippets.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CliUsage.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CompilePipeline.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CompilePipelineSource.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CompilePipelineStdlib.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/OperatorHelperPrediction.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/EmitDeps.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/EmbedFileConstants.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/LibraryUses.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/DeclarationText.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/DefinitionDump.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/DefinitionHash.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/DefinitionReferences.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/ImportedDeclarations.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/LibraryArchive.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/LibraryBuild.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/LibraryLink.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/LibraryOwnership.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/InterfaceGenerics.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/ModuleInterface.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/OutlineLevel.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/OutlineCoverage.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/ProgramOutline.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CanonicalProgramText.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/FormatCommand.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/FormatLintCommand.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/SourceFormatter.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLint.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintCommand.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/TestCommand.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/TestCoverage.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintExemptions.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintInference.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintMethodCalls.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintOperators.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintRender.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintSyntax.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintRules.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RaiseLintScan.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CompilePipelineStages.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/StdlibBareTypeNames.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/registry/src/IrBackendProfiles.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrBackendCapabilities.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrInliner.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrFmaExpansion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrIndirectCallExpansion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrOptimizer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassCfgSimplify.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassLoopRotate.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassIfConvert.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassConstFold.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassCopyProp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassLocalSroa.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassDeadStore.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrPassPeephole.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrPrinterHelpers.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrPreparation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrPrinter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterAllocator.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterLiveness.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterScheduler.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterSpillInsertion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterVerifier.cpp
  ${PRIMESTRUCT_IR_LOWERER_SOURCES}
)

# IR container pieces a runtime-only host needs: bytecode (de)serialization and
# VM-target validation. Deliberately free of parser/semantics/lowerer code.
add_library(primec_ir_core_lib src/IrCfg.cpp src/IrLinkFiles.cpp src/IrLinker.cpp src/IrLocalEscape.cpp src/IrModulePrinter.cpp src/IrSerializer.cpp src/IrValidation.cpp
            src/IrVirtualRegisterLowering.cpp)
target_include_directories(primec_ir_core_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_ir_core_lib PUBLIC primec_support_lib)
primestructEnableWarnings(primec_ir_core_lib)


add_library(primec_ir_lib ${PRIMESTRUCT_IR_SOURCES})
target_include_directories(primec_ir_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_ir_lib PUBLIC primec_ir_core_lib primec_hir_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_ir_lib)


install(TARGETS primec_ir_core_lib primec_ir_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
