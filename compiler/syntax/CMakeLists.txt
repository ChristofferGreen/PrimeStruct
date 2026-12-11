primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_SYNTAX_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/ast/AstMemory.cpp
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
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterTokenUtils.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterCollections.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterUnaryRewrites.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterOperators.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterEnvelope.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/text_filter/TextFilterPipeline.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/frontend/StdlibSymbolManifest.cpp
)

add_library(primec_syntax_lib ${PRIMESTRUCT_SYNTAX_SOURCES})
target_include_directories(primec_syntax_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
# The compile-time evaluator reads the VM kernel boundary description (TODO-7302 removes this edge).
target_link_libraries(primec_syntax_lib PUBLIC primec_support_lib primec_runtime_lib)
primestructEnableWarnings(primec_syntax_lib)

install(TARGETS primec_syntax_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
