set(PRIMESTRUCT_CODEGEN_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/ExternalTooling.cpp
  ${CMAKE_SOURCE_DIR}/compiler/support/src/CppPrecompiledHeader.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/IrToOptCppEmitter.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/IrToOptCppExpressionStack.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/IrToOptCppFieldCopies.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/src/IrToCppHostImports.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/glsl/src/IrToGlslEmitter.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/glsl/src/IrToGlslEmitterFunctionEmitter.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterHelpers.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterMachO.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterElf.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterEmit.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterTestingEncodings.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterFunctionEmit.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeEmitterRegAlloc.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitter.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterControlFlow.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterShortCircuit.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterDivisionFault.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFileErrno.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFma.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFloatBig.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFloatFormat.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFloatHelpers.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFloatParse.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterIndirect.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterSync.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterFunctionBodies.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterMemory.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterHeap.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterByteHeap.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTextHeap.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTextMeta.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTextLarge.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTextArena.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTextOps.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTextHost.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterHeapRegions.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterIo.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterModule.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterParameterLocals.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterStringBytes.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterRuntimeContext.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterSections.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterTypes.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/wasm/src/WasmEmitterWasiHelpers.cpp
)

set(PRIMESTRUCT_BACKEND_REGISTRY_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/backends/registry/src/IrBackends.cpp
)

add_library(primec_backend_emitters_lib ${PRIMESTRUCT_CODEGEN_SOURCES})
# The optexe and optimized exe compiles keep a precompiled header of the runtime's standard headers here, built on
# first use (compiler/support/src/CppPrecompiledHeader.h); it is inside the build directory, never outside the checkout.
target_compile_definitions(primec_backend_emitters_lib PRIVATE
  "PRIMEC_OPTEXE_PCH_DIR=\"${CMAKE_BINARY_DIR}/optexe-pch\"")
target_include_directories(primec_backend_emitters_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_backend_emitters_lib PUBLIC primec_ir_core_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_backend_emitters_lib)

# The VM's native execution tier: the native emitter's in-process images run against the
# runtime's handlers (VmNativeJitHost).
add_library(primec_native_jit_lib ${CMAKE_SOURCE_DIR}/compiler/backends/native/src/NativeJit.cpp)
target_include_directories(primec_native_jit_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_native_jit_lib PUBLIC primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_native_jit_lib)

add_library(primec_codegen_lib INTERFACE)
target_include_directories(primec_codegen_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_codegen_lib INTERFACE primec_backend_emitters_lib)


add_library(primec_backend_registry_lib ${PRIMESTRUCT_BACKEND_REGISTRY_SOURCES})
target_include_directories(primec_backend_registry_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_backend_registry_lib PRIVATE primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_backend_registry_lib)

add_library(primec_backend_lib INTERFACE)
target_include_directories(primec_backend_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_backend_lib INTERFACE primec_backend_registry_lib primec_ir_lib)

add_library(primec_lib INTERFACE)
target_include_directories(primec_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_lib INTERFACE primec_backend_lib primec_frontend_lib primec_support_lib)


if(NOT PRIMESTRUCT_EMBED_ONLY)
# Precompiled header for primec's own generated-C++ ("--emit=exe") output.
# See compiler/backends/opt_cpp/src/GeneratedCppRuntimePreamble.h and ExternalTooling.cpp - this lets
# the clang++ invocation that compiles each generated program skip
# re-parsing/re-instantiating the same handful of standard-library headers
# every time (measured ~3.5x wall-clock reduction on the clang step for a
# trivial generated program; see TODO-4736 in docs/todo.md).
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
  target_compile_definitions(primec_backend_emitters_lib PRIVATE
    "PRIMEC_GENERATED_CPP_PCH_PATH=\"${PRIMESTRUCT_GENERATED_CPP_PCH}\"")
else()
  message(STATUS "clang++ not found - primec will compile generated C++ without a precompiled preamble header")
endif()
endif()
