# primestructWatchedCommand(<out var> <timeout> <command...>) sets <out var> to the command behind the test watchdog
# (docs/guides/TestWatchdog.md, scripts/dev/test_watchdog.py): the entry is killed, with the last beat in the message, when it
# makes no progress for PRIMESTRUCT_TEST_SILENCE_SECONDS, and at a hard cap a few seconds under the entry's CTest
# TIMEOUT, which stays as it was. PRIMESTRUCT_TEST_WATCHDOG=OFF registers the plain command (for a debugger).
option(PRIMESTRUCT_TEST_WATCHDOG "Run wrapped CTest entries behind scripts/dev/test_watchdog.py" ON)
set(PRIMESTRUCT_TEST_SILENCE_SECONDS 180 CACHE STRING "Seconds without a beat or output before the watchdog kills a test")
# primestructDoctestTimeout(<out var> <timeout>) is the CTest TIMEOUT of a doctest entry. A doctest binary beats at
# every case and the compile-run helpers beat at every command, so behind the watchdog a hang is caught by the silence
# limit and the hard cap is only the backstop for a test that beats forever. A cap of 25 to 55 s (the 30 and 60 s
# entries) governed instead: a gate at load 100 stretched a shard that takes 0.1 to 1.3 s alone past it while it was
# still beating. So a watched doctest entry never has less than PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS.
set(PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS 300 CACHE STRING "Smallest CTest TIMEOUT of a watched doctest entry")
function(primestructDoctestTimeout outVar timeout)
  if(PRIMESTRUCT_TEST_WATCHDOG AND timeout LESS PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS)
    set(${outVar} ${PRIMESTRUCT_TEST_DOCTEST_HARD_CAP_SECONDS} PARENT_SCOPE)
  else()
    set(${outVar} ${timeout} PARENT_SCOPE)
  endif()
endfunction()

function(primestructWatchedCommand outVar timeout)
  if(NOT PRIMESTRUCT_TEST_WATCHDOG)
    set(${outVar} ${ARGN} PARENT_SCOPE)
    return()
  endif()
  if(timeout GREATER 10)
    math(EXPR hardCap "${timeout} - 5")
  else()
    set(hardCap ${timeout})
  endif()
  if(PRIMESTRUCT_TEST_SILENCE_SECONDS LESS hardCap)
    set(silence ${PRIMESTRUCT_TEST_SILENCE_SECONDS})
  else()
    set(silence ${hardCap})
  endif()
  set(${outVar} "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/dev/test_watchdog.py"
      "--silence" "${silence}" "--hard-cap" "${hardCap}" "--" ${ARGN} PARENT_SCOPE)
endfunction()

# primestructAddDoctestShards(<name> <target> <total> <per-shard> <timeout> <doctest filter args...>) registers
# the cases a doctest filter selects as CTest entries <name>_<first>_<last> of at most <per-shard> cases each
# (--order-by=file, --first/--last), labelled parallel-safe. A suite too slow for one entry under a loaded gate is
# split this way (AGENTS.md, No flaky tests) rather than given more time. <total> must be the filter's case count:
# ctest PrimeStruct_test_registration fails when the shards do not tile it.
function(primestructAddDoctestShards name target total perShard timeout)
  primestructDoctestTimeout(timeout ${timeout})
  math(EXPR lastIndex "(${total} + ${perShard} - 1) / ${perShard} - 1")
  foreach(index RANGE ${lastIndex})
    math(EXPR first "${index} * ${perShard} + 1")
    math(EXPR last "${first} + ${perShard} - 1")
    if(last GREATER total)
      set(last ${total})
    endif()
    primestructWatchedCommand(shardCommand ${timeout}
                              $<TARGET_FILE:${target}> ${ARGN} "--order-by=file" "--first=${first}" "--last=${last}")
    add_test(NAME ${name}_${first}_${last} COMMAND ${shardCommand})
    set_tests_properties(${name}_${first}_${last} PROPERTIES TIMEOUT ${timeout} LABELS "parallel-safe")
  endforeach()
endfunction()


function(primeStructSelectDoctestTarget outVar suite)
  if (suite MATCHES "^primestruct\\.compile\\.run\\.")
    set(selectedTarget PrimeStruct_compile_run_tests)
  elseif(suite IN_LIST PrimeStructBackendRuntimeTestSuites)
    set(selectedTarget PrimeStruct_backend_runtime_tests)
  else()
    set(selectedTarget PrimeStruct_backend_ir_tests)
  endif()
  set(${outVar} "${selectedTarget}" PARENT_SCOPE)
endfunction()

function(addPrimeStructDoctestSuite suite)
  set(options)
  set(oneValueArgs TARGET TIMEOUT LABEL SHARD_NAME FIRST LAST SOURCE_FILE TEST_CASE TEST_CASE_EXCLUDE)
  cmake_parse_arguments(PrimeStructSuite "${options}" "${oneValueArgs}" "" ${ARGN})
  if (NOT PrimeStructSuite_TARGET)
    primeStructSelectDoctestTarget(PrimeStructSuite_TARGET "${suite}")
  endif()
  if (NOT PrimeStructSuite_TIMEOUT)
    # TODO-4711: 600s was an untuned, arbitrary default. Real per-suite
    # measurements (docs/architecture/TestRuntimeOptimization.md) show every suite
    # currently relying on this fallback measures well under 8s worst
    # case, so 30s (the repo's stated hard ceiling) gives ample margin.
    # Suites that genuinely need more pass an explicit TIMEOUT.
    set(PrimeStructSuite_TIMEOUT 30)
  endif()

  string(REPLACE "." "_" suiteId "${suite}")
  set(testName "PrimeStruct_${suiteId}")
  if (PrimeStructSuite_SHARD_NAME)
    set(shardId "${PrimeStructSuite_SHARD_NAME}")
  elseif (PrimeStructSuite_FIRST AND PrimeStructSuite_LAST)
    set(shardId "cases${PrimeStructSuite_FIRST}_${PrimeStructSuite_LAST}")
  elseif (PrimeStructSuite_FIRST)
    set(shardId "cases${PrimeStructSuite_FIRST}_end")
  endif()
  if (shardId)
    set(testName "${testName}_${shardId}")
  endif()

  set(commandArgs "--test-suite=${suite}" "--order-by=file")
  if (PrimeStructSuite_SOURCE_FILE)
    list(APPEND commandArgs "--source-file=${PrimeStructSuite_SOURCE_FILE}")
  endif()
  if (PrimeStructSuite_TEST_CASE)
    list(APPEND commandArgs "--test-case=${PrimeStructSuite_TEST_CASE}")
  endif()
  if (PrimeStructSuite_TEST_CASE_EXCLUDE)
    list(APPEND commandArgs "--test-case-exclude=${PrimeStructSuite_TEST_CASE_EXCLUDE}")
  endif()
  if (PrimeStructSuite_FIRST AND PrimeStructSuite_LAST)
    list(APPEND commandArgs "--first=${PrimeStructSuite_FIRST}"
                            "--last=${PrimeStructSuite_LAST}")
  elseif (PrimeStructSuite_FIRST)
    # Open-ended: runs from FIRST to the group's last case.
    list(APPEND commandArgs "--first=${PrimeStructSuite_FIRST}")
  endif()

  primestructDoctestTimeout(PrimeStructSuite_TIMEOUT ${PrimeStructSuite_TIMEOUT})
  primestructWatchedCommand(suiteCommand ${PrimeStructSuite_TIMEOUT}
                            $<TARGET_FILE:${PrimeStructSuite_TARGET}> ${commandArgs})
  add_test(NAME "${testName}" COMMAND ${suiteCommand})
  set_tests_properties("${testName}" PROPERTIES TIMEOUT "${PrimeStructSuite_TIMEOUT}")
  if (PrimeStructSuite_LABEL)
    set_tests_properties("${testName}" PROPERTIES LABELS "${PrimeStructSuite_LABEL}")
  endif()
endfunction()

# TODO-6874: the case count of a managed group comes from tests/test_shard_counts.json, which
# scripts/codegen/generate_test_shard_counts.py rewrites from the built doctest binaries. Every configure lists the groups it
# asked about in <build dir>/test_shard_queries.txt; scripts/checks/check_test_registration.py fails while the manifest differs
# from the binaries. A group missing from the manifest is registered as one unsharded entry until the manifest is regenerated.
set(PrimeStructShardManifestFile "${CMAKE_CURRENT_SOURCE_DIR}/test_shard_counts.json")
set(PrimeStructShardQueriesFile "${CMAKE_BINARY_DIR}/test_shard_queries.txt")
file(WRITE "${PrimeStructShardQueriesFile}" "")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PrimeStructShardManifestFile}")
if (EXISTS "${PrimeStructShardManifestFile}")
  file(READ "${PrimeStructShardManifestFile}" PrimeStructShardManifestJson)
else()
  set(PrimeStructShardManifestJson "{\"counts\": {}}")
endif()

# Sets ${outVar} to the manifest's case count for `key`, or to the empty string when the manifest has none.
function(primeStructShardCount outVar key)
  file(APPEND "${PrimeStructShardQueriesFile}" "${key}\n")
  string(JSON count ERROR_VARIABLE countError GET "${PrimeStructShardManifestJson}" counts "${key}")
  if (countError AND NOT countError STREQUAL "NOTFOUND")
    message(WARNING "tests/test_shard_counts.json has no entry for '${key}'; run scripts/codegen/generate_test_shard_counts.py")
    set(count "")
  endif()
  set(${outVar} "${count}" PARENT_SCOPE)
endfunction()

# Cuts the cases of one doctest filter group into CTest shards of CASES_PER_SHARD (default 10).
# RANGE_FIRST/RANGE_LAST restrict the group to a case range (a hand-tuned boundary between shard sizes);
# RANGE_LAST is clamped to the group's case count, and omitting it or passing END runs to the last case.
function(addPrimeStructManagedDoctestSuite suite)
  set(options)
  set(oneValueArgs TARGET TIMEOUT LABEL SOURCE_FILE TEST_CASE TEST_CASE_EXCLUDE SHARD_PREFIX CASES_PER_SHARD RANGE_FIRST RANGE_LAST)
  cmake_parse_arguments(PrimeStructManaged "${options}" "${oneValueArgs}" "" ${ARGN})
  if (PrimeStructManaged_UNPARSED_ARGUMENTS)
    message(FATAL_ERROR "addPrimeStructManagedDoctestSuite(${suite}): unknown arguments "
            "${PrimeStructManaged_UNPARSED_ARGUMENTS} (case counts come from tests/test_shard_counts.json)")
  endif()
  if (NOT PrimeStructManaged_CASES_PER_SHARD)
    set(PrimeStructManaged_CASES_PER_SHARD 10)
  endif()
  if (PrimeStructManaged_RANGE_LAST STREQUAL "END")
    set(PrimeStructManaged_RANGE_LAST "")
  endif()
  set(hasRange FALSE)
  if (PrimeStructManaged_RANGE_FIRST OR PrimeStructManaged_RANGE_LAST)
    set(hasRange TRUE)
  endif()
  if (NOT PrimeStructManaged_RANGE_FIRST)
    set(PrimeStructManaged_RANGE_FIRST 1)
  endif()

  if (PrimeStructManaged_TARGET)
    set(shardTarget "${PrimeStructManaged_TARGET}")
  else()
    primeStructSelectDoctestTarget(shardTarget "${suite}")
  endif()
  set(shardKey "${shardTarget}|--test-suite=${suite}")
  if (PrimeStructManaged_SOURCE_FILE)
    string(APPEND shardKey "|--source-file=${PrimeStructManaged_SOURCE_FILE}")
  endif()
  if (PrimeStructManaged_TEST_CASE)
    string(APPEND shardKey "|--test-case=${PrimeStructManaged_TEST_CASE}")
  endif()
  if (PrimeStructManaged_TEST_CASE_EXCLUDE)
    string(APPEND shardKey "|--test-case-exclude=${PrimeStructManaged_TEST_CASE_EXCLUDE}")
  endif()
  primeStructShardCount(groupTotal "${shardKey}")

  if (groupTotal STREQUAL "")
    # Unknown count: one entry that runs the whole group (or from RANGE_FIRST to the end).
    set(PrimeStructManaged_TOTAL_CASES "")
    set(rangeMax "${PrimeStructManaged_RANGE_LAST}")
  else()
    if (PrimeStructManaged_RANGE_LAST AND PrimeStructManaged_RANGE_LAST LESS groupTotal)
      set(rangeMax "${PrimeStructManaged_RANGE_LAST}")
    else()
      set(rangeMax "${groupTotal}")
    endif()
    if (PrimeStructManaged_RANGE_FIRST GREATER rangeMax)
      return()
    endif()
    math(EXPR PrimeStructManaged_TOTAL_CASES
         "${rangeMax} - ${PrimeStructManaged_RANGE_FIRST} + 1")
  endif()

  set(commonArgs)
  if (PrimeStructManaged_TARGET)
    list(APPEND commonArgs TARGET "${PrimeStructManaged_TARGET}")
  endif()
  if (PrimeStructManaged_TIMEOUT)
    list(APPEND commonArgs TIMEOUT "${PrimeStructManaged_TIMEOUT}")
  endif()
  if (PrimeStructManaged_LABEL)
    list(APPEND commonArgs LABEL "${PrimeStructManaged_LABEL}")
  endif()
  if (PrimeStructManaged_SOURCE_FILE)
    list(APPEND commonArgs SOURCE_FILE "${PrimeStructManaged_SOURCE_FILE}")
  endif()
  if (PrimeStructManaged_TEST_CASE)
    list(APPEND commonArgs TEST_CASE "${PrimeStructManaged_TEST_CASE}")
  endif()
  if (PrimeStructManaged_TEST_CASE_EXCLUDE)
    list(APPEND commonArgs TEST_CASE_EXCLUDE "${PrimeStructManaged_TEST_CASE_EXCLUDE}")
  endif()
  if (NOT PrimeStructManaged_TOTAL_CASES OR
      PrimeStructManaged_TOTAL_CASES LESS_EQUAL PrimeStructManaged_CASES_PER_SHARD)
    set(singleShardArgs ${commonArgs})
    if (hasRange AND rangeMax)
      list(APPEND singleShardArgs
           FIRST "${PrimeStructManaged_RANGE_FIRST}"
           LAST "${rangeMax}")
    elseif (hasRange)
      list(APPEND singleShardArgs FIRST "${PrimeStructManaged_RANGE_FIRST}")
    endif()
    if (PrimeStructManaged_SHARD_PREFIX)
      addPrimeStructDoctestSuite("${suite}" ${singleShardArgs}
                                 SHARD_NAME "${PrimeStructManaged_SHARD_PREFIX}")
    else()
      addPrimeStructDoctestSuite("${suite}" ${singleShardArgs})
    endif()
    return()
  endif()

  math(EXPR shardCount
       "(${PrimeStructManaged_TOTAL_CASES} + ${PrimeStructManaged_CASES_PER_SHARD} - 1) / ${PrimeStructManaged_CASES_PER_SHARD}")
  math(EXPR lastShardIndex "${shardCount} - 1")
  foreach(shardIndex RANGE ${lastShardIndex})
    math(EXPR first
         "${PrimeStructManaged_RANGE_FIRST} + ${shardIndex} * ${PrimeStructManaged_CASES_PER_SHARD}")
    math(EXPR last "${first} + ${PrimeStructManaged_CASES_PER_SHARD} - 1")
    if (last GREATER rangeMax)
      set(last "${rangeMax}")
    endif()
    set(firstLastSuffix "${first}_${last}")
    if (PrimeStructManaged_SHARD_PREFIX)
      set(shardName "${PrimeStructManaged_SHARD_PREFIX}_${firstLastSuffix}")
    else()
      set(shardName "cases_${firstLastSuffix}")
    endif()
    addPrimeStructDoctestSuite("${suite}" ${commonArgs}
                               SHARD_NAME "${shardName}"
                               FIRST "${first}"
                               LAST "${last}")
  endforeach()
endfunction()


# VM compile-run coverage is broader than the current VM runtime surface.
# Keep the unsupported shards disabled until image IO, GPU dispatch fallback,
# and the stdlib/experimental map shim paths are implemented for the VM.
function(addPrimeStructSuiteRegistration testName target expectedSuitesFileName)
  set(expectedSuitesFile "${CMAKE_BINARY_DIR}/${expectedSuitesFileName}")
  file(WRITE "${expectedSuitesFile}" "")
  foreach(suite IN LISTS ARGN)
    file(APPEND "${expectedSuitesFile}" "${suite}\n")
  endforeach()
  add_test(
    NAME "${testName}"
    COMMAND ${CMAKE_COMMAND}
            -DTEST_BINARY=$<TARGET_FILE:${target}>
            -DEXPECTED_SUITES_FILE=${expectedSuitesFile}
            -P ${CMAKE_SOURCE_DIR}/cmake/CheckDoctestSuites.cmake
  )
  set_tests_properties("${testName}" PROPERTIES TIMEOUT 60)
endfunction()


include(${CMAKE_CURRENT_SOURCE_DIR}/UnitTargets.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/BackendHostTests.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/NativeUiTests.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/BackendAndCompileRunTargets.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/SuiteRegistrations.cmake)
include(${CMAKE_CURRENT_SOURCE_DIR}/RepoPolicyChecks.cmake)

# Attach each CTest test name to its environment so helper wrappers can
# attribute runtime/memory observations to the owning CTest registration.
get_property(allPrimeStructTests DIRECTORY PROPERTY TESTS)
foreach(testName IN LISTS allPrimeStructTests)
  set_property(TEST "${testName}" APPEND PROPERTY ENVIRONMENT
               "PRIMESTRUCT_CURRENT_CTEST_NAME=${testName}")
  set_property(TEST "${testName}" PROPERTY WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
endforeach()
