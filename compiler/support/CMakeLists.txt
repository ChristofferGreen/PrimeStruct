set(PRIMESTRUCT_SUPPORT_SOURCES
  src/BuiltinArrayAccessNameClassifier.cpp
  src/CallNames.cpp
  src/CollectionSpellingClassifier.cpp
  src/CompileArena.cpp
  src/CompileContext.cpp
  src/StdlibModuleDemand.cpp
  src/CompilerSourceId.cpp
  src/DiagnosticNames.cpp
  src/Diagnostics.cpp
  src/EmitKind.cpp
  src/InternalError.cpp
  src/MathNames.cpp
  src/OptionsDumpFlags.cpp
  src/OptionsParser.cpp
  src/OptionsVmFlags.cpp
  src/ProcessCpuTime.cpp
  src/ProcessRunner.cpp
  src/Sha256.cpp
  src/ExecutableBuildId.cpp
  src/BenchmarkSink.cpp
  src/ReceiverElementFamilyClassifier.cpp
  src/SourceLocationMapper.cpp
  src/StdlibSurfaceRegistry.cpp
  src/StdlibSurfaceScan.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/frontend/SymbolInterner.cpp
  ${CMAKE_SOURCE_DIR}/compiler/syntax/src/frontend/TypeTable.cpp
  src/Json.cpp
  src/TempPaths.cpp
  src/TransformRules.cpp
  src/TransformRegistry.cpp
  src/TypeText.cpp
  ${CMAKE_SOURCE_DIR}/runtime/vm/src/VmKernelBoundary.cpp
)

# The compiler build id of a library archive is a hash of the compiler's own sources (the front end, IR, lowering,
# runtime and support code, not the executables, the UI or the embed API), so `primec`, an embed host and a test binary
# built from one tree agree on which archives they can load. ${CMAKE_SOURCE_DIR}/tools/compiler_source_id.cpp hashes the files listed here
# and writes the literal that CompilerSourceId.cpp compiles in; a changed source regenerates it.
file(GLOB_RECURSE PRIMESTRUCT_SOURCE_ID_FILES CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/compiler/*"
  "${CMAKE_SOURCE_DIR}/runtime/*")
list(FILTER PRIMESTRUCT_SOURCE_ID_FILES EXCLUDE REGEX
  "^(compiler/bin/|runtime/(embed|ui)/)|^runtime/vm/src/primevm_main\\.cpp$|\\.DS_Store$")
list(SORT PRIMESTRUCT_SOURCE_ID_FILES)
set(PRIMESTRUCT_SOURCE_ID_DEPENDS ${PRIMESTRUCT_SOURCE_ID_FILES})
list(TRANSFORM PRIMESTRUCT_SOURCE_ID_DEPENDS PREPEND "${CMAKE_SOURCE_DIR}/")
string(REPLACE ";" "\n" PRIMESTRUCT_SOURCE_ID_LIST_TEXT "${PRIMESTRUCT_SOURCE_ID_FILES}")
set(PRIMESTRUCT_SOURCE_ID_LIST "${CMAKE_BINARY_DIR}/compiler_source_files.txt")
set(PRIMESTRUCT_SOURCE_ID_INC "${CMAKE_BINARY_DIR}/generated/CompilerSourceId.inc")
file(CONFIGURE OUTPUT "${PRIMESTRUCT_SOURCE_ID_LIST}" CONTENT "${PRIMESTRUCT_SOURCE_ID_LIST_TEXT}\n" @ONLY)
add_executable(compiler_source_id ${CMAKE_SOURCE_DIR}/tools/compiler_source_id.cpp src/Sha256.cpp)
target_include_directories(compiler_source_id PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
primestructEnableWarnings(compiler_source_id)
add_custom_command(
  OUTPUT "${PRIMESTRUCT_SOURCE_ID_INC}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/generated"
  COMMAND compiler_source_id "${CMAKE_SOURCE_DIR}" "${PRIMESTRUCT_SOURCE_ID_LIST}"
          "${PRIMESTRUCT_SOURCE_ID_INC}"
  DEPENDS compiler_source_id "${PRIMESTRUCT_SOURCE_ID_LIST}" ${PRIMESTRUCT_SOURCE_ID_DEPENDS}
  COMMENT "Hashing the compiler sources")
add_custom_target(primec_compiler_source_id DEPENDS "${PRIMESTRUCT_SOURCE_ID_INC}")
set_source_files_properties(src/CompilerSourceId.cpp PROPERTIES
  OBJECT_DEPENDS "${PRIMESTRUCT_SOURCE_ID_INC}")

add_library(primec_support_lib ${PRIMESTRUCT_SUPPORT_SOURCES})
target_include_directories(primec_support_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_include_directories(primec_support_lib PRIVATE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(primec_support_lib primec_compiler_source_id)
if(PRIMESTRUCT_EMBED_NO_PROCESS)
  target_compile_definitions(primec_support_lib PUBLIC PRIMESTRUCT_NO_PROCESS=1)
endif()
primestructEnableWarnings(primec_support_lib)


install(TARGETS primec_support_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
