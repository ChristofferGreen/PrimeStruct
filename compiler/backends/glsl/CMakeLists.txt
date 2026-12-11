primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_GLSL_SOURCES
  src/IrToGlslEmitter.cpp
  src/IrToGlslEmitterFunctionEmitter.cpp
)

add_library(primec_glsl_lib ${PRIMESTRUCT_GLSL_SOURCES})
target_include_directories(primec_glsl_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_glsl_lib PUBLIC primec_ir_core_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_glsl_lib)

install(TARGETS primec_glsl_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
