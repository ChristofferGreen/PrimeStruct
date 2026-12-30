cmake_minimum_required(VERSION 3.20)
project(PrimeStruct LANGUAGES CXX)

# A single-configuration build directory configured without -DCMAKE_BUILD_TYPE would build unoptimized (primec 59 MB
# against 25 MB, a gate three times slower, and the semantic memory budgets fail), so the default is Release. The presets,
# scripts/compile.sh and an explicit -DCMAKE_BUILD_TYPE=... still win; multi-config generators (Xcode) choose per build.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type (default Release when none is given)" FORCE)
  message(STATUS "CMAKE_BUILD_TYPE was not set: using Release")
endif()

option(PRIMESTRUCT_BUILD_TESTS "Build PrimeStruct tests" ON)
# Embedding-only builds (iOS, or any host that just links the libraries): skip the
# CLI tools and tests, and exclude process spawning (posix_spawn/waitpid), which
# iOS does not allow. Both default ON when cross-compiling for iOS.
if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_primestruct_embed_default ON)
else()
  set(_primestruct_embed_default OFF)
endif()
option(PRIMESTRUCT_EMBED_ONLY
       "Build only the embedding libraries (no primec/primevm, no tests)"
       ${_primestruct_embed_default})
option(PRIMESTRUCT_EMBED_NO_PROCESS
       "Compile out process spawning; archive imports then report that it is unavailable"
       ${_primestruct_embed_default})
if(PRIMESTRUCT_EMBED_ONLY)
  set(PRIMESTRUCT_BUILD_TESTS OFF)
endif()
option(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE
       "Enable ThreadSanitizer instrumentation and semantics smoke target"
       OFF)
option(PRIMESTRUCT_SEMANTICS_PCH
       "Precompile SemanticsValidator.h for the semantics translation units that include it (faster rebuilds)"
       ON)
# TODO-5237: fast general-purpose allocator for the primec/primevm CLI
# binaries only (see docs/architecture/TestRuntimeOptimization.md's TODO-5237 entry and
# docs/architecture/CompilerArenaAllocator.md's "TODO-5237" section for the full
# evaluation/measurement writeup). Defaults ON but is auto-detected, not
# required: find_package(mimalloc CONFIG QUIET) below degrades to a no-op
# (system allocator, unchanged behavior) with only a STATUS message on an
# environment that doesn't have mimalloc's CMake config package installed,
# so this default is safe even on machines that never installed
# libmimalloc-dev. Deliberately does not touch the test binaries (it still
# honors real free()), so linking it into the test binaries too is a plausible,
# lower-risk future follow-up, just not one this leaf verified.
option(PRIMESTRUCT_USE_MIMALLOC
       "Link primec/primevm against mimalloc (via find_package(mimalloc)) if available"
       ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE)
  if(APPLE AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR
            "PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE requires clang++ on macOS because GCC does not provide a usable libtsan runtime")
  endif()
  if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    message(FATAL_ERROR
            "PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE requires Clang or GCC")
  endif()
  include(CheckCXXSourceCompiles)
  set(_primestruct_saved_required_flags "${CMAKE_REQUIRED_FLAGS}")
  set(_primestruct_saved_required_link_options "${CMAKE_REQUIRED_LINK_OPTIONS}")
  string(APPEND CMAKE_REQUIRED_FLAGS " -fsanitize=thread")
  list(APPEND CMAKE_REQUIRED_LINK_OPTIONS "-fsanitize=thread")
  check_cxx_source_compiles(
    "int main() { return 0; }"
    PRIMESTRUCT_TSAN_LINK_PROBE_PASSED
  )
  set(CMAKE_REQUIRED_FLAGS "${_primestruct_saved_required_flags}")
  set(CMAKE_REQUIRED_LINK_OPTIONS "${_primestruct_saved_required_link_options}")
  if(NOT PRIMESTRUCT_TSAN_LINK_PROBE_PASSED)
    message(FATAL_ERROR
            "PRIMESTRUCT_ENABLE_TSAN_SEMANTICS_SMOKE requested but the toolchain cannot link a ThreadSanitizer binary")
  endif()
  add_compile_options(-fsanitize=thread -fno-omit-frame-pointer)
  add_link_options(-fsanitize=thread)
endif()

# TODO-5237: resolve mimalloc once, up front, so both primec's and
# primevm's add_executable blocks below can conditionally link it. Uses
# mimalloc's own upstream CMake config package (find_package CONFIG, not
# FetchContent/vendoring) - see docs/architecture/CompilerArenaAllocator.md's TODO-5237
# section for why: this environment has no general internet access for
# FetchContent, but ships (or can apt-install) libmimalloc-dev, which
# provides a proper CMake config package exporting an imported `mimalloc`
# target. QUIET so an environment without the package configures cleanly
# with no error - PRIMESTRUCT_USE_MIMALLOC only requests linking it when
# available, it does not require it.
set(PRIMESTRUCT_MIMALLOC_LINKED FALSE)
if(PRIMESTRUCT_USE_MIMALLOC)
  find_package(mimalloc CONFIG QUIET)
  if(mimalloc_FOUND)
    set(PRIMESTRUCT_MIMALLOC_LINKED TRUE)
    message(STATUS "PrimeStruct: PRIMESTRUCT_USE_MIMALLOC=ON and mimalloc found - linking primec/primevm against mimalloc")
  else()
    message(STATUS "PrimeStruct: PRIMESTRUCT_USE_MIMALLOC=ON but mimalloc was not found via find_package(mimalloc CONFIG) - primec/primevm will use the system allocator (install libmimalloc-dev, or a mimalloc build exporting a CMake config package, to enable this)")
  endif()
endif()

function(primestructEnableWarnings targetName)
  if(MSVC)
    target_compile_options(${targetName} PRIVATE
      /W4
      $<$<OR:$<CONFIG:Debug>,$<CONFIG:Release>>:/WX>
    )
  else()
    target_compile_options(${targetName} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      $<$<OR:$<CONFIG:Debug>,$<CONFIG:Release>>:-Werror>
    )
  endif()
endfunction()


set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")

# macOS AppKit backend and the `primestruct_app` runners (TODO-5531). Off by
# default elsewhere, so non-Apple hosts never see Objective-C++.
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
  set(_primestruct_native_ui_default ON)
else()
  set(_primestruct_native_ui_default OFF)
endif()
option(PRIMESTRUCT_BUILD_NATIVE_UI "Build the platform native UI backend and runner" ${_primestruct_native_ui_default})
if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  if(NOT CMAKE_OBJCXX_COMPILER AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    set(CMAKE_OBJCXX_COMPILER "${CMAKE_CXX_COMPILER}")
  endif()
  enable_language(OBJCXX)
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

include(cmake/PrimeStructComponents.cmake)
add_subdirectory(compiler/support)
add_subdirectory(compiler/syntax)
add_subdirectory(compiler/sema)
add_subdirectory(compiler/ir)
add_subdirectory(runtime/vm)
add_subdirectory(compiler/backends/opt_cpp)
add_subdirectory(compiler/backends/glsl)
add_subdirectory(compiler/backends/native)
add_subdirectory(compiler/backends/wasm)
add_subdirectory(compiler/backends/registry)
add_subdirectory(compiler/driver)
add_subdirectory(runtime/embed)
add_subdirectory(runtime/ui)
add_subdirectory(runtime/gfx)
include(cmake/GenerateRuntimeManifest.cmake)
if(NOT PRIMESTRUCT_EMBED_ONLY)
  add_subdirectory(compiler/bin)
  add_subdirectory(tools/bindgen)
  add_subdirectory(tools/lsp)
endif()

# Install rules + CMake package so a host project can
#   find_package(PrimeStruct REQUIRED)
#   target_link_libraries(host PRIVATE PrimeStruct::embed)         # compile + run
#   target_link_libraries(host PRIVATE PrimeStruct::embed_runtime) # bytecode only
install(DIRECTORY runtime/embed/include/primec/embed DESTINATION include/primec FILES_MATCHING PATTERN "*.h")
install(DIRECTORY stdlib/ DESTINATION share/primestruct/stdlib)
install(EXPORT PrimeStructTargets
        NAMESPACE PrimeStruct::
        FILE PrimeStructTargets.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PrimeStruct)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/PrimeStructConfig.cmake" [=[
include("${CMAKE_CURRENT_LIST_DIR}/PrimeStructTargets.cmake")
if(NOT TARGET PrimeStruct::embed)
  add_library(PrimeStruct::embed INTERFACE IMPORTED)
  set_target_properties(PrimeStruct::embed PROPERTIES INTERFACE_LINK_LIBRARIES PrimeStruct::primec_embed_lib)
endif()
if(NOT TARGET PrimeStruct::embed_runtime)
  add_library(PrimeStruct::embed_runtime INTERFACE IMPORTED)
  set_target_properties(PrimeStruct::embed_runtime PROPERTIES INTERFACE_LINK_LIBRARIES PrimeStruct::primec_embed_runtime_lib)
endif()
]=])
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/PrimeStructConfig.cmake"
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/PrimeStruct)


if(PRIMESTRUCT_BUILD_TESTS)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  enable_testing()
  add_subdirectory(tests)
endif()
