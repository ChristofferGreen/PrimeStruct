primestructUseComponentIncludeDirs()

# Native UI (TODO-5528, docs/architecture/NativeUiPlan.md): the C ABI header lives in
# runtime/ui/include/primec/ui; this library holds the headless backend that implements
# it in memory and the bindings that expose every ABI function to a
# ScriptEngine under its [host] name. Platform backends come later.
add_library(primec_ui_bindings_lib ${CMAKE_CURRENT_SOURCE_DIR}/src/NativeUiBindings.cpp)
target_include_directories(primec_ui_bindings_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_ui_bindings_lib PUBLIC primec_embed_runtime_lib)
primestructEnableWarnings(primec_ui_bindings_lib)

# Syntax highlighting lexers; the backends implement
# ps_ui_text_view_highlight with them on top of the public style calls.
# Text helpers every UI backend shares: syntax highlighting and the markdown preview's HTML.
add_library(primec_ui_highlight_lib STATIC ${CMAKE_CURRENT_SOURCE_DIR}/src/SyntaxHighlight.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/Markdown.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/FolderTree.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/ProjectEntry.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/MarkdownEdit.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/MarkdownPatch.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/MarkdownTable.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/ScriptProcess.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/ProcessHost.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/ProcessProgram.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/TerminalAnsi.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/TerminalScreen.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/TerminalLink.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/LspProtocol.cpp ${CMAKE_CURRENT_SOURCE_DIR}/src/LspClient.cpp)
# Where a program a UI backend starts by name is found in a development tree (runtime/ui/include/primec/ui/ProcessProgram.h).
target_compile_definitions(primec_ui_highlight_lib PRIVATE PRIMESTRUCT_PROCESS_BUILD_DIR="${CMAKE_BINARY_DIR}")
target_include_directories(primec_ui_highlight_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_ui_highlight_lib PUBLIC ${CMAKE_DL_LIBS})
primestructEnableWarnings(primec_ui_highlight_lib)

add_library(primec_ui_headless_lib ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadless.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessControl.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessControls.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessTabs.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessToolbar.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessScript.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessTree.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessDisplay.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessProcess.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessInput.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessTerminal.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessTextSearch.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessCanvas.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessMisc.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessAudio.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessHttp.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessLsp.cpp
                                  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeUiHeadlessButtonExt.cpp)
target_include_directories(primec_ui_headless_lib PUBLIC
  ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_ui_headless_lib PUBLIC primec_ui_highlight_lib)
primestructEnableWarnings(primec_ui_headless_lib)

# Bindings plus the headless backend: what tests and the headless runner link.
add_library(primec_ui_lib INTERFACE)
target_link_libraries(primec_ui_lib INTERFACE primec_ui_bindings_lib primec_ui_headless_lib)

# macOS AppKit backend and the `primestruct_app` runners (TODO-5531). Off by
# default elsewhere, so non-Apple hosts never see Objective-C++.
if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  # Run (docs/architecture/NativeUiPlan.md section 18) starts PrimeScriptRunner (the `primestruct_app` development runner in its
  # `--script-host` mode) as a child process; the loader falls back to the build tree's copy, so tests find it without a
  # bundle.
  target_compile_definitions(primec_ui_highlight_lib PRIVATE
    PRIMESTRUCT_SCRIPT_RUNNER_BUILD_PATH="${CMAKE_BINARY_DIR}/primestruct_app")
  set(PRIMESTRUCT_UI_APPKIT_SOURCES
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKit.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitButtonExt.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitControls.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitDatePicker.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitDialogs.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitDisplay.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitFolderWatch.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitHost.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitInput.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitLists.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitLsp.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitMemoryReport.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitMenus.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitPreview.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitPreviewPage.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitSnapshot.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTabs.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTerminal.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTerminalView.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitText.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTextDiagnostics.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTextFields.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTextSearch.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitTree.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitWindows.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitCanvas.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitCanvasMisc.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitAudio.mm
      ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit/NativeUiAppKitMedia.mm)
  # The canvas, audio and HTTP sections (PS_UI_FEATURE_CANVAS, _AUDIO, _HTTP) use these besides AppKit.
  set(PRIMESTRUCT_UI_APPKIT_MEDIA_FRAMEWORKS "-framework AVFoundation" "-framework CoreMedia" "-framework MediaToolbox"
      "-framework AudioToolbox" "-framework Accelerate" "-framework QuartzCore")
  add_library(primec_ui_appkit_lib STATIC ${PRIMESTRUCT_UI_APPKIT_SOURCES})
  set_target_properties(primec_ui_appkit_lib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_compile_options(primec_ui_appkit_lib PRIVATE -fobjc-arc)
  target_include_directories(primec_ui_appkit_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  target_link_libraries(primec_ui_appkit_lib PUBLIC primec_ui_highlight_lib "-framework AppKit" "-framework Foundation"
                        "-framework CoreServices" "-framework UniformTypeIdentifiers"
                        ${PRIMESTRUCT_UI_APPKIT_MEDIA_FRAMEWORKS})

  # The same backend as a dynamic library, for programs compiled by `primec --emit=native` (which has no
  # linker): the executable loads it and binds its `ps_ui_*` host functions at launch.
  # The OS functions (`ps_os_*`, such as `makeDirectories`) are part of the dylib, as a compiled program binds them by
  # name from the one library it loads.
  add_library(primec_ui_appkit_dylib SHARED ${PRIMESTRUCT_UI_APPKIT_SOURCES}
                                            ${CMAKE_SOURCE_DIR}/stdlib/std/os/os_posix.cpp)
  set_target_properties(primec_ui_appkit_dylib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON
                                                          OUTPUT_NAME ps_ui_appkit)
  target_compile_options(primec_ui_appkit_dylib PRIVATE -fobjc-arc)
  target_include_directories(primec_ui_appkit_dylib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  target_link_libraries(primec_ui_appkit_dylib PRIVATE primec_ui_highlight_lib "-framework AppKit"
                                                       "-framework Foundation" "-framework CoreServices" "-framework UniformTypeIdentifiers"
                                                       ${PRIMESTRUCT_UI_APPKIT_MEDIA_FRAMEWORKS})

  # Development runner: compiles .prime at launch, or runs .psir bytecode.
  add_executable(primestruct_app ${CMAKE_SOURCE_DIR}/tools/primestruct_app/main.cpp)
  target_link_libraries(primestruct_app PRIVATE primec_ui_bindings_lib primec_ui_appkit_lib primec_embed_lib)
  # The folder watch of the AppKit backend (TODO-6334) against the real FSEvents, with no window
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/folder_watch_probe.cpp, PrimeStruct_native_ui_appkit_folder_watch).
  add_executable(native_ui_folder_watch_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/folder_watch_probe.cpp)
  target_link_libraries(native_ui_folder_watch_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_folder_watch_probe PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  primestructEnableWarnings(native_ui_folder_watch_probe)
  # The child processes of the AppKit backend (TODO-6382) against real programs, with no window
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/process_probe.cpp, PrimeStruct_native_ui_appkit_process).
  add_executable(native_ui_process_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/process_probe.cpp)
  target_link_libraries(native_ui_process_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_process_probe PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  primestructEnableWarnings(native_ui_process_probe)
  # The Open panel in a snapshot run (no answer cancels, an answer is returned), with no window
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/open_panel_probe.cpp, PrimeStruct_native_ui_appkit_open_panel).
  add_executable(native_ui_open_panel_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/open_panel_probe.cpp)
  target_link_libraries(native_ui_open_panel_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_open_panel_probe PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  primestructEnableWarnings(native_ui_open_panel_probe)
  # The folder tree of the AppKit backend (TODO-6341) against the real NSOutlineView, with no window on screen
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/tree_probe.cpp, PrimeStruct_native_ui_appkit_tree).
  add_executable(native_ui_tree_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/tree_probe.cpp)
  target_link_libraries(native_ui_tree_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_tree_probe PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS} ${CMAKE_CURRENT_SOURCE_DIR}/src/appkit)
  primestructEnableWarnings(native_ui_tree_probe)
  # The first visible line of the AppKit text view against the real NSTextView, with no window on screen
  # (${CMAKE_SOURCE_DIR}/tests/fixtures/ui/text_scroll_probe.cpp, PrimeStruct_native_ui_appkit_text_scroll).
  add_executable(native_ui_text_scroll_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/ui/text_scroll_probe.cpp)
  target_link_libraries(native_ui_text_scroll_probe PRIVATE primec_ui_appkit_lib)
  target_include_directories(native_ui_text_scroll_probe PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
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

