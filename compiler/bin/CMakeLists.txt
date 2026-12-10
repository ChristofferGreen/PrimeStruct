# The function steps of `primec build` (${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildFunctionStepEmbed.cpp, TODO-5919) compile and run a PrimeStruct
# file in the process with the embedding library, which sits above the IR library that holds the build runner.
add_library(primec_build_function_steps_lib ${CMAKE_SOURCE_DIR}/compiler/driver/src/BuildFunctionStepEmbed.cpp)
target_include_directories(primec_build_function_steps_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_build_function_steps_lib PUBLIC primec_embed_lib primec_ir_lib)
primestructEnableWarnings(primec_build_function_steps_lib)

add_executable(primec src/main.cpp)
target_link_libraries(primec PRIVATE primec_backend_registry_lib primec_ir_lib primec_runtime_lib primec_build_function_steps_lib)
if(PRIMESTRUCT_MIMALLOC_LINKED)
  target_link_libraries(primec PRIVATE mimalloc)
endif()
primestructEnableWarnings(primec)
# The compiler build id of a library is the linker's identifier (compiler/support/src/ExecutableBuildId.cpp). Apple's linker
# writes LC_UUID by default; GNU ld and lld need --build-id. Without one the id falls back to the hash of the file.
if(NOT APPLE AND NOT WIN32)
  target_link_options(primec PRIVATE -Wl,--build-id)
endif()

# Standalone generator for TODO-5224's per-module stdlib symbol manifests -
# see docs/LibrarySymbolManifestLazyImports.md. Only needs the frontend
# (Lexer/Parser/Ast/AstPrinter), not the full compile pipeline.
add_executable(generate_stdlib_manifest ${CMAKE_SOURCE_DIR}/tools/generate_stdlib_manifest.cpp)
target_link_libraries(generate_stdlib_manifest PRIVATE primec_frontend_lib)
primestructEnableWarnings(generate_stdlib_manifest)


if(TARGET primec_generated_cpp_pch)
  add_dependencies(primec primec_generated_cpp_pch)
endif()

add_executable(primevm ${CMAKE_SOURCE_DIR}/runtime/vm/src/primevm_main.cpp)
target_link_libraries(primevm PRIVATE primec_ir_lib primec_runtime_lib primec_native_jit_lib)
if(PRIMESTRUCT_MIMALLOC_LINKED)
  target_link_libraries(primevm PRIVATE mimalloc)
endif()
primestructEnableWarnings(primevm)
