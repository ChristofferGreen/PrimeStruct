primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_OPT_CPP_SOURCES
  src/ExternalTooling.cpp
  src/CppPrecompiledHeader.cpp
  src/IrToOptCppEmitter.cpp
  src/IrToOptCppShards.cpp
  src/IrToOptCppFieldCopies.cpp
  src/IrToOptCppForeignChecks.cpp
  src/IrToOptCppPureExpressions.cpp
  src/IrToOptCppSsaFunction.cpp
  src/IrToOptCppSsaForeignCalls.cpp
  src/IrToOptCppCallbacks.cpp
  src/IrToOptCppSsaHostCalls.cpp
  src/IrToOptCppSsaOps.cpp
  src/IrToOptCppSsaValues.cpp
  src/IrToOptCppShaders.cpp
  src/IrToOptCppShaderMsl.cpp
  src/IrToOptCppShaderMslDirect.cpp
  src/IrToOptCppShaderMslDirectAnalysis.cpp
  src/IrToOptCppComputeMsl.cpp
  src/IrToOptCppComputeMetal.cpp
  src/IrToOptCppSimd.cpp
  src/IrToCppHostImports.cpp
)

add_library(primec_opt_cpp_lib ${PRIMESTRUCT_OPT_CPP_SOURCES})
target_include_directories(primec_opt_cpp_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_opt_cpp_lib PUBLIC primec_ir_lib)
# The optexe and optimized exe compiles keep a precompiled header of the runtime's standard headers here, built on
# first use (compiler/backends/opt_cpp/include/primec/backend/CppPrecompiledHeader.h); it is inside the build directory, never outside the checkout.
target_compile_definitions(primec_opt_cpp_lib PRIVATE
  "PRIMEC_OPTEXE_PCH_DIR=\"${CMAKE_BINARY_DIR}/optexe-pch\"")
primestructEnableWarnings(primec_opt_cpp_lib)

if(NOT PRIMESTRUCT_EMBED_ONLY)
# Precompiled header for primec's own generated-C++ ("--emit=exe") output.
# See compiler/backends/opt_cpp/src/GeneratedCppRuntimePreamble.h and ExternalTooling.cpp - this lets
# the clang++ invocation that compiles each generated program skip
# re-parsing/re-instantiating the same handful of standard-library headers
# every time (measured ~3.5x wall-clock reduction on the clang step for a
# trivial generated program; see TODO-4736 in docs/roadmap/todo.md).
find_program(PRIMESTRUCT_CLANGXX_FOR_PCH clang++)
if(PRIMESTRUCT_CLANGXX_FOR_PCH)
  set(PRIMESTRUCT_GENERATED_CPP_PCH "${CMAKE_BINARY_DIR}/generated_cpp_runtime_preamble.h.pch")
  # A precompiled header is only valid for the compiler that built it. The stamp holds that compiler's version
  # text and is rewritten only when the text changes, so a build after a toolchain change makes the header again.
  set(PRIMESTRUCT_GENERATED_CPP_PCH_STAMP "${CMAKE_BINARY_DIR}/generated_cpp_pch_compiler.stamp")
  add_custom_target(primec_generated_cpp_pch_stamp
    COMMAND "${CMAKE_COMMAND}" "-DCOMPILER=${PRIMESTRUCT_CLANGXX_FOR_PCH}"
            "-DSTAMP=${PRIMESTRUCT_GENERATED_CPP_PCH_STAMP}"
            -P "${CMAKE_SOURCE_DIR}/cmake/WriteCompilerStamp.cmake"
    BYPRODUCTS "${PRIMESTRUCT_GENERATED_CPP_PCH_STAMP}"
    COMMENT "Checking the compiler version of the generated-C++ precompiled header")
  add_custom_command(
    OUTPUT "${PRIMESTRUCT_GENERATED_CPP_PCH}"
    COMMAND "${PRIMESTRUCT_CLANGXX_FOR_PCH}" -std=c++${CMAKE_CXX_STANDARD}
            -x c++-header "${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/GeneratedCppRuntimePreamble.h"
            -o "${PRIMESTRUCT_GENERATED_CPP_PCH}"
    DEPENDS "${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/GeneratedCppRuntimePreamble.h"
            "${PRIMESTRUCT_GENERATED_CPP_PCH_STAMP}"
    COMMENT "Precompiling generated-C++ runtime preamble header")
  add_custom_target(primec_generated_cpp_pch DEPENDS "${PRIMESTRUCT_GENERATED_CPP_PCH}")
  add_dependencies(primec_generated_cpp_pch primec_generated_cpp_pch_stamp)
  target_compile_definitions(primec_opt_cpp_lib PRIVATE
    "PRIMEC_GENERATED_CPP_PCH_PATH=\"${PRIMESTRUCT_GENERATED_CPP_PCH}\"")
else()
  message(STATUS "clang++ not found - primec will compile generated C++ without a precompiled preamble header")
endif()
endif()

install(TARGETS primec_opt_cpp_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
