primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_DRIVER_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildCache.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildCopyStep.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildFunctionSteps.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildLibraryCutoff.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildForeignHeaders.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/ForeignBindgen.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildLibraryLinks.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildStepScheduler.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildCommand.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildSubprojects.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildGraphJson.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildOptions.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildRunner.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/RuntimeManifest.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildScriptCache.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/CliDriver.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/DiagnosticSnippets.cpp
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
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/TestModule.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/PropertyValue.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/PropertyWrapper.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/PropertyTest.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/TestCoverage.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveGen.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveGenExpr.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveGenFrame.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveGenInvariants.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveGenStmt.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveCache.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveSolver.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveModel.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveDiagnose.cpp
  ${CMAKE_SOURCE_DIR}/compiler/driver/src/prove/ProveCommand.cpp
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
)

# The pipeline and the command line drivers: everything that runs a compile from source text to an emitted artifact.
add_library(primec_driver_lib ${PRIMESTRUCT_DRIVER_SOURCES})
target_include_directories(primec_driver_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_driver_lib PUBLIC
  primec_backend_registry_lib primec_runtime_lib)
primestructEnableWarnings(primec_driver_lib)

# Compatibility umbrellas for targets that want the whole compiler.
add_library(primec_backend_lib INTERFACE)
target_include_directories(primec_backend_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_backend_lib INTERFACE primec_driver_lib)

add_library(primec_lib INTERFACE)
target_include_directories(primec_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_lib INTERFACE primec_backend_lib)

install(TARGETS primec_driver_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
