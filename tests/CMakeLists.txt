# primestructWatchedCommand(<out var> <timeout> <command...>) sets <out var> to the command behind the test watchdog
# (docs/TestWatchdog.md, scripts/test_watchdog.py): the entry is killed, with the last beat in the message, when it
# makes no progress for PRIMESTRUCT_TEST_SILENCE_SECONDS, and at a hard cap a few seconds under the entry's CTest
# TIMEOUT, which stays as it was. PRIMESTRUCT_TEST_WATCHDOG=OFF registers the plain command (for a debugger).
option(PRIMESTRUCT_TEST_WATCHDOG "Run wrapped CTest entries behind scripts/test_watchdog.py" ON)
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
  set(${outVar} "${Python3_EXECUTABLE}" "${CMAKE_SOURCE_DIR}/scripts/test_watchdog.py"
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
    # measurements (docs/TestRuntimeOptimization.md) show every suite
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

function(addPrimeStructManagedDoctestSuite suite)
  set(options)
  set(oneValueArgs TARGET TIMEOUT LABEL SOURCE_FILE TEST_CASE TEST_CASE_EXCLUDE TOTAL_CASES SHARD_PREFIX CASES_PER_SHARD RANGE_FIRST RANGE_LAST)
  cmake_parse_arguments(PrimeStructManaged "${options}" "${oneValueArgs}" "" ${ARGN})
  if (NOT PrimeStructManaged_CASES_PER_SHARD)
    set(PrimeStructManaged_CASES_PER_SHARD 10)
  endif()
  if (NOT PrimeStructManaged_RANGE_FIRST)
    set(PrimeStructManaged_RANGE_FIRST 1)
  endif()
  if (PrimeStructManaged_RANGE_LAST AND NOT PrimeStructManaged_TOTAL_CASES)
    math(EXPR PrimeStructManaged_TOTAL_CASES
         "${PrimeStructManaged_RANGE_LAST} - ${PrimeStructManaged_RANGE_FIRST} + 1")
  endif()
  if (PrimeStructManaged_RANGE_LAST)
    set(rangeMax "${PrimeStructManaged_RANGE_LAST}")
  else()
    math(EXPR rangeMax
         "${PrimeStructManaged_RANGE_FIRST} + ${PrimeStructManaged_TOTAL_CASES} - 1")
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
    if (PrimeStructManaged_RANGE_LAST)
      list(APPEND singleShardArgs
           FIRST "${PrimeStructManaged_RANGE_FIRST}"
           LAST "${PrimeStructManaged_RANGE_LAST}")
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
