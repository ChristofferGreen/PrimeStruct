# Native UI C ABI on the headless backend, and its ScriptEngine bindings.
add_executable(PrimeStruct_native_ui_tests
  ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_headless.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_contract.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_shortcut.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_bindings.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_stdlib.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_acceptance.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_folder.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_outline.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_boxview.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_inspector.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_format.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_os_files.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_breakpoints.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_display.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_process.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_widgets.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_process_host.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_reload.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_native_ui_editor_highlight.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_markdown.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_markdown_edit.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_terminal_screen.cpp
  ${CMAKE_SOURCE_DIR}/tests/unit/ui/test_lsp_client.cpp
)
target_include_directories(PrimeStruct_native_ui_tests PRIVATE ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
  PRIMESTRUCT_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(PrimeStruct_native_ui_tests PRIVATE primec_ui_lib primec_embed_lib)
if(APPLE AND PRIMESTRUCT_BUILD_NATIVE_UI)
  add_dependencies(PrimeStruct_native_ui_tests primestruct_app)
endif()
# The editor compiled with optexe against the headless backend: the editor scenarios run on it
# as well as on the VM and must leave the same call logs (tests/unit/ui/CompiledEditorMirror.h).
file(GLOB_RECURSE PRIMESTRUCT_STDLIB_PRIME_FILES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/stdlib/*.prime)
set(PRIMESTRUCT_COMPILED_EDITOR ${CMAKE_BINARY_DIR}/native_ui_compiled/editor_headless)
add_custom_command(
  OUTPUT ${PRIMESTRUCT_COMPILED_EDITOR}
  COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/packaging/build_native_app.sh
          ${CMAKE_SOURCE_DIR}/apps/text_editor/main.prime ${PRIMESTRUCT_COMPILED_EDITOR}
          --backend headless --build-dir ${CMAKE_BINARY_DIR}
          --link-arg ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/headless_log_dump.cpp
  DEPENDS primec primec_ui_headless_lib primec_ui_highlight_lib
          ${CMAKE_SOURCE_DIR}/scripts/packaging/build_native_app.sh
          ${CMAKE_SOURCE_DIR}/apps/text_editor/main.prime
          ${PRIMESTRUCT_STDLIB_PRIME_FILES}
          ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/headless_log_dump.cpp
          ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/scenario.h
  VERBATIM
)
add_custom_target(native_ui_compiled_editor_headless DEPENDS ${PRIMESTRUCT_COMPILED_EDITOR})
# The file functions of /std/os and /std/text/view in a program compiled by optexe against the headless backend
# (tests/unit/ui/test_native_ui_os_files.cpp).
set(PRIMESTRUCT_OS_FILES_PROBE ${CMAKE_BINARY_DIR}/native_ui_compiled/os_files_headless)
add_custom_command(
  OUTPUT ${PRIMESTRUCT_OS_FILES_PROBE}
  COMMAND bash ${CMAKE_SOURCE_DIR}/scripts/packaging/build_native_app.sh
          ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/os_files_probe.prime ${PRIMESTRUCT_OS_FILES_PROBE}
          --backend headless --build-dir ${CMAKE_BINARY_DIR}
  DEPENDS primec primec_ui_headless_lib primec_ui_highlight_lib
          ${CMAKE_SOURCE_DIR}/scripts/packaging/build_native_app.sh
          ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/os_files_probe.prime
          ${CMAKE_SOURCE_DIR}/stdlib/std/os/os_posix.cpp
          ${PRIMESTRUCT_STDLIB_PRIME_FILES}
  VERBATIM
)
add_custom_target(native_ui_os_files_headless DEPENDS ${PRIMESTRUCT_OS_FILES_PROBE})
add_dependencies(PrimeStruct_native_ui_tests native_ui_os_files_headless)
target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
  PRIMESTRUCT_OS_FILES_PROBE="${PRIMESTRUCT_OS_FILES_PROBE}")
add_dependencies(PrimeStruct_native_ui_tests native_ui_compiled_editor_headless)
target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
  PRIMESTRUCT_COMPILED_EDITOR="${PRIMESTRUCT_COMPILED_EDITOR}")
# On macOS/arm64 the editor is also compiled by primec's own native backend (no C++ compiler) against the
# headless backend and the scenario/log fixture built as a dylib, and must leave the same logs.
if(APPLE AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(arm64|aarch64)$")
  add_library(primec_ui_headless_dylib SHARED ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadless.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessControl.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessControls.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessTabs.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessToolbar.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessScript.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessTree.cpp
                                ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessDisplay.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessProcess.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessInput.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessTerminal.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessTextSearch.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessCanvas.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessMisc.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessAudio.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessHttp.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessLsp.cpp
                                              ${CMAKE_SOURCE_DIR}/runtime/ui/src/headless/NativeUiHeadlessButtonExt.cpp
                                              ${CMAKE_SOURCE_DIR}/stdlib/std/os/os_posix.cpp
                                              ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls/headless_log_dump.cpp)
  set_target_properties(primec_ui_headless_dylib PROPERTIES OUTPUT_NAME ps_ui_headless)
  target_include_directories(primec_ui_headless_dylib PRIVATE ${PRIMESTRUCT_ALL_INCLUDE_DIRS}
                                                              ${CMAKE_SOURCE_DIR}/tests/fixtures/host_calls)
  target_link_libraries(primec_ui_headless_dylib PRIVATE primec_ui_highlight_lib)
  set(PRIMESTRUCT_COMPILED_EDITOR_NATIVE ${CMAKE_BINARY_DIR}/native_ui_compiled/editor_headless_native)
  add_custom_command(
    OUTPUT ${PRIMESTRUCT_COMPILED_EDITOR_NATIVE}
    COMMAND $<TARGET_FILE:primec> --emit=native ${CMAKE_SOURCE_DIR}/apps/text_editor/main.prime
            -o ${PRIMESTRUCT_COMPILED_EDITOR_NATIVE} --link-arg $<TARGET_FILE:primec_ui_headless_dylib>
    DEPENDS primec primec_ui_headless_dylib
            ${CMAKE_SOURCE_DIR}/apps/text_editor/main.prime
            ${PRIMESTRUCT_STDLIB_PRIME_FILES}
    VERBATIM
  )
  set(PRIMESTRUCT_OS_FILES_PROBE_NATIVE ${CMAKE_BINARY_DIR}/native_ui_compiled/os_files_headless_native)
  add_custom_command(
    OUTPUT ${PRIMESTRUCT_OS_FILES_PROBE_NATIVE}
    COMMAND $<TARGET_FILE:primec> --emit=native ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/os_files_probe.prime
            -o ${PRIMESTRUCT_OS_FILES_PROBE_NATIVE} --link-arg $<TARGET_FILE:primec_ui_headless_dylib>
    DEPENDS primec primec_ui_headless_dylib
            ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/os_files_probe.prime
            ${PRIMESTRUCT_STDLIB_PRIME_FILES}
    VERBATIM
  )
  add_custom_target(native_ui_os_files_native DEPENDS ${PRIMESTRUCT_OS_FILES_PROBE_NATIVE})
  add_dependencies(PrimeStruct_native_ui_tests native_ui_os_files_native)
  target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
    PRIMESTRUCT_OS_FILES_PROBE_NATIVE="${PRIMESTRUCT_OS_FILES_PROBE_NATIVE}")
  add_custom_target(native_ui_compiled_editor_native DEPENDS ${PRIMESTRUCT_COMPILED_EDITOR_NATIVE})
  add_dependencies(PrimeStruct_native_ui_tests native_ui_compiled_editor_native)
  target_compile_definitions(PrimeStruct_native_ui_tests PRIVATE
    PRIMESTRUCT_COMPILED_EDITOR_NATIVE="${PRIMESTRUCT_COMPILED_EDITOR_NATIVE}")
endif()
primestructEnableWarnings(PrimeStruct_native_ui_tests)
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.headless"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_headless
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_headless
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The one shortcut parser the backends map from (runtime/ui/include/primec/ui/NativeUiShortcut.h).
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.shortcut"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_shortcut
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_shortcut
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The backend contract of the native UI ABI, written against the C calls only (docs/architecture/NativeUiPlan.md section 9).
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.contract"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_contract
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_contract
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Ten of the 28 cases compile a program that imports the native module (about 4 s of CPU each), so one entry for the
# suite took 40 s of CPU and sat near the hard cap in a gate that runs 16 tests at once on 8 cores, where it failed once.
# The entries are ranges of at most 3 such cases, 13 s of CPU alone. 28 cases.
foreach(range "1;6" "7;12" "13;18" "19;END")
  list(GET range 0 first)
  list(GET range 1 last)
  set(lastArg "--last=${last}")
  if (last STREQUAL "END")
    set(lastArg)
  endif()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.widgets"
            "--order-by=file" "--first=${first}" ${lastArg})
  add_test(
    NAME PrimeStruct_native_ui_widgets_${first}_${last}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_widgets_${first}_${last}
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endforeach()
primestructWatchedCommand(testCommand 1500 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.markdown"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_markdown
  COMMAND ${testCommand})
primestructWatchedCommand(testCommand 1500 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.markdown_edit"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_markdown_edit
  COMMAND ${testCommand})
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.bindings"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_bindings
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_bindings
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Every case compiles a program that imports the native module (about 4 s of CPU each), so one entry for the suite took 43 s
# of CPU and reached the hard cap in a loaded gate (TODO-7205). The entries are ranges of at most 4 cases, at most 8 s of CPU
# each alone; the example and the background programs compile once per entry (tests/unit/ui/test_native_ui_stdlib.cpp).
# 11 cases.
foreach(range "1;4" "5;7" "8;9" "10;END")
  list(GET range 0 first)
  list(GET range 1 last)
  set(lastArg "--last=${last}")
  if (last STREQUAL "END")
    set(lastArg)
  endif()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.stdlib"
            "--order-by=file" "--first=${first}" ${lastArg})
  add_test(
    NAME PrimeStruct_native_ui_stdlib_${first}_${last}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_stdlib_${first}_${last}
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endforeach()
# The editor scenarios and the editor acceptance suite (TODO-5552..5554); `ctest -R native_ui_editor` runs both.
# Each case used to compile the editor again (739 s of a loaded gate for the scenarios, and the acceptance entry ran
# them a second time); now each process compiles it once and the two suites take 11 s and 8 s alone.
# 79 cases, 10.5 s alone as one entry: two shards (each compiles the editor, 2.3 s, once).
primestructAddDoctestShards(PrimeStruct_native_ui_editor PrimeStruct_native_ui_tests 79 40 300
                            "--test-suite=primestruct.ui.editor")
# File > Open Folder... (TODO-6341): the folder tree beside the tabs, watched; 18 cases, each also run by the compiled editors.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_folder"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_folder
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_folder
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The outline of an opened project rebuilt in a background process (TODO-6382); 14 cases, each also run by the compiled editors.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_outline"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_outline
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_outline
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The box view of development mode (TODO-6337): the outline drawn with native display components, a click entering a box or
# opening a leaf's source at its line, a new outline replacing the view; each case also run by the compiled editors.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_boxview"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_boxview
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_boxview
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The VM inspector of development mode (TODO-6340): Run > Inspect Program runs the project under `primevm --debug-dap`, the
# stopped program's state is drawn in the development area, Step and Continue go on, a crash ends only the session; the
# scripted process answers are real transcripts, each case also run by the compiled editors.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_inspector"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_inspector
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_inspector
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Run > Format Document of development mode (TODO-7141): `primec --format` on the saved file of the tab, the output replacing
# the text as one edit; a failure keeps the text and shows the message; each case also run by the compiled editors.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_format"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_format
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_format
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The file functions of /std/os and /std/text/view in compiled programs (TODO-7160).
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.os_files"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_os_files
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_os_files
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Run > Toggle Breakpoint: the caret line becomes a line breakpoint of the inspected program (docs/architecture/VmInspectorPlan.md
# section 12); scripted transcripts of the adapter, the compiled editors run each case too.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_breakpoints"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_breakpoints
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_breakpoints
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The display calls of the UI ABI (boxes, labels, badges, the click event, go to line) on the headless backend.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.display"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_display
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_display
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# The process calls of the UI ABI on the headless backend and the stdlib's BackgroundRun.
# The same for the process calls (TODO-7205): 13 cases, five compile a program (the others call the headless backend
# directly); the cases that share a program are next to each other so a range compiles it once.
foreach(range "1;7" "8;10" "11;END")
  list(GET range 0 first)
  list(GET range 1 last)
  set(lastArg "--last=${last}")
  if (last STREQUAL "END")
    set(lastArg)
  endif()
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
            "--test-suite=primestruct.ui.process"
            "--order-by=file" "--first=${first}" ${lastArg})
  add_test(
    NAME PrimeStruct_native_ui_process_${first}_${last}
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_process_${first}_${last}
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endforeach()
# The real child processes of the UI backends (ProcessHost), against /bin/sh and a few POSIX tools.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.process_host"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_process_host
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_process_host
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# Pure C++ LSP client (framing, URI, JSON, diagnostics/definition/hover parsing, and live clangd round-trip).
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.lsp"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_lsp
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_lsp
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
if(APPLE AND NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
  add_executable(PrimeStruct_os_macos_tests
    ${CMAKE_SOURCE_DIR}/tests/unit/test_main.cpp
    ${CMAKE_SOURCE_DIR}/tests/unit/os/test_os_macos_shims.cpp
    ${CMAKE_SOURCE_DIR}/stdlib/std/os/os_posix.cpp
    ${CMAKE_SOURCE_DIR}/stdlib/std/os/os_macos.mm
  )
  set_target_properties(PrimeStruct_os_macos_tests PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_include_directories(PrimeStruct_os_macos_tests PRIVATE ${PRIMESTRUCT_ALL_INCLUDE_DIRS} ${CMAKE_SOURCE_DIR}/third_party ${CMAKE_SOURCE_DIR})
  target_link_libraries(PrimeStruct_os_macos_tests PRIVATE "-framework Foundation")
  primestructEnableWarnings(PrimeStruct_os_macos_tests)
  primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_os_macos_tests>
            "--test-suite=primestruct.os.macos_shims"
            "--order-by=file")
  add_test(
    NAME PrimeStruct_os_macos_shims
    COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_os_macos_shims
                       PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
endif()
# File > Reload: the current tab reads its file again, and opening a file already in a tab checks it; 11 cases, each also run by the compiled editors.
primestructWatchedCommand(testCommand 300 $<TARGET_FILE:PrimeStruct_native_ui_tests>
          "--test-suite=primestruct.ui.editor_reload"
          "--order-by=file")
add_test(
  NAME PrimeStruct_native_ui_editor_reload
  COMMAND ${testCommand})
set_tests_properties(PrimeStruct_native_ui_editor_reload
                     PROPERTIES TIMEOUT 300 LABELS "parallel-safe")
# TODO-7248: the suite holds the seven acceptance cases and the 27 highlight cases of
# test_native_ui_editor_highlight.cpp (it has no suite of its own); one case of each builds an editor program, so the
# 18 s the entry took alone, and 121 s in a loaded gate, are two entries of 9 s.
primestructAddDoctestShards(PrimeStruct_native_ui_editor_acceptance PrimeStruct_native_ui_tests 7 7 300
                            "--test-suite=primestruct.ui.editor_acceptance" "--test-case=acceptance:*")
primestructAddDoctestShards(PrimeStruct_native_ui_editor_highlight PrimeStruct_native_ui_tests 27 27 300
                            "--test-suite=primestruct.ui.editor_acceptance" "--test-case=highlight:*")
if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  # Bundles an example, runs it against AppKit in snapshot mode and checks the
  # PNG of the laid-out window (needs a window-server session). The windows are invisible and never take the
  # keyboard focus; set
  # PRIMESTRUCT_SKIP_UI_WINDOWS=1 to skip these drivers, PRIMESTRUCT_TEST_UI_INTRUSIVE=1 to also run the
  # open-menu steps (cmake/NativeUiTestGuards.cmake).
  # One entry per part of the driver (a handful of snapshot runs each), so each stays well inside its limit
  # on a loaded machine.
  # The editor is compiled and bundled once for the parts and scroll entries that run it (a CTest fixture), and
  # unregistered from Launch Services and deleted after them.
  set(appkitEditorDir ${CMAKE_BINARY_DIR}/native_ui_appkit_smoke/editor_bundle)
  foreach(bundleStep editor_bundle editor_bundle_cleanup)
    add_test(
      NAME PrimeStruct_native_ui_appkit_${bundleStep}
      COMMAND ${CMAKE_COMMAND}
              -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
              -DBUILD_DIR=${CMAKE_BINARY_DIR}
              -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_appkit_smoke/${bundleStep}_work
              -DEDITOR_DIR=${appkitEditorDir}
              -DPART=${bundleStep}
              -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiAppKitSmokeTest.cmake
    )
    set_tests_properties(PrimeStruct_native_ui_appkit_${bundleStep}
                         PROPERTIES TIMEOUT 300 SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
  endforeach()
  set_tests_properties(PrimeStruct_native_ui_appkit_editor_bundle
                       PROPERTIES FIXTURES_SETUP native_ui_appkit_editor)
  set_tests_properties(PrimeStruct_native_ui_appkit_editor_bundle_cleanup
                       PROPERTIES FIXTURES_CLEANUP native_ui_appkit_editor)
  foreach(smokePart hello orphan editor_views editor_scroll editor_scroll_uneven run files open settings file_types toolbar
                      toolbar_table)
    add_test(
      NAME PrimeStruct_native_ui_appkit_smoke_${smokePart}
      COMMAND ${CMAKE_COMMAND}
              -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
              -DBUILD_DIR=${CMAKE_BINARY_DIR}
              -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_appkit_smoke/${smokePart}
              -DEDITOR_DIR=${appkitEditorDir}
              -DPART=${smokePart}
              -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiAppKitSmokeTest.cmake
    )
    set_tests_properties(PrimeStruct_native_ui_appkit_smoke_${smokePart}
                         PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                         SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
    if(smokePart MATCHES "^(editor_views|editor_scroll|editor_scroll_uneven|files|open)$")
      set_tests_properties(PrimeStruct_native_ui_appkit_smoke_${smokePart}
                           PROPERTIES FIXTURES_REQUIRED native_ui_appkit_editor)
    endif()
  endforeach()
  # The folder watch on the real FSEvents, with no window: the probe starts the app in snapshot mode (never active,
  # nothing on screen), watches a scratch folder inside the build directory and waits for each event it causes. A
  # probe that stops getting events is ended by the watchdog's silence limit (docs/guides/TestWatchdog.md).
  primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_folder_watch_probe>)
  add_test(NAME PrimeStruct_native_ui_appkit_folder_watch COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_appkit_folder_watch
                       PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                       ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_folder_watch/unused.png;PRIMESTRUCT_FOLDER_WATCH_PROBE_DIR=${CMAKE_BINARY_DIR}/native_ui_folder_watch/scratch")
  # The child processes on the real backend, with no window: the probe starts /bin/sh, /bin/cat and /bin/sleep and waits for
  # each event; one that stops getting events is ended by the watchdog's silence limit.
  primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_process_probe>)
  add_test(NAME PrimeStruct_native_ui_appkit_process COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_appkit_process
                       PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                       ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_process/unused.png")
  # The Open panel in a snapshot run, with no window: with no answer it cancels (it opens nothing a person must close), with
  # PRIMESTRUCT_UI_OPEN_PANEL it returns that path.
  primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_open_panel_probe>)
  add_test(NAME PrimeStruct_native_ui_appkit_open_panel COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_appkit_open_panel
                       PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                       ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_open_panel/unused.png")
  # The folder tree on the real NSOutlineView, with no window on screen: the probe makes a window it never shows,
  # reads the rows (and the icon each shows), opens folders, chooses files and waits for the events.
  primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_tree_probe>)
  add_test(NAME PrimeStruct_native_ui_appkit_tree COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_appkit_tree
                       PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                       ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_tree/unused.png;PRIMESTRUCT_TREE_PROBE_DIR=${CMAKE_BINARY_DIR}/native_ui_tree/scratch")
  # The first visible line of the text view on the real NSTextView, with no window on screen: scroll a long text, read
  # the line at the top, read a file again and set the line back, load a shorter file.
  primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_ui_text_scroll_probe>)
  add_test(NAME PrimeStruct_native_ui_appkit_text_scroll COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_native_ui_appkit_text_scroll
                       PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                       ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_ui_text_scroll/unused.png;PRIMESTRUCT_TEXT_SCROLL_PROBE_DIR=${CMAKE_BINARY_DIR}/native_ui_text_scroll/scratch")
  # The Metal 3D viewport underlay on AppKit (4x-MSAA shaded pass + overlay pass + pixel readback).
  primestructWatchedCommand(testCommand 120 $<TARGET_FILE:native_gfx_metal_probe>)
  add_test(NAME PrimeStruct_gfx_viewport_metal COMMAND ${testCommand})
  set_tests_properties(PrimeStruct_gfx_viewport_metal
                       PROPERTIES TIMEOUT 120 RESOURCE_LOCK native_ui_appkit
                       ENVIRONMENT "PRIMESTRUCT_UI_SNAPSHOT=${CMAKE_BINARY_DIR}/native_gfx_metal_probe/unused.png")
  add_test(
    NAME PrimeStruct_gfx_viewport_shader_metal
    COMMAND ${CMAKE_COMMAND}
            -DPRIMEC=$<TARGET_FILE:primec>
            -DBACKEND=metal
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DWORK_DIR=${CMAKE_BINARY_DIR}/gfx_viewport_shader_metal
            -P ${CMAKE_SOURCE_DIR}/cmake/GfxViewportShaderTest.cmake
  )
  set_tests_properties(PrimeStruct_gfx_viewport_shader_metal
                       PROPERTIES TIMEOUT 180 RESOURCE_LOCK native_ui_appkit)
  # The preview's scroll modes (independent, linear, by block, with the cursor): scroll a view, move the
  # cursor, type, and assert where both views end up (docs/guides/PreviewScrollTests.md). One entry per mode.
  foreach(scrollMode independent linear blocks_follow blocks_ends cursor_moves cursor_edits memory)
    add_test(
      NAME PrimeStruct_native_ui_appkit_scroll_${scrollMode}
      COMMAND ${CMAKE_COMMAND}
              -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
              -DBUILD_DIR=${CMAKE_BINARY_DIR}
              -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_appkit_scroll/${scrollMode}
              -DEDITOR_DIR=${appkitEditorDir}
              -DPART=${scrollMode}
              -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiAppKitScrollTest.cmake
    )
    set_tests_properties(PrimeStruct_native_ui_appkit_scroll_${scrollMode}
                         PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                         FIXTURES_REQUIRED native_ui_appkit_editor
                         SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
  endforeach()
  # The same programs compiled to native executables (no VM, no bytecode). One entry per part (TODO-6026): together
  # they took 32 s alone and were killed after 531 s in a loaded gate (the compiled editor is built in only one).
  foreach(compiledAppPart hello handlers preview_pane editor_build editor editor_session bundle)
    # The three editor parts share a directory: editor_build compiles into it, the others run what it built.
    set(compiledAppDir ${compiledAppPart})
    if(compiledAppPart MATCHES "^editor")
      set(compiledAppDir editor)
    endif()
    add_test(
      NAME PrimeStruct_native_ui_compiled_app_${compiledAppPart}
      COMMAND ${CMAKE_COMMAND}
              -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
              -DBUILD_DIR=${CMAKE_BINARY_DIR}
              -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_compiled_app/${compiledAppDir}
              -DPART=${compiledAppPart}
              -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiCompiledAppTest.cmake
    )
    set_tests_properties(PrimeStruct_native_ui_compiled_app_${compiledAppPart}
                         PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                         SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
    if(compiledAppPart STREQUAL "editor_build")
      set_tests_properties(PrimeStruct_native_ui_compiled_app_editor_build
                           PROPERTIES FIXTURES_SETUP native_ui_compiled_editor)
    elseif(compiledAppPart MATCHES "^(editor|editor_session)$")
      set_tests_properties(PrimeStruct_native_ui_compiled_app_${compiledAppPart}
                           PROPERTIES FIXTURES_REQUIRED native_ui_compiled_editor)
    endif()
  endforeach()
endif()
# The launch guard (TODO-5603): hello_window and PrimeScroll, built natively, may load only a few images more than
# a plain AppKit program (cmake/NativeUiStartupGuardTest.cmake). Snapshot mode: nothing shows on screen.
foreach(guardApp hello editor)
  add_test(
    NAME PrimeStruct_native_ui_startup_guard_${guardApp}
    COMMAND ${CMAKE_COMMAND}
            -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
            -DBUILD_DIR=${CMAKE_BINARY_DIR}
            -DWORK_DIR=${CMAKE_BINARY_DIR}/native_ui_startup_guard/${guardApp}
            -DAPP=${guardApp}
            -DGUARD_ENABLED=$<AND:$<BOOL:${PRIMESTRUCT_BUILD_NATIVE_UI}>,$<BOOL:${APPLE}>>
            -P ${CMAKE_SOURCE_DIR}/cmake/NativeUiStartupGuardTest.cmake
  )
  set_tests_properties(PrimeStruct_native_ui_startup_guard_${guardApp}
                       PROPERTIES TIMEOUT 600 RESOURCE_LOCK native_ui_appkit
                       SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")
endforeach()

# The reference editor of the launch-time harness: builds with clang++ and writes its phase marks in
# snapshot mode (cmake/LaunchBenchReferenceEditorTest.cmake). Nothing shows on screen; times are not checked.
add_test(
  NAME PrimeStruct_launch_bench_reference_editor
  COMMAND ${CMAKE_COMMAND}
          -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
          -DWORK_DIR=${CMAKE_BINARY_DIR}/launch_bench_reference_editor
          -DGUARD_ENABLED=$<AND:$<BOOL:${PRIMESTRUCT_BUILD_NATIVE_UI}>,$<BOOL:${APPLE}>>
          -P ${CMAKE_SOURCE_DIR}/cmake/LaunchBenchReferenceEditorTest.cmake
)
set_tests_properties(PrimeStruct_launch_bench_reference_editor
                     PROPERTIES TIMEOUT 300 RESOURCE_LOCK native_ui_appkit
                     SKIP_REGULAR_EXPRESSION "PRIMESTRUCT_UI_SKIPPED")

# Headless /std/gfx Viewport + Canvas.placeViewport end-to-end optexe test (embeds in-memory PNG in SVG snapshot).
add_test(
  NAME PrimeStruct_gfx_viewport_headless
  COMMAND ${CMAKE_COMMAND}
          -DPRIMEC=$<TARGET_FILE:primec>
          -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
          -DBUILD_DIR=${CMAKE_BINARY_DIR}
          -DWORK_DIR=${CMAKE_BINARY_DIR}/gfx_viewport_headless
          -P ${CMAKE_SOURCE_DIR}/cmake/GfxViewportHeadlessTest.cmake
)
set_tests_properties(PrimeStruct_gfx_viewport_headless PROPERTIES TIMEOUT 180)

# Headless /std/gfx custom [shader(vertex)] / [shader(fragment)] + Texture.sample end-to-end optexe test.
add_test(
  NAME PrimeStruct_gfx_viewport_shader_headless
  COMMAND ${CMAKE_COMMAND}
          -DPRIMEC=$<TARGET_FILE:primec>
          -DBACKEND=headless
          -DSOURCE_DIR=${CMAKE_SOURCE_DIR}
          -DBUILD_DIR=${CMAKE_BINARY_DIR}
          -DWORK_DIR=${CMAKE_BINARY_DIR}/gfx_viewport_shader_headless
          -P ${CMAKE_SOURCE_DIR}/cmake/GfxViewportShaderTest.cmake
)
set_tests_properties(PrimeStruct_gfx_viewport_shader_headless PROPERTIES TIMEOUT 180)

# Pure VM --test execution of [shader(vertex)] / [shader(fragment)] + Texture.sample(Uv{...}).
add_test(
  NAME PrimeStruct_gfx_viewport_shader_vm
  COMMAND $<TARGET_FILE:primec> --test ${CMAKE_SOURCE_DIR}/tests/fixtures/gfx/shader_vm_test.prime
)
set_tests_properties(PrimeStruct_gfx_viewport_shader_vm
                     PROPERTIES TIMEOUT 120
                     ENVIRONMENT "PRIMESTRUCT_STDLIB=${CMAKE_SOURCE_DIR}/stdlib")

