set(PRIMESTRUCT_CODEGEN_SOURCES
  ${CMAKE_SOURCE_DIR}/src/support/ExternalTooling.cpp
  ${CMAKE_SOURCE_DIR}/src/support/CppPrecompiledHeader.cpp
  ${CMAKE_SOURCE_DIR}/src/backend/IrToOptCppEmitter.cpp
  ${CMAKE_SOURCE_DIR}/src/backend/IrToOptCppExpressionStack.cpp
  ${CMAKE_SOURCE_DIR}/src/backend/IrToOptCppFieldCopies.cpp
  ${CMAKE_SOURCE_DIR}/src/backend/IrToCppHostImports.cpp
  ${CMAKE_SOURCE_DIR}/src/backend/IrToGlslEmitter.cpp
  ${CMAKE_SOURCE_DIR}/src/backend/IrToGlslEmitterFunctionEmitter.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterHelpers.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterMachO.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterElf.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterEmit.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterTestingEncodings.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterFunctionEmit.cpp
  ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeEmitterRegAlloc.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitter.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterControlFlow.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterShortCircuit.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterDivisionFault.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFileErrno.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFma.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFloatBig.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFloatFormat.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFloatHelpers.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFloatParse.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterIndirect.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterSync.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterFunctionBodies.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterMemory.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterHeap.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterByteHeap.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTextHeap.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTextMeta.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTextLarge.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTextArena.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTextOps.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTextHost.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterHeapRegions.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterIo.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterModule.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterParameterLocals.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterStringBytes.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterRuntimeContext.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterSections.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterTypes.cpp
  ${CMAKE_SOURCE_DIR}/src/wasm_emitter/WasmEmitterWasiHelpers.cpp
)

set(PRIMESTRUCT_BACKEND_REGISTRY_SOURCES
  ${CMAKE_SOURCE_DIR}/src/ir/IrBackends.cpp
)

add_library(primec_backend_emitters_lib ${PRIMESTRUCT_CODEGEN_SOURCES})
# The optexe and optimized exe compiles keep a precompiled header of the runtime's standard headers here, built on
# first use (src/support/CppPrecompiledHeader.h); it is inside the build directory, never outside the checkout.
target_compile_definitions(primec_backend_emitters_lib PRIVATE
  "PRIMEC_OPTEXE_PCH_DIR=\"${CMAKE_BINARY_DIR}/optexe-pch\"")
target_include_directories(primec_backend_emitters_lib PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(primec_backend_emitters_lib PUBLIC primec_ir_core_lib primec_frontend_lib primec_support_lib)
primestructEnableWarnings(primec_backend_emitters_lib)

# The VM's native execution tier: the native emitter's in-process images run against the
# runtime's handlers (VmNativeJitHost).
add_library(primec_native_jit_lib ${CMAKE_SOURCE_DIR}/src/native_emitter/NativeJit.cpp)
target_include_directories(primec_native_jit_lib PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(primec_native_jit_lib PUBLIC primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_native_jit_lib)

add_library(primec_codegen_lib INTERFACE)
target_include_directories(primec_codegen_lib INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(primec_codegen_lib INTERFACE primec_backend_emitters_lib)


add_library(primec_backend_registry_lib ${PRIMESTRUCT_BACKEND_REGISTRY_SOURCES})
target_include_directories(primec_backend_registry_lib PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(primec_backend_registry_lib PRIVATE primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_backend_registry_lib)

add_library(primec_backend_lib INTERFACE)
target_include_directories(primec_backend_lib INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(primec_backend_lib INTERFACE primec_backend_registry_lib primec_ir_lib)

add_library(primec_lib INTERFACE)
target_include_directories(primec_lib INTERFACE ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(primec_lib INTERFACE primec_backend_lib primec_frontend_lib primec_support_lib)


if(NOT PRIMESTRUCT_EMBED_ONLY)
# Precompiled header for primec's own generated-C++ ("--emit=exe") output.
# See src/backend/GeneratedCppRuntimePreamble.h and ExternalTooling.cpp - this lets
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
            -x c++-header "${CMAKE_SOURCE_DIR}/src/backend/GeneratedCppRuntimePreamble.h"
            -o "${PRIMESTRUCT_GENERATED_CPP_PCH}"
    DEPENDS "${CMAKE_SOURCE_DIR}/src/backend/GeneratedCppRuntimePreamble.h"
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
