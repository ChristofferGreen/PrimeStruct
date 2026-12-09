set(PRIMESTRUCT_SUPPORT_SOURCES
  BuiltinArrayAccessNameClassifier.cpp
  CallNames.cpp
  CollectionSpellingClassifier.cpp
  CompileArena.cpp
  CompileContext.cpp
  StdlibModuleDemand.cpp
  CompilerSourceId.cpp
  DiagnosticNames.cpp
  Diagnostics.cpp
  EmitKind.cpp
  InternalError.cpp
  MathNames.cpp
  OptionsDumpFlags.cpp
  OptionsParser.cpp
  OptionsVmFlags.cpp
  ProcessCpuTime.cpp
  ProcessRunner.cpp
  Sha256.cpp
  ExecutableBuildId.cpp
  BenchmarkSink.cpp
  ReceiverElementFamilyClassifier.cpp
  SourceLocationMapper.cpp
  StdlibSurfaceRegistry.cpp
  StdlibSurfaceScan.cpp
  ${CMAKE_SOURCE_DIR}/src/frontend/SymbolInterner.cpp
  ${CMAKE_SOURCE_DIR}/src/frontend/TypeTable.cpp
  Json.cpp
  TempPaths.cpp
  TransformRules.cpp
  TransformRegistry.cpp
  TypeText.cpp
  ${CMAKE_SOURCE_DIR}/src/runtime/VmKernelBoundary.cpp
)

# The compiler build id of a library archive is a hash of the compiler's own sources (the front end, IR, lowering,
# runtime and support code, not the executables, the UI or the embed API), so `primec`, an embed host and a test binary
# built from one tree agree on which archives they can load. ${CMAKE_SOURCE_DIR}/tools/compiler_source_id.cpp hashes the files listed here
# and writes the literal that CompilerSourceId.cpp compiles in; a changed source regenerates it.
file(GLOB_RECURSE PRIMESTRUCT_SOURCE_ID_FILES CONFIGURE_DEPENDS
  RELATIVE "${CMAKE_SOURCE_DIR}"
  "${CMAKE_SOURCE_DIR}/src/*"
  "${CMAKE_SOURCE_DIR}/include/primec/*")
list(FILTER PRIMESTRUCT_SOURCE_ID_FILES EXCLUDE REGEX
  "^(src/(bin|embed|ui)/|include/primec/(embed|ui|testing)/)|\\.DS_Store$|^src/loc\\.sh$")
list(SORT PRIMESTRUCT_SOURCE_ID_FILES)
set(PRIMESTRUCT_SOURCE_ID_DEPENDS ${PRIMESTRUCT_SOURCE_ID_FILES})
list(TRANSFORM PRIMESTRUCT_SOURCE_ID_DEPENDS PREPEND "${CMAKE_SOURCE_DIR}/")
string(REPLACE ";" "\n" PRIMESTRUCT_SOURCE_ID_LIST_TEXT "${PRIMESTRUCT_SOURCE_ID_FILES}")
set(PRIMESTRUCT_SOURCE_ID_LIST "${CMAKE_BINARY_DIR}/compiler_source_files.txt")
set(PRIMESTRUCT_SOURCE_ID_INC "${CMAKE_BINARY_DIR}/generated/CompilerSourceId.inc")
file(CONFIGURE OUTPUT "${PRIMESTRUCT_SOURCE_ID_LIST}" CONTENT "${PRIMESTRUCT_SOURCE_ID_LIST_TEXT}\n" @ONLY)
add_executable(compiler_source_id ${CMAKE_SOURCE_DIR}/tools/compiler_source_id.cpp Sha256.cpp)
target_include_directories(compiler_source_id PRIVATE ${CMAKE_SOURCE_DIR}/include)
primestructEnableWarnings(compiler_source_id)
add_custom_command(
  OUTPUT "${PRIMESTRUCT_SOURCE_ID_INC}"
  COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/generated"
  COMMAND compiler_source_id "${CMAKE_SOURCE_DIR}" "${PRIMESTRUCT_SOURCE_ID_LIST}"
          "${PRIMESTRUCT_SOURCE_ID_INC}"
  DEPENDS compiler_source_id "${PRIMESTRUCT_SOURCE_ID_LIST}" ${PRIMESTRUCT_SOURCE_ID_DEPENDS}
  COMMENT "Hashing the compiler sources")
add_custom_target(primec_compiler_source_id DEPENDS "${PRIMESTRUCT_SOURCE_ID_INC}")
set_source_files_properties(CompilerSourceId.cpp PROPERTIES
  OBJECT_DEPENDS "${PRIMESTRUCT_SOURCE_ID_INC}")

add_library(primec_support_lib ${PRIMESTRUCT_SUPPORT_SOURCES})
target_include_directories(primec_support_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_include_directories(primec_support_lib PRIVATE "${CMAKE_BINARY_DIR}/generated")
add_dependencies(primec_support_lib primec_compiler_source_id)
if(PRIMESTRUCT_EMBED_NO_PROCESS)
  target_compile_definitions(primec_support_lib PUBLIC PRIMESTRUCT_NO_PROCESS=1)
endif()
primestructEnableWarnings(primec_support_lib)


install(TARGETS primec_support_lib
        EXPORT PrimeStructTargets
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
