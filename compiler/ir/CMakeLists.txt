primestructUseComponentIncludeDirs()

# hir/ and lowerer/ are part of this component; the lowerer hands its source list up to this scope.
add_subdirectory(hir)
add_subdirectory(lowerer)

set(PRIMESTRUCT_IR_SOURCES
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrBackendCapabilities.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrInliner.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrFmaExpansion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrIndirectCallExpansion.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrOptimizer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/IrSsaSession.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/SsaFunctionOptCache.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaEditor.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassCfgSimplify.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassConstFold.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassIfConvert.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassSimdVectorize.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassLicm.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassLoopRotate.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassLocalSroa.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassMem2Reg.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassSccp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassCvp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassGvn.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassMemForward.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassCopyProp.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassDeadFunctions.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassDeadStore.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassInline.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassTailMerge.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassTailSelfLoop.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassEraseProvedChecks.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassIvElim.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassSextElim.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/optimizer/ssa/SsaPassPeephole.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrPrinterHelpers.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrPreparation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/product_validation/SemanticProductCallCoverage.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/product_validation/SemanticProductContract.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/product_validation/SemanticProductCoverage.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/product_validation/SemanticProductFacts.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/product_validation/SemanticProductResultCoverage.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/product_validation/SemanticProductStructLayoutCoverage.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrPrinter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterLiveness.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/IrVirtualRegisterVerifier.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaBuilder.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaDominators.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaStructure.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaFromPsir.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaFunctionConverter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaInlineLink.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaModule.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaOpSignature.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaPhiCoalesce.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaPostLowerTransforms.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaPrinter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaRangeAnalysis.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaRangeState.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaRangeTransfer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaStackPlan.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaTargetValidation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaToPsir.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaTypeTable.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ssa/SsaVerifier.cpp
  ${PRIMESTRUCT_IR_LOWERER_SOURCES}
)

# IR container pieces a runtime-only host needs: bytecode (de)serialization and
# VM-target validation. Deliberately free of parser/semantics/lowerer code.
add_library(primec_ir_core_lib src/IrCfg.cpp src/IrForeignLink.cpp src/ForeignCallCode.cpp src/ForeignCppImports.cpp src/ForeignCppThunks.cpp src/IrForeignValidation.cpp src/IrLinkFiles.cpp src/IrLinker.cpp src/IrLocalEscape.cpp src/IrModulePrinter.cpp src/IrSerializer.cpp src/IrSimdValidation.cpp src/IrTargetValidationHelpers.cpp src/IrValidation.cpp
            src/IrVirtualRegisterLowering.cpp src/ssa/SsaLocalEscape.cpp)
target_include_directories(primec_ir_core_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_ir_core_lib PUBLIC primec_support_lib)
primestructEnableWarnings(primec_ir_core_lib)


add_library(primec_ir_lib ${PRIMESTRUCT_IR_SOURCES})
target_include_directories(primec_ir_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
# The private lowerer headers sit in domain directories and are included as "<domain>/IrLowererX.h".
target_include_directories(primec_ir_lib PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/lowerer)
target_link_libraries(primec_ir_lib PUBLIC primec_ir_core_lib primec_hir_lib)
primestructEnableWarnings(primec_ir_lib)


install(TARGETS primec_ir_core_lib primec_ir_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
