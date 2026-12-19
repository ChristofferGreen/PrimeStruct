set(PRIMESTRUCT_HIR_SOURCES
  HirAstFacts.cpp
  HirCallTargets.cpp
  HirContractClauses.cpp
  HirIndex.cpp
  HirLowerer.cpp
  HirLowererCalls.cpp
  HirLowererExpr.cpp
  HirLowererStmt.cpp
  HirLowererTypes.cpp
  HirPrinter.cpp
  HirVerifier.cpp
)

add_library(primec_hir_lib ${PRIMESTRUCT_HIR_SOURCES})
target_include_directories(primec_hir_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_hir_lib PUBLIC primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_hir_lib)

install(TARGETS primec_hir_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
