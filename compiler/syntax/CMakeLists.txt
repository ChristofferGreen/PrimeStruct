set(PRIMESTRUCT_FRONTEND_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/ast/AstPrinter.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/CompileTimeCallable.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/CompileTimeEvaluation.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/CompileTimeValue.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/ExpandedSourceBuilder.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/FrontendSyntax.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/ImportAllowlist.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/ImportResolver.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/ImportResolverHelpers.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/Lexer.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/SourceOverrides.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/SymbolInterner.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/TypeTable.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/TokenTree.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/support/SourceLocationMapper.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/support/TransformRules.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/SemanticProduct.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/SemanticProductLookups.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/SemanticProductFormat.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserCore.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserCoreBodyStatements.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserCoreDefinitionBodies.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserCoreDefinitions.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserExpr.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserExprControl.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserHelpers.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserLists.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserListsTransforms.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserListsSignatures.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/parser/ParserNamespaceDefinitions.cpp
  ${PRIMESTRUCT_SEMANTICS_SOURCES}
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterTokenUtils.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterCollections.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterUnaryRewrites.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterOperators.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterEnvelope.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterPipeline.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/StdlibSymbolManifest.cpp
)

add_library(primec_frontend_lib ${PRIMESTRUCT_FRONTEND_SOURCES})
target_include_directories(primec_frontend_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
# The compile-time evaluator reads the VM kernel boundary description (TODO-7302 removes this edge).
target_link_libraries(primec_frontend_lib PUBLIC primec_support_lib primec_runtime_lib)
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
    "${CMAKE_SOURCE_DIR}/compiler/sema/src/SemanticsPch.h")
  foreach(_primestruct_frontend_source IN LISTS PRIMESTRUCT_FRONTEND_SOURCES)
    file(STRINGS "${_primestruct_frontend_source}"
         _primestruct_includes_validator
         REGEX "^#include \"(SemanticsValidator|NameResolver|TypeChecker|SemanticDiagnostics|EffectChecker|BorrowChecker).*\\.h\"")
    if(NOT _primestruct_includes_validator)
      set_source_files_properties("${_primestruct_frontend_source}"
        PROPERTIES SKIP_PRECOMPILE_HEADERS ON)
    endif()
  endforeach()
endif()


install(TARGETS primec_frontend_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
