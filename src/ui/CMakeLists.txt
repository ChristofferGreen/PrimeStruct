# Native UI (TODO-5528, docs/NativeUiPlan.md): the C ABI header lives in
# include/primec/ui; this library holds the headless backend that implements
# it in memory and the bindings that expose every ABI function to a
# ScriptEngine under its [host] name. Platform backends come later.
add_library(primec_ui_bindings_lib ${CMAKE_CURRENT_SOURCE_DIR}/NativeUiBindings.cpp)
target_include_directories(primec_ui_bindings_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ui_bindings_lib PUBLIC primec_embed_runtime_lib)
primestructEnableWarnings(primec_ui_bindings_lib)

# Syntax highlighting lexers; the backends implement
# ps_ui_text_view_highlight with them on top of the public style calls.
# Text helpers every UI backend shares: syntax highlighting and the markdown preview's HTML.
add_library(primec_ui_highlight_lib STATIC ${CMAKE_CURRENT_SOURCE_DIR}/SyntaxHighlight.cpp ${CMAKE_CURRENT_SOURCE_DIR}/Markdown.cpp ${CMAKE_CURRENT_SOURCE_DIR}/FolderTree.cpp ${CMAKE_CURRENT_SOURCE_DIR}/ProjectEntry.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/MarkdownEdit.cpp ${CMAKE_CURRENT_SOURCE_DIR}/MarkdownPatch.cpp ${CMAKE_CURRENT_SOURCE_DIR}/MarkdownTable.cpp ${CMAKE_CURRENT_SOURCE_DIR}/ScriptProcess.cpp ${CMAKE_CURRENT_SOURCE_DIR}/ProcessHost.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/ProcessProgram.cpp)
# Where a program a UI backend starts by name is found in a development tree (include/primec/ui/ProcessProgram.h).
target_compile_definitions(primec_ui_highlight_lib PRIVATE PRIMESTRUCT_PROCESS_BUILD_DIR="${CMAKE_BINARY_DIR}")
target_include_directories(primec_ui_highlight_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ui_highlight_lib PUBLIC ${CMAKE_DL_LIBS})
primestructEnableWarnings(primec_ui_highlight_lib)

add_library(primec_ui_headless_lib ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadless.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessControl.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessControls.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessToolbar.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessScript.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessTree.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessDisplay.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessProcess.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/headless/NativeUiHeadlessInput.cpp)
target_include_directories(primec_ui_headless_lib PUBLIC
  $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(primec_ui_headless_lib PUBLIC primec_ui_highlight_lib)
primestructEnableWarnings(primec_ui_headless_lib)

# Bindings plus the headless backend: what tests and the headless runner link.
add_library(primec_ui_lib INTERFACE)
target_link_libraries(primec_ui_lib INTERFACE primec_ui_bindings_lib primec_ui_headless_lib)

# macOS AppKit backend and the `primestruct_app` runners (TODO-5531). Off by
# default elsewhere, so non-Apple hosts never see Objective-C++.
if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  # Run (docs/NativeUiPlan.md section 18) starts PrimeScriptRunner (the `primestruct_app` development runner in its
  # `--script-host` mode) as a child process; the loader falls back to the build tree's copy, so tests find it without a
  # bundle.
  target_compile_definitions(primec_ui_highlight_lib PRIVATE
    PRIMESTRUCT_SCRIPT_RUNNER_BUILD_PATH="${CMAKE_BINARY_DIR}/primestruct_app")
  set(PRIMESTRUCT_UI_APPKIT_SOURCES
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKit.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitControls.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitDialogs.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitDisplay.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitFolderWatch.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitHost.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitInput.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitLists.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitMemoryReport.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitMenus.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitPreview.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitPreviewPage.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitSnapshot.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitText.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitTextFields.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitTree.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/appkit/NativeUiAppKitWindows.mm)
  add_library(primec_ui_appkit_lib STATIC ${PRIMESTRUCT_UI_APPKIT_SOURCES})
  set_target_properties(primec_ui_appkit_lib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_compile_options(primec_ui_appkit_lib PRIVATE -fobjc-arc)
  target_include_directories(primec_ui_appkit_lib PUBLIC ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(primec_ui_appkit_lib PUBLIC primec_ui_highlight_lib "-framework AppKit" "-framework Foundation"
                        "-framework CoreServices" "-framework UniformTypeIdentifiers")

  # The same backend as a dynamic library, for programs compiled by `primec --emit=native` (which has no
  # linker): the executable loads it and binds its `ps_ui_*` host functions at launch.
  # The OS functions (`ps_os_*`, such as `makeDirectories`) are part of the dylib, as a compiled program binds them by
  # name from the one library it loads.
  add_library(primec_ui_appkit_dylib SHARED ${PRIMESTRUCT_UI_APPKIT_SOURCES}
                                            ${CMAKE_SOURCE_DIR}/stdlib/std/os/os_posix.cpp)
  set_target_properties(primec_ui_appkit_dylib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON
                                                          OUTPUT_NAME ps_ui_appkit)
  target_compile_options(primec_ui_appkit_dylib PRIVATE -fobjc-arc)
  target_include_directories(primec_ui_appkit_dylib PUBLIC ${CMAKE_SOURCE_DIR}/include)
  target_link_libraries(primec_ui_appkit_dylib PRIVATE primec_ui_highlight_lib "-framework AppKit"
                                                       "-framework Foundation" "-framework CoreServices" "-framework UniformTypeIdentifiers")

  # Development runner: compiles .prime at launch, or runs .psir bytecode.
  add_executable(primestruct_app ${CMAKE_SOURCE_DIR}/tools/primestruct_app/main.cpp)
  target_link_libraries(primestruct_app PRIVATE primec_ui_bindings_lib primec_ui_appkit_lib primec_embed_lib)
  # The folder watch of the AppKit backend (TODO-6334) against the real FSEvents, with no window
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/folder_watch_probe.cpp, PrimeStruct_native_ui_appkit_folder_watch).
  add_executable(native_ui_folder_watch_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/folder_watch_probe.cpp)
  target_link_libraries(native_ui_folder_watch_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_folder_watch_probe PRIVATE ${CMAKE_SOURCE_DIR}/include)
  primestructEnableWarnings(native_ui_folder_watch_probe)
  # The child processes of the AppKit backend (TODO-6382) against real programs, with no window
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/process_probe.cpp, PrimeStruct_native_ui_appkit_process).
  add_executable(native_ui_process_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/process_probe.cpp)
  target_link_libraries(native_ui_process_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_process_probe PRIVATE ${CMAKE_SOURCE_DIR}/include)
  primestructEnableWarnings(native_ui_process_probe)
  # The folder tree of the AppKit backend (TODO-6341) against the real NSOutlineView, with no window on screen
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/tree_probe.cpp, PrimeStruct_native_ui_appkit_tree).
  add_executable(native_ui_tree_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/tree_probe.cpp)
  target_link_libraries(native_ui_tree_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_tree_probe PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_CURRENT_SOURCE_DIR}/appkit)
  primestructEnableWarnings(native_ui_tree_probe)
  # The first visible line of the AppKit text view against the real NSTextView, with no window on screen
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/text_scroll_probe.cpp, PrimeStruct_native_ui_appkit_text_scroll).
  add_executable(native_ui_text_scroll_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/text_scroll_probe.cpp)
  target_link_libraries(native_ui_text_scroll_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_text_scroll_probe PRIVATE ${CMAKE_SOURCE_DIR}/include)
  primestructEnableWarnings(native_ui_text_scroll_probe)
  # Bundle runner: bytecode only, no compiler linked.
  add_executable(primestruct_app_runtime ${CMAKE_SOURCE_DIR}/tools/primestruct_app/main.cpp)
  target_compile_definitions(primestruct_app_runtime PRIVATE PRIMESTRUCT_APP_RUNTIME_ONLY)
  target_link_libraries(primestruct_app_runtime PRIVATE primec_ui_bindings_lib primec_ui_appkit_lib
                                                        primec_embed_runtime_lib)
endif()

# Development runner: compiles a program and runs it on the headless native UI
# backend with scripted user actions (see its header comment).
add_executable(native_ui_headless_runner ${CMAKE_SOURCE_DIR}/tools/native_ui_headless_runner/main.cpp)
target_link_libraries(native_ui_headless_runner PRIVATE primec_ui_lib primec_embed_lib)
# The pointer and key options replay entries of tests/fixtures/host_calls/scenario.h.
target_include_directories(native_ui_headless_runner PRIVATE ${CMAKE_SOURCE_DIR})
primestructEnableWarnings(native_ui_headless_runner)

