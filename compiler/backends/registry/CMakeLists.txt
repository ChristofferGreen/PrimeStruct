primestructUseComponentIncludeDirs()

set(PRIMESTRUCT_BACKEND_REGISTRY_SOURCES
  ${CMAKE_SOURCE_DIR}/compiler/backends/registry/src/IrBackendProfiles.cpp
  ${CMAKE_SOURCE_DIR}/compiler/backends/registry/src/IrBackends.cpp
)

# The four emitters as one library, for targets that want every backend without naming them.
add_library(primec_backend_emitters_lib INTERFACE)
target_include_directories(primec_backend_emitters_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_backend_emitters_lib INTERFACE
  primec_opt_cpp_lib primec_glsl_lib primec_native_lib primec_wasm_lib)

add_library(primec_codegen_lib INTERFACE)
target_include_directories(primec_codegen_lib INTERFACE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_codegen_lib INTERFACE primec_backend_emitters_lib)

add_library(primec_backend_registry_lib ${PRIMESTRUCT_BACKEND_REGISTRY_SOURCES})
target_include_directories(primec_backend_registry_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_backend_registry_lib PUBLIC primec_ir_lib)
target_link_libraries(primec_backend_registry_lib PRIVATE primec_backend_emitters_lib primec_runtime_lib)
primestructEnableWarnings(primec_backend_registry_lib)

install(TARGETS primec_backend_registry_lib primec_backend_emitters_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
