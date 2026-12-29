primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_NATIVE_SOURCES
  src/NativeEmitterHelpers.cpp
  src/NativeEmitterMachO.cpp
  src/NativeEmitterElf.cpp
  src/NativeEmitterEmit.cpp
  src/NativeEmitterTestingEncodings.cpp
  src/NativeEmitterFunctionEmit.cpp
  src/NativeEmitterArm64CallHost.cpp
  src/NativeEmitterArm64Simd.cpp
  src/NativeEmitterArm64SimdReg.cpp
  src/NativeEmitterArm64SimdTemplate.cpp
  src/NativeEmitterRegAlloc.cpp
  src/NativeEmitterRegAllocColor.cpp
  src/NativeEmitterRegAllocSsa.cpp
)

add_library(primec_native_lib ${PRIMESTRUCT_NATIVE_SOURCES})
target_include_directories(primec_native_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_native_lib PUBLIC primec_ir_core_lib)
primestructEnableWarnings(primec_native_lib)

# The VM's native execution tier: the native emitter's in-process images run against the
# runtime's handlers (VmNativeJitHost).
add_library(primec_native_jit_lib src/NativeJit.cpp)
target_include_directories(primec_native_jit_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_native_jit_lib PUBLIC primec_native_lib primec_runtime_lib)
primestructEnableWarnings(primec_native_jit_lib)

install(TARGETS primec_native_lib primec_native_jit_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
