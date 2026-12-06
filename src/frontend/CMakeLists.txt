set(PRIMESTRUCT_FRONTEND_SOURCES
  ${CMAKE_SOURCE_DIR}/src/ast/AstPrinter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/CompileTimeCallable.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/CompileTimeEvaluation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/CompileTimeValue.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ExpandedSourceBuilder.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/FrontendSyntax.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ImportAllowlist.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ImportResolver.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ImportResolverHelpers.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/Lexer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/SemanticProduct.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/SemanticProductLookups.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/SemanticProductFormat.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserCore.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserCoreBodyStatements.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserCoreDefinitionBodies.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserCoreDefinitions.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserExpr.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserExprControl.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserHelpers.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserLists.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserListsTransforms.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserListsSignatures.cpp
  ${CMAKE_SOURCE_DIR}/src/parser/ParserNamespaceDefinitions.cpp
  ${PRIMESTRUCT_SEMANTICS_SOURCES}
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterHelpers.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterUnaryRewrites.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterPipelineEnvelope.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterPipelineEnvelopeHelpers.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterPipelineOperatorRewrite.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterPipelinePass.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterPipelineScan.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterPipeline.cpp
  ${CMAKE_SOURCE_DIR}/src/text_filter/TextFilterOffsetMap.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/StdlibSymbolManifest.cpp
)

add_library(primec_frontend_lib ${PRIMESTRUCT_FRONTEND_SOURCES})
target_include_directories(primec_frontend_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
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
    "${CMAKE_SOURCE_DIR}/src/semantics/SemanticsPch.h")
  foreach(_primestruct_frontend_source IN LISTS PRIMESTRUCT_FRONTEND_SOURCES)
    file(STRINGS "${_primestruct_frontend_source}"
         _primestruct_includes_validator
         REGEX "^#include \"SemanticsValidator\\.h\"")
    if(NOT _primestruct_includes_validator)
      set_source_files_properties("${_primestruct_frontend_source}"
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
  endforeach()
endif()


install(TARGETS primec_frontend_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
