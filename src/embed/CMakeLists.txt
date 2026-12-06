# Embedding (TODO-5337/5342). The runtime-only library runs precompiled
# bytecode and links only the VM plus IR (de)serialization/validation - no
# parser, semantics, or lowerer - which is the iOS-friendly path.
add_library(primec_embed_runtime_lib Script.cpp)
target_include_directories(primec_embed_runtime_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_embed_runtime_lib PUBLIC primec_runtime_lib primec_ir_core_lib)
primestructEnableWarnings(primec_embed_runtime_lib)

# Full embedding facade: also compiles source text/files.
add_library(primec_embed_lib ScriptEngine.cpp)
target_include_directories(primec_embed_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_embed_lib PUBLIC primec_embed_runtime_lib primec_ir_lib)
# Where ScriptEngine looks for the stdlib when the caller does not say: the
# installed copy first, then the source tree this library was built from.
target_compile_definitions(primec_embed_lib PRIVATE
  PRIMESTRUCT_EMBED_INSTALLED_STDLIB_DIR="${CMAKE_INSTALL_PREFIX}/share/primestruct/stdlib"
  PRIMESTRUCT_EMBED_SOURCE_STDLIB_DIR="${CMAKE_SOURCE_DIR}/stdlib")
primestructEnableWarnings(primec_embed_lib)


install(TARGETS primec_embed_runtime_lib primec_embed_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
