primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_WASM_SOURCES
  src/WasmEmitter.cpp
  src/WasmEmitterDivisionFault.cpp
  src/WasmEmitterFileErrno.cpp
  src/WasmEmitterFma.cpp
  src/WasmEmitterFloatBig.cpp
  src/WasmEmitterFloatFormat.cpp
  src/WasmEmitterFloatHelpers.cpp
  src/WasmEmitterFloatParse.cpp
  src/WasmEmitterIndirect.cpp
  src/WasmEmitterSync.cpp
  src/WasmEmitterFunctionBodies.cpp
  src/WasmEmitterMemory.cpp
  src/WasmEmitterHeap.cpp
  src/WasmEmitterByteHeap.cpp
  src/WasmEmitterTextHeap.cpp
  src/WasmEmitterTextMeta.cpp
  src/WasmEmitterTextLarge.cpp
  src/WasmEmitterTextArena.cpp
  src/WasmEmitterTextOps.cpp
  src/WasmEmitterTextHost.cpp
  src/WasmEmitterHeapRegions.cpp
  src/WasmEmitterIo.cpp
  src/WasmEmitterModule.cpp
  src/WasmEmitterParameterLocals.cpp
  src/WasmEmitterStringBytes.cpp
  src/WasmEmitterStructured.cpp
  src/WasmEmitterStructuredBody.cpp
  src/WasmEmitterStructuredOps.cpp
  src/WasmEmitterStructuredPlan.cpp
  src/WasmEmitterStructuredSimd.cpp
  src/WasmEmitterSsaTypes.cpp
  src/WasmEmitterRuntimeContext.cpp
  src/WasmEmitterSections.cpp
  src/WasmEmitterSimd.cpp
  src/WasmEmitterSimdOps.cpp
  src/WasmEmitterTypes.cpp
  src/WasmEmitterWasiHelpers.cpp
)

add_library(primec_wasm_lib ${PRIMESTRUCT_WASM_SOURCES})
target_include_directories(primec_wasm_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_wasm_lib PUBLIC primec_ir_core_lib primec_frontend_lib)
primestructEnableWarnings(primec_wasm_lib)

install(TARGETS primec_wasm_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
