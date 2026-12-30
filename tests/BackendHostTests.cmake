# Host calls through the C++ emitters (exe/optexe/cpp/optcpp): compiled programs call
# `extern "C"` host functions and match the VM (docs/architecture/NativeUiPlan.md goal).
add_executable(PrimeStruct_cpp_host_call_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_cpp_host_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_cpp_strings.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_cpp_foreign_calls.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_cpp_foreign_views.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_cpp_narrow_memory.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_string_conformance.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_cpp_native_ui.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_net.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_http.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_sessions.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_file_writes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_json.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_outline_display.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_outline_changes.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_outline_metadata.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_inspector.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_path.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_file_listing.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_embed_file.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_os_vm.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_glob.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_graph.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_cache.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_copy.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_function_steps.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_glob_cache.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_library_cutoff.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_bindgen.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_library_graph.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_stages.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_options.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_primescroll.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_runtime_manifest.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_parallel_test_runner.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_subprojects.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_build_script_cache.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_ui_events.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_web.cpp
)
add_dependencies(PrimeStruct_cpp_host_call_tests primec primevm)
if(TARGET primec-bindgen)
  add_dependencies(PrimeStruct_cpp_host_call_tests primec-bindgen)
endif()
target_include_directories(PrimeStruct_cpp_host_call_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_compile_definitions(PrimeStruct_cpp_host_call_tests PRIVATE
  PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
  PRIMESTRUCT_PRIMEC_PATH="$<TARGET_FILE:primec>"
  PRIMESTRUCT_PRIMEVM_PATH="$<TARGET_FILE:primevm>"
  PRIMESTRUCT_UI_HEADLESS_LIB="$<TARGET_FILE:primec_ui_headless_lib>"
  PRIMESTRUCT_UI_HIGHLIGHT_LIB="$<TARGET_FILE:primec_ui_highlight_lib>")
# The C library of the foreign call fixtures as a dylib, which the arm64 native backend loads (--link-arg).
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
  add_library(primec_foreign_mylib SHARED ${CMAKE_SOURCE_DIR}/tests/fixtures/foreign_calls/mylib.cpp)
  target_include_directories(primec_foreign_mylib PRIVATE ${CMAKE_SOURCE_DIR}/tests/fixtures/foreign_calls)
  set_target_properties(primec_foreign_mylib PROPERTIES OUTPUT_NAME foreign_mylib)
  add_dependencies(PrimeStruct_cpp_host_call_tests primec_foreign_mylib)
  target_compile_definitions(PrimeStruct_cpp_host_call_tests PRIVATE
    PRIMESTRUCT_FOREIGN_MYLIB_DYLIB="$<TARGET_FILE:primec_foreign_mylib>")
endif()
target_link_libraries(PrimeStruct_cpp_host_call_tests PRIVATE primec_ui_lib primec_embed_lib)
primestructEnableWarnings(PrimeStruct_cpp_host_call_tests)
# The entries below are shards of the cases each filter selects (primestructAddDoctestShards), sized to stay short
# under a loaded gate: in one gate (load up to 40) host calls took 185 s for 20 cases, the VM string conformance
# cases 419 s for 50, the optexe ones 458 s for 37 and the native UI cases 310 s for 9. TODO-6026: on a quiet machine
# no shard takes more than about 8 s alone (host calls 2 cases, VM string conformance 3, optexe string conformance 2).
primestructAddDoctestShards(PrimeStruct_cpp_host_calls PrimeStruct_cpp_host_call_tests 26 2 600
                            "--test-suite=primestruct.backend.cpp_host_calls,primestruct.backend.cpp_strings")
# Foreign (C ABI) calls through the C++ emitters: optexe builds against a C library from tests/fixtures/foreign_calls.
primestructAddDoctestShards(PrimeStruct_cpp_foreign_calls PrimeStruct_cpp_host_call_tests 70 2 600
                            "--test-suite=primestruct.backend.cpp_foreign_calls")
# Views of C++-owned memory returned by a `layout(cpp_opaque)` member (tests/unit/backend_host/test_cpp_foreign_views.cpp).
primestructAddDoctestShards(PrimeStruct_cpp_foreign_views PrimeStruct_cpp_host_call_tests 9 1 600
                            "--test-suite=primestruct.backend.cpp_foreign_views")
# `primec bind` and the header-driven foreign libraries (tests/unit/backend_host/test_bindgen.cpp): each end-to-end case
# runs the VM bridge or the host C++ compiler, so each is an entry of its own.
primestructAddDoctestShards(PrimeStruct_bindgen PrimeStruct_cpp_host_call_tests 12 1 600
                            "--test-suite=primestruct.backend.bindgen")
# Narrow integers in struct fields, array elements and pointer targets, run through optexe.
primestructAddDoctestShards(PrimeStruct_cpp_narrow_memory PrimeStruct_cpp_host_call_tests 5 1 600
                            "--test-suite=primestruct.backend.cpp_narrow_memory")
# The String / StringView differential suite (tests/unit/backend_host/test_string_conformance.cpp). Most of its time is
# the host C++ compiler building optexe programs, so the cases that go through optexe are entries of their own and
# run beside the VM ones.
primestructAddDoctestShards(PrimeStruct_string_conformance_vm PrimeStruct_cpp_host_call_tests 59 3 600
                            "--test-suite=primestruct.backend.string_conformance"
                            "--test-case-exclude=*through optexe*")
primestructAddDoctestShards(PrimeStruct_string_conformance_optexe PrimeStruct_cpp_host_call_tests 44 2 600
                            "--test-suite=primestruct.backend.string_conformance"
                            "--test-case=*through optexe*")
# The five editor cases build the same optexe editor program (about 25 s of host compiler time) and a process caches
# it, so they are two entries of up to three cases that compile once each (TODO-7242..7246); one entry per case
# compiled it five times (131 s each in a loaded gate), and one entry for all five took 49 s alone.
primestructAddDoctestShards(PrimeStruct_cpp_native_ui PrimeStruct_cpp_host_call_tests 4 1 600
                            "--test-suite=primestruct.backend.cpp_native_ui"
                            "--test-case-exclude=the editor*")
primestructAddDoctestShards(PrimeStruct_cpp_native_ui_editor PrimeStruct_cpp_host_call_tests 5 3 600
                            "--test-suite=primestruct.backend.cpp_native_ui"
                            "--test-case=the editor*")
# The net_io effect and /std/net over loopback sockets (tests/unit/backend_host/test_net.cpp). Each web example's
# loopback test builds one optexe program, which takes about 4 minutes alone for todo_web and over 15 in a gate on a
# loaded machine, so every example case is a CTest entry of its own with a long timeout (TODO-5729) and
# PrimeStruct_net runs the rest of the suite. A new example
# case named "the <name> example ..." needs an entry here and an exclusion in PrimeStruct_net.
set(PRIMESTRUCT_NET_EXAMPLE_CASES http_hello web_app todo_web hello_button)
set(PRIMESTRUCT_NET_EXAMPLE_EXCLUDES "")
foreach(primestructNetExample IN LISTS PRIMESTRUCT_NET_EXAMPLE_CASES)
  primestructWatchedCommand(testCommand 1800 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.net"
            "--test-case=the ${primestructNetExample} example *"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_net_${primestructNetExample}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_net_${primestructNetExample}
                       PROPERTIES TIMEOUT 1800 LABELS "parallel-safe")
  list(APPEND PRIMESTRUCT_NET_EXAMPLE_EXCLUDES "the ${primestructNetExample} example *")
endforeach()
list(JOIN PRIMESTRUCT_NET_EXAMPLE_EXCLUDES "," PRIMESTRUCT_NET_EXAMPLE_EXCLUDE_FILTER)
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.net"
          "--test-case-exclude=${PRIMESTRUCT_NET_EXAMPLE_EXCLUDE_FILTER}"
          "--order-by=file")
add_test(
  NAME PrimeStruct_net
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_net
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# /std/http: the request parser, responses and the router (tests/unit/backend_host/test_http.cpp). Its cases run on
# the VM, build a fixture "through optexe", serve "over loopback" or are about "serveWorkers"; the last three build
# optexe programs, so they are CTest entries of their own and PrimeStruct_http runs the VM cases.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.http"
          "--test-case-exclude=*through optexe*,*over loopback*,*serveWorkers*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_http
  COMMAND ${testCommand})
# (7 cases, 8 s alone, 5 s of it the fixture's one optexe build, which is a case of its own.)
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.http"
          "--test-case=*serveWorkers*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_http_workers
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_http_workers
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
set_tests_properties(PrimeStruct_http
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# (12 cases, 135 s in a loaded gate: shards of two.)
primestructAddDoctestShards(PrimeStruct_http_optexe PrimeStruct_cpp_host_call_tests 12 2 900
                            "--test-suite=primestruct.backend.http"
                            "--test-case=*through optexe*")
primestructWatchedCommand(testCommand 1200 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.http"
          "--test-case=*over loopback*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_http_loopback
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_http_loopback
                     PROPERTIES TIMEOUT 1200 LABELS "parallel-safe")

# /std/http/sessions: the session store (tests/unit/backend_host/test_sessions.cpp). One case runs the fixture on the VM
# with scripted random bytes and clock, the other builds it with optexe, so each is a CTest entry of its own.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.sessions"
          "--test-case-exclude=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_sessions_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_sessions_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.sessions"
          "--test-case=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_sessions_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_sessions_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

# /std/http/writes: file writes queued under a lock (tests/unit/backend_host/test_file_writes.cpp). One case builds the
# fixture with optexe and runs it, the other checks a compile error.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.file_writes"
          "--order-by=file")
add_test(
  NAME PrimeStruct_file_writes
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_file_writes
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")

# /std/web: controls with click closures (tests/unit/backend_host/test_web.cpp); two of its cases build optexe programs.
# (12 cases, 268 s in a loaded gate: shards of two.)
primestructAddDoctestShards(PrimeStruct_web PrimeStruct_cpp_host_call_tests 12 2 900
                            "--test-suite=primestruct.backend.web")

# /std/net/tls: server-side TLS over OpenSSL 3 (tests/unit/backend_host/test_tls.cpp). The test binary links the two
# POSIX shims and OpenSSL, so it is built only where scripts/dev/openssl3_flags.sh finds OpenSSL 3 (Homebrew's openssl@3,
# OPENSSL_PREFIX, or a system OpenSSL 3 on Linux); elsewhere the entry below is reported by ctest as skipped, with
# the reason, and nothing else is affected.
unset(PRIMESTRUCT_OPENSSL_SSL_LIBRARY CACHE)
unset(PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY CACHE)
execute_process(COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/dev/openssl3_flags.sh" --include-dir
                RESULT_VARIABLE primestructOpenSslStatus
                OUTPUT_VARIABLE PRIMESTRUCT_OPENSSL_INCLUDE_DIR
                ERROR_VARIABLE primestructOpenSslReason
                OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_STRIP_TRAILING_WHITESPACE)
if(primestructOpenSslStatus EQUAL 0)
  execute_process(COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/dev/openssl3_flags.sh" --library-dir
                  OUTPUT_VARIABLE PRIMESTRUCT_OPENSSL_LIBRARY_DIR
                  OUTPUT_STRIP_TRAILING_WHITESPACE)
  find_library(PRIMESTRUCT_OPENSSL_SSL_LIBRARY ssl HINTS "${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}" NO_DEFAULT_PATH)
  find_library(PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY crypto HINTS "${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}" NO_DEFAULT_PATH)
  if(NOT PRIMESTRUCT_OPENSSL_SSL_LIBRARY OR NOT PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY)
    set(primestructOpenSslStatus 1)
    set(primestructOpenSslReason "libssl or libcrypto not found in ${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}")
  endif()
endif()
if(primestructOpenSslStatus EQUAL 0)
  message(STATUS "TLS tests: OpenSSL 3 headers in ${PRIMESTRUCT_OPENSSL_INCLUDE_DIR}, libraries in ${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}")
  add_executable(PrimeStruct_tls_tests
    ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_tls.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_https.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_tls_client.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/backend_host/test_acme.cpp
    ${CMAKE_SOURCE_DIR}/stdlib/std/net/native/net_shim.cpp
    ${CMAKE_SOURCE_DIR}/stdlib/std/net/native/tls_shim.cpp
    ${CMAKE_SOURCE_DIR}/stdlib/std/net/native/acme_shim.cpp
  )
  add_dependencies(PrimeStruct_tls_tests primec)
  target_include_directories(PrimeStruct_tls_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
  target_include_directories(PrimeStruct_tls_tests SYSTEM PRIVATE "${PRIMESTRUCT_OPENSSL_INCLUDE_DIR}")
  target_compile_definitions(PrimeStruct_tls_tests PRIVATE
    PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    PRIMESTRUCT_PRIMEC_PATH="$<TARGET_FILE:primec>"
    PRIMESTRUCT_OPENSSL_INCLUDE_DIR="${PRIMESTRUCT_OPENSSL_INCLUDE_DIR}"
    PRIMESTRUCT_OPENSSL_LIBRARY_DIR="${PRIMESTRUCT_OPENSSL_LIBRARY_DIR}")
  target_link_libraries(PrimeStruct_tls_tests PRIVATE primec_embed_lib
                        "${PRIMESTRUCT_OPENSSL_SSL_LIBRARY}" "${PRIMESTRUCT_OPENSSL_CRYPTO_LIBRARY}")
  primestructEnableWarnings(PrimeStruct_tls_tests)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_tls_tests>
            "--test-suite=primestruct.backend.tls"
            "--test-case-exclude=*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_tls_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_tls_vm PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_tls_tests>
            "--test-suite=primestruct.backend.tls"
            "--test-case=*through optexe*"
            "--test-case-exclude=the * example serves HTTPS through optexe"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_tls_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_tls_optexe PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
  # /std/acme (tests/unit/backend_host/test_acme.cpp, suite primestruct.backend.acme): the shim and the pieces that need
  # no authority, then the server against Pebble (Let's Encrypt's test ACME server). The Pebble entries run through
  # scripts/dev/run_with_pebble.sh, which finds Pebble (PEBBLE_BIN, PATH, ~/go/bin) and ends the entry as skipped, with the
  # reason, when it is not installed.
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_tls_tests>
            "--test-suite=primestruct.backend.acme"
            "--test-case-exclude=*through optexe*,*against Pebble*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_acme_vm
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_acme_vm PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
  primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_tls_tests>
            "--test-suite=primestruct.backend.acme"
            "--test-case=*without an authority through optexe*,*renewal loop through optexe*,*bad nonce*through optexe*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_acme_optexe
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_acme_optexe PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
  foreach(primestructPebbleCase vm optexe)
    if(primestructPebbleCase STREQUAL "vm")
      set(primestructPebblePattern "*against Pebble on the VM*")
    else()
      set(primestructPebblePattern "*against Pebble through optexe*")
    endif()
    primestructWatchedCommand(testCommand 1200 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.acme"
              "--test-case=${primestructPebblePattern}"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_acme_pebble_${primestructPebbleCase}
      COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/dev/run_with_pebble.sh" ${testCommand})
    set_tests_properties(PrimeStruct_acme_pebble_${primestructPebbleCase}
                         PROPERTIES TIMEOUT 1200 SKIP_RETURN_CODE 77 LABELS "parallel-safe")
  endforeach()
  # The todo_web example with a domain gets its certificate from Pebble. It builds an optexe program of its own (minutes in
  # a gate), so it is an entry of its own with a long timeout, and skipped without Pebble like the entries above.
  primestructWatchedCommand(testCommand 1800 $<TARGET_FILE:PrimeStruct_tls_tests>
            "--test-suite=primestruct.backend.acme"
            "--test-case=the todo_web example serves HTTPS with a Pebble certificate through optexe"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_acme_pebble_todo_web
    COMMAND sh "${CMAKE_SOURCE_DIR}/scripts/dev/run_with_pebble.sh" ${testCommand})
  set_tests_properties(PrimeStruct_acme_pebble_todo_web
                       PROPERTIES TIMEOUT 1800 SKIP_RETURN_CODE 77 LABELS "parallel-safe")
  # Each web example over HTTPS builds an optexe program of its own (minutes in a gate, as the plain examples of
  # PrimeStruct_net do), so each is a CTest entry with a long timeout.
  foreach(primestructHttpsExample todo_web hello_button)
    primestructWatchedCommand(testCommand 1800 $<TARGET_FILE:PrimeStruct_tls_tests>
              "--test-suite=primestruct.backend.tls"
              "--test-case=the ${primestructHttpsExample} example serves HTTPS through optexe"
              "--order-by=file")
    add_test(
      NAME PrimeStruct_tls_optexe_${primestructHttpsExample}
      COMMAND ${testCommand})
    set_tests_properties(PrimeStruct_tls_optexe_${primestructHttpsExample}
                         PROPERTIES TIMEOUT 1800 LABELS "parallel-safe")
  endforeach()
else()
  message(STATUS "TLS tests skipped: ${primestructOpenSslReason}")
  add_test(
    NAME PrimeStruct_tls_skipped
    COMMAND sh -c "echo 'TLS tests skipped: OpenSSL 3 was not found. Install openssl@3 (Homebrew) or libssl-dev, or set OPENSSL_PREFIX; scripts/dev/openssl3_flags.sh says what it looked for.'; exit 77")
  set_tests_properties(PrimeStruct_tls_skipped PROPERTIES SKIP_RETURN_CODE 77 LABELS "parallel-safe")
endif()

# /std/path: the textual path functions (tests/unit/backend_host/test_path.cpp). One case runs the fixture on the VM,
# the other builds it with optexe, so each is a CTest entry of its own.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.path"
          "--test-case-exclude=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_path_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_path_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.path"
          "--test-case=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_path_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_path_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

# /std/json: the parser, its Document and the writer (tests/unit/backend_host/test_json.cpp). Five fixtures run on the
# VM, are built "through optexe" and compiled "through wasm wasi" (and run there with wasmtime or Node when one is
# installed), so the three backends are CTest entries of their own.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.json"
          "--test-case-exclude=*through optexe*,*through wasm wasi*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_json_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_json_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructAddDoctestShards(PrimeStruct_json_optexe PrimeStruct_cpp_host_call_tests 5 2 900
                            "--test-suite=primestruct.backend.json"
                            "--test-case=*through optexe*")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.json"
          "--test-case=*through wasm wasi*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_json_wasm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_json_wasm
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")


# /std/outline: the display description of an outline (tests/unit/backend_host/test_outline_display.cpp). The cases run
# the description on the VM and compare it with the snapshots in tests/fixtures/display/; no window is opened.
# Each case compiles its own program with the standard library (about 3 s) and a few also build outlines with primec, so the
# suite is cut into entries of two cases (TODO-7233): none takes more than about 15 s alone (it took 108 s as one entry).
addPrimeStructManagedDoctestSuite("primestruct.backend.outline_display"
                                  TARGET PrimeStruct_cpp_host_call_tests
                                  CASES_PER_SHARD 2
                                  TIMEOUT 120
                                  LABEL "parallel-safe")

# /std/outline changes: two outlines compared into change classes (tests/unit/backend_host/test_outline_changes.cpp). The
# cases run the comparison on the VM over outlines of tests/fixtures/outline/changes/ and small written ones.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.outline_changes"
          "--order-by=file")
add_test(
  NAME PrimeStruct_outline_changes_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_outline_changes_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")

# /std/outline_metadata: `.ps/metadata.json` as sorted JSON (tests/unit/backend_host/test_outline_metadata.cpp). The
# cases run a program on primevm over scratch project folders.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.outline_metadata"
          "--order-by=file")
add_test(
  NAME PrimeStruct_outline_metadata_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_outline_metadata_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")

# /std/inspector: the debug-session client and the description of a stopped program (tests/unit/backend_host/test_inspector.cpp).
# The cases run a program on primevm over the recorded frames and snapshots of tests/fixtures/; no window is opened.
# TODO-7249: eight cases of 2 to 4 s each took 19 s alone and 120 s in a loaded gate as one entry: shards of three.
primestructAddDoctestShards(PrimeStruct_inspector_vm PrimeStruct_cpp_host_call_tests 8 3 600
                            "--test-suite=primestruct.backend.inspector")

# /std/file/listing: listDirectory over a fixture directory (tests/unit/backend_host/test_file_listing.cpp). The VM
# cases and the optexe builds are CTest entries of their own.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.file_listing"
          "--test-case-exclude=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_file_listing_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_file_listing_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.file_listing"
          "--test-case=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_file_listing_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_file_listing_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

# embed("path"): a file as a string constant (tests/unit/backend_host/test_embed_file.cpp). The VM and compile-error
# cases and the optexe build are CTest entries of their own.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.embed_file"
          "--test-case-exclude=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_file
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_file
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.embed_file"
          "--test-case=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_embed_file_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_embed_file_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

# /std/os file and environment functions on primevm and primec --emit=vm (tests/unit/backend_host/test_os_vm.cpp).
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.os_vm"
          "--order-by=file")
add_test(
  NAME PrimeStruct_os_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_os_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")

# /std/glob: glob over a fixture tree (tests/unit/backend_host/test_glob.cpp). The VM cases and the optexe build are
# CTest entries of their own.
foreach(glob_case "matches star" "lists exactly" "stops a walk")
  string(MAKE_C_IDENTIFIER "${glob_case}" glob_case_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.glob"
            "--test-case=*${glob_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_glob_vm_${glob_case_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_glob_vm_${glob_case_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.glob"
          "--test-case=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_glob_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_glob_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

# /std/build: the build graph value and its JSON export (tests/unit/backend_host/test_build_graph.cpp). The VM run, the
# optexe build and the build-profile script are CTest entries of their own.
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_graph"
          "--test-case=*on the VM*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_graph_vm
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_graph_vm
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_graph"
          "--test-case=*in optcpp*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_graph_optcpp
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_graph_optcpp
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_graph"
          "--test-case=*under optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_graph_one_body_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_graph_one_body_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_graph"
          "--test-case=*through optexe*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_graph_optexe
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_graph_optexe
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_graph"
          "--test-case=*under the build profile*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_graph_profile
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_graph_profile
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# Each case compiles make.prime cold (about 1.2 s), so each is a CTest entry of its own.
foreach(command_case
        "--dry-run prints" "--dry-run finds" "--dry-run accepts a local" "two independent steps" "stops the steps after it"
        "rejects a bad --jobs" "reports the diagnostics of a broken" "when the directory has none" "for a script with a type error"
        "rejects an effect outside")
  string(MAKE_C_IDENTIFIER "${command_case}" command_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_graph"
            "--test-case=*${command_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_command_${command_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_command_${command_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# `primec build` skips steps whose inputs did not change (tests/unit/backend_host/test_build_cache.cpp).
foreach(cache_case
        "second run of an unchanged" "touching an unrelated file" "changing an imported file" "changing a compiler setting"
        "deleting or replacing an output" "gives byte-identical outputs" "outputs left in place" "failed step leaves no cache"
        "damaged cache file" "names its hash scheme" "compiler id changes" "sha256 matches")
  string(MAKE_C_IDENTIFIER "${cache_case}" cache_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_cache"
            "--test-case=*${cache_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_cache_${cache_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_cache_${cache_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# Copy steps and the generated C++ of executable steps (tests/unit/backend_host/test_build_copy.cpp).
foreach(copy_case
        "puts a file into the output" "edited copy source" "deleted or edited copy" "outside the output directory"
        "absolute copy destination" "copy of a missing file" "optexe step leaves")
  string(MAKE_C_IDENTIFIER "${copy_case}" copy_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_copy"
            "--test-case=*${copy_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_copy_${copy_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_copy_${copy_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# Function steps run in-process on a VM thread (tests/unit/backend_host/test_build_function_steps.cpp, TODO-5919).
foreach(function_case
        "generator function step" "two function steps both" "writes outside the output directory faults"
        "writes an absolute path" "cannot use the file_write" "does not write its declared output"
        "runs again when a declared input" "runs again when its file or" "dry run marks a graph" "stays self-contained" "declares no outputs"
        "path check of a function step" "merge of subproject graphs moves"
        "after orders a compile" "after skips the waiting" "after names a cycle" "after is listed in the export"
        "order check of a graph" "scheduler hands a step")
  string(MAKE_C_IDENTIFIER "${function_case}" function_id)
  primestructWatchedCommand(functionStepCommand 600
                            $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
                            "--test-suite=primestruct.backend.build_function_steps"
                            "--test-case=*${function_case}*"
                            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_function_steps_${function_id}
    COMMAND ${functionStepCommand}
  )
  set_tests_properties(PrimeStruct_build_function_steps_${function_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# The compiled make.prime is cached in the project (tests/unit/backend_host/test_build_script_cache.cpp).
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_script_cache"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_script_cache
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_script_cache
                     PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# A step whose glob listing changes runs again (tests/unit/backend_host/test_build_glob_cache.cpp).
foreach(glob_cache_case
        "unchanged glob build" "appears in a listed directory" "appears in a listed subdirectory" "is renamed"
        "is removed runs" "rewriting a matched file" "does not match the pattern" "starts to read another"
        "exports the watched" "missing target" "records the listing hash" "listing hash covers")
  string(MAKE_C_IDENTIFIER "${glob_cache_case}" glob_cache_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_glob_cache"
            "--test-case=*${glob_cache_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_glob_cache_${glob_cache_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_glob_cache_${glob_cache_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# A step that links libraries is rebuilt when a symbol it used changed, not when a library did
# (tests/unit/backend_host/test_build_library_cutoff.cpp).
foreach(library_cutoff_case
        "second run of a library step" "did not call does not rebuild" "a new function in the library"
        "signature of a function the program called" "body of a function the program called" "private function a called"
        "entry lists the used symbols" "cannot be read runs" "compare by name without overload" "round trips its uses"
        "become one --library each")
  string(MAKE_C_IDENTIFIER "${library_cutoff_case}" library_cutoff_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_library_cutoff"
            "--test-case=*${library_cutoff_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_library_cutoff_${library_cutoff_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_library_cutoff_${library_cutoff_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# Library and link nodes run (tests/unit/backend_host/test_build_library_graph.cpp). Each end-to-end case compiles
# make.prime and several programs, so each is a CTest entry of its own; the link-resolution cases are one entry.
foreach(library_graph_case
        "executables that link them run" "library build: a second run" "library build: a diamond"
        "library build: a failed library" "library build: a foreign library builds"
        "library build: a foreign library graph" "library links:")
  string(MAKE_C_IDENTIFIER "${library_graph_case}" library_graph_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_library_graph"
            "--test-case=*${library_graph_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_library_graph_${library_graph_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_library_graph_${library_graph_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# A script that runs its graph in stages (tests/unit/backend_host/test_build_stages.cpp).
foreach(stages_case
        "builds a second graph" "dry run of a staged script" "without the build_run effect" "reads the incomplete marker")
  string(MAKE_C_IDENTIFIER "${stages_case}" stages_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_stages"
            "--test-case=*${stages_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_stages_${stages_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_stages_${stages_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# `b.subproject` merges the graph of a subfolder's make.prime (tests/unit/backend_host/test_build_subprojects.cpp).
foreach(subproject_case
        "two subfolders merge" "that two scripts include" "subproject cycle" "missing make.prime and a folder outside"
        "declares build_run" "calls Graph.run" "builds the steps of a subproject" "the merge prefixes ids"
        "options of the project without build_run")
  string(MAKE_C_IDENTIFIER "${subproject_case}" subproject_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_subprojects"
            "--test-case=*${subproject_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_subprojects_${subproject_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_subprojects_${subproject_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# `b.option` and `primec build --option` (tests/unit/backend_host/test_build_options.cpp).
foreach(options_case
        "options reach the root script" "reaches the scripts of a subproject" "that no script declares" "limits of its type" "cache of the steps follows"
        "every stage of a staged" "plan reads --option" "merge keeps one entry")
  string(MAKE_C_IDENTIFIER "${options_case}" options_id)
  primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
            "--test-suite=primestruct.backend.build_options"
            "--test-case=*${options_case}*"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_build_options_${options_id}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_build_options_${options_id}
                       PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
endforeach()
# PrimeScroll's make.prime prints the graph of scripts/packaging/build_native_app.sh's optexe build (tests/unit/backend_host/test_build_primescroll.cpp).
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_primescroll"
          "--test-case=*prints the graph of the script's optexe build*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_primescroll
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_primescroll PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_primescroll"
          "--test-case=*direct form*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_primescroll_direct
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_primescroll_direct PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# Runtime manifest parsing, expansion, --runtime= CLI, and /std/build ergonomics (tests/unit/backend_host/test_runtime_manifest.cpp).
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.runtime_manifest"
          "--order-by=file")
add_test(
  NAME PrimeStruct_runtime_manifest
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_runtime_manifest PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# Multi-file and parallel `primec --test` runner (tests/unit/backend_host/test_parallel_test_runner.cpp).
primestructWatchedCommand(testCommand 600 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.parallel_test_runner"
          "--order-by=file")
add_test(
  NAME PrimeStruct_parallel_test_runner
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_parallel_test_runner PROPERTIES TIMEOUT 600 LABELS "parallel-safe")
# `primec build` runs a graph with an exe and an optexe step; the two host-compiler builds are an entry of their own.
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.build_graph"
          "--test-case=*exe and optexe steps*"
          "--order-by=file")
add_test(
  NAME PrimeStruct_build_command_native
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_build_command_native
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

# /std/ui/events: the event values control handlers receive (tests/unit/backend_host/test_ui_events.cpp).
primestructWatchedCommand(testCommand 900 $<TARGET_FILE:PrimeStruct_cpp_host_call_tests>
          "--test-suite=primestruct.backend.ui_events"
          "--order-by=file")
add_test(
  NAME PrimeStruct_ui_events
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_ui_events
                     PROPERTIES TIMEOUT 900 LABELS "parallel-safe")

