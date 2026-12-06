set(PRIMESTRUCT_HIR_SOURCES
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
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_hir_lib PUBLIC primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_hir_lib)

install(TARGETS primec_hir_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
