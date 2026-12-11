# CTest driver for the preview scroll modes on the AppKit backend: runs the editor in snapshot mode on a markdown
# note with its preview on, scrolls a view or moves the cursor or types, and asserts where both views ended up from
# the report the harness writes (PRIMESTRUCT_UI_REPORT: text_line, text_fraction, caret_line, text_lines, web_line,
# web_y, web_max). docs/guides/PreviewScrollTests.md lists the scenarios and what stays a by-hand test.
#
#   cmake -DSOURCE_DIR=<repo> -DBUILD_DIR=<build> -DWORK_DIR=<scratch> [-DEDITOR_DIR=<dir>] [-DPART=<mode>]
#         -P NativeUiAppKitScrollTest.cmake
#
# PART runs the scenarios of one mode (independent, linear, blocks, cursor), or half of the two modes that have
# seven and six of them (blocks_follow and blocks_ends, cursor_moves and cursor_edits), one CTest entry each
# (PrimeStruct_native_ui_appkit_scroll_<part>), so each entry is at most four launches of the editor and stays short
# on a loaded machine (TODO-6026); PART memory checks the memory report of a preview run (it is not part of all);
# the default, all, runs them all. EDITOR_DIR names a directory with the editor already bundled (EditorSmoke.app, built once by the
# PrimeStruct_native_ui_appkit_editor_bundle fixture of NativeUiAppKitSmokeTest.cmake); without it the driver bundles
# its own copy.
foreach(var SOURCE_DIR BUILD_DIR WORK_DIR)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "NativeUiAppKitScrollTest: ${var} is required")
  endif()
endforeach()
if(NOT DEFINED PART)
  set(PART all)
endif()
if(NOT PART MATCHES "^(all|independent|linear|blocks|blocks_follow|blocks_ends|cursor|cursor_moves|cursor_edits|memory)$")
  message(FATAL_ERROR "NativeUiAppKitScrollTest: unknown PART '${PART}' (one of: all independent linear blocks blocks_follow blocks_ends cursor cursor_moves cursor_edits memory)")
endif()

include("${CMAKE_CURRENT_LIST_DIR}/NativeUiTestGuards.cmake")
if(PRIMESTRUCT_UI_SKIP)
  return()
endif()

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")
if(DEFINED EDITOR_DIR AND EXISTS "${EDITOR_DIR}/EditorSmoke.app/Contents/MacOS/EditorSmoke")
  set(EditorExe "${EDITOR_DIR}/EditorSmoke.app/Contents/MacOS/EditorSmoke")
else()
  # This test does not look at the bundle's document types: leave them out, so the bundle cannot become the handler
  # of the user's files in Launch Services.
  set(ENV{PS_NO_DOCUMENT_TYPES} "1")
  execute_process(
    COMMAND bash "${SOURCE_DIR}/scripts/packaging/bundle_macos_app.sh"
            "${SOURCE_DIR}/examples/apps/text_editor/main.prime" ScrollSmoke "${WORK_DIR}" "${BUILD_DIR}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "editor bundle failed (${rc}): ${out}${err}")
  endif()
  set(EditorExe "${WORK_DIR}/ScrollSmoke.app/Contents/MacOS/ScrollSmoke")
endif()

set(Long "${SOURCE_DIR}/tests/fixtures/ui/screenshot/preview_long.md")
set(Uneven "${SOURCE_DIR}/tests/fixtures/ui/screenshot/preview_uneven.md")
set(Failures "")

# Runs one scenario and leaves the report's values in report_<key> variables.
#   run(<name> <mode> <note> [SCROLL <spec>] [CARET <line>] [TYPE <text>] [AFTER_SCROLL] [OPEN_ON_LOAD])
function(run name mode note)
  cmake_parse_arguments(ARG "AFTER_SCROLL;OPEN_ON_LOAD" "SCROLL;CARET;TYPE" "" ${ARGN})
  set(report "${WORK_DIR}/${name}.txt")
  set(ENV{PRIMESTRUCT_UI_SNAPSHOT} "${WORK_DIR}/${name}.png")
  set(ENV{PRIMESTRUCT_UI_REPORT} "${report}")
  set(ENV{PRIMESTRUCT_UI_OPEN} "${note}")
  set(ENV{PRIMESTRUCT_UI_COMMANDS} "1000008")
  set(ENV{PRIMESTRUCT_UI_PREFS} "scrollMode=${mode},restoreSession=0")
  foreach(var SCROLL CARET TYPE)
    if(DEFINED ARG_${var})
      set(ENV{PRIMESTRUCT_UI_${var}} "${ARG_${var}}")
    else()
      unset(ENV{PRIMESTRUCT_UI_${var}})
    endif()
  endforeach()
  if(DEFINED ARG_TYPE)
    set(ENV{PRIMESTRUCT_UI_TYPE} "${ARG_TYPE}")
  endif()
  if(ARG_OPEN_ON_LOAD)
    set(ENV{PRIMESTRUCT_UI_OPEN_ON_LOAD} "1")
  else()
    unset(ENV{PRIMESTRUCT_UI_OPEN_ON_LOAD})
  endif()
  if(ARG_AFTER_SCROLL)
    set(ENV{PRIMESTRUCT_UI_TYPE_AFTER_SCROLL} "1")
  else()
    unset(ENV{PRIMESTRUCT_UI_TYPE_AFTER_SCROLL})
  endif()
  execute_process(
    COMMAND "${EditorExe}"
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL 0 OR NOT EXISTS "${report}")
    message(FATAL_ERROR "scenario ${name}: run exited with '${rc}' and no report: ${out}${err}")
  endif()
  file(STRINGS "${report}" lines)
  set(shown "")
  foreach(line IN LISTS lines)
    if(line MATCHES "^([a-z_]+)=(.*)$")
      set(report_${CMAKE_MATCH_1} "${CMAKE_MATCH_2}" PARENT_SCOPE)
      string(APPEND shown " ${CMAKE_MATCH_1}=${CMAKE_MATCH_2}")
    endif()
  endforeach()
  message(STATUS "${name} (mode ${mode}):${shown}")
endfunction()

# expect(<name> <expression python>) evaluates a Python expression over the report's numbers.
function(expect name what expression)
  set(prelude "")
  foreach(key mode web_navigations text_line text_fraction caret_line text_lines web_line web_y web_max)
    string(APPEND prelude "${key}=float('${report_${key}}');")
  endforeach()
  execute_process(
    COMMAND python3 -I -c "${prelude}\nimport sys\nsys.exit(0 if (${expression}) else 1)"
    RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    set(Failures "${Failures}\n  ${name}: ${what}  [${expression}]" PARENT_SCOPE)
  endif()
endfunction()

# Modes: 0 independent, 1 linear, 2 by block, 3 with the cursor.

# Independent: scrolling one view leaves the other where it was.
if(PART MATCHES "^(all|independent)$")
run(off_text 0 "${Long}" SCROLL text:0.5)
expect(off_text "the source scrolled" "text_line > 40")
expect(off_text "the page stayed" "web_y == 0")
run(off_page 0 "${Long}" SCROLL preview:0.5)
expect(off_page "the page scrolled" "web_y > 100")
expect(off_page "the source stayed" "text_line < 1")
# ... and a reload after typing keeps an independent page where it was.
run(off_page_type 0 "${Long}" SCROLL preview:0.5 CARET 20 TYPE x AFTER_SCROLL)
expect(off_page_type "the page is still scrolled after the reload" "web_y > 100")
expect(off_page_type "the edit changed the page in place, without a new navigation" "web_navigations == 1")
# ... and a note opened while the first page is still loading waits for that load and patches it (no second navigation).
run(off_open_on_load 0 "${Long}" OPEN_ON_LOAD)
expect(off_open_on_load "the note opened during the first load made no second navigation" "web_navigations == 1")
expect(off_open_on_load "the page shows the opened note" "web_max > 1000")
endif()

# Linear: the same fraction of what each can scroll.
if(PART MATCHES "^(all|linear)$")
run(linear_text 1 "${Long}" SCROLL text:0.5)
expect(linear_text "the source is halfway" "abs(text_fraction - 0.5) < 0.02")
expect(linear_text "the page is at the same fraction" "web_max > 0 and abs(web_y / web_max - text_fraction) < 0.03")
run(linear_page 1 "${Long}" SCROLL preview:0.5)
expect(linear_page "the page is halfway" "web_max > 0 and abs(web_y / web_max - 0.5) < 0.02")
expect(linear_page "the source is at the same fraction" "abs(text_fraction - web_y / web_max) < 0.03")
run(linear_type 1 "${Long}" SCROLL text:0.5 CARET 100 TYPE x AFTER_SCROLL)
expect(linear_type "after the reload the page is back at the source's fraction"
       "web_max > 0 and abs(web_y / web_max - text_fraction) < 0.06 and text_fraction > 0.3 and text_fraction < 0.7")
expect(linear_type "the edit changed the page in place, without a new navigation" "web_navigations == 1")
endif()

# By block: the same source line.
if(PART MATCHES "^(all|blocks|blocks_follow)$")
run(blocks_text 2 "${Long}" SCROLL text:0.5)
expect(blocks_text "the source scrolled" "text_line > 40")
expect(blocks_text "the page is at the same line" "abs(web_line - text_line) < 3")
run(blocks_page 2 "${Long}" SCROLL preview:0.33)
expect(blocks_page "the page scrolled" "web_y > 100")
expect(blocks_page "the source is at the same line" "text_line > 20 and abs(web_line - text_line) < 3")
run(blocks_uneven_text 2 "${Uneven}" SCROLL text:0.5)
expect(blocks_uneven_text "the page is at the same line in a page of tall blocks" "text_line > 20 and abs(web_line - text_line) < 4")
run(blocks_uneven_page 2 "${Uneven}" SCROLL preview:0.5)
expect(blocks_uneven_page "the source is at the same line in a page of tall blocks" "text_line > 20 and abs(web_line - text_line) < 4")
endif()
if(PART MATCHES "^(all|blocks|blocks_ends)$")
run(blocks_text_end 2 "${Long}" SCROLL text:1)
expect(blocks_text_end "the end of the source is the end of the page" "web_max > 0 and web_max - web_y < 2")
run(blocks_page_end 2 "${Long}" SCROLL preview:1)
expect(blocks_page_end "the end of the page is the end of the source" "text_fraction > 0.99")
run(blocks_type 2 "${Long}" SCROLL text:0.5 CARET 100 TYPE x AFTER_SCROLL)
expect(blocks_type "after the reload the page is back at the source's line (not at the top or the end)"
       "text_line > 60 and text_line < 150 and web_y > 100 and web_max - web_y > 100 and abs(web_line - text_line) < 4")
expect(blocks_type "the edit changed the page in place, without a new navigation" "web_navigations == 1")
endif()

# With the cursor: the page follows the cursor; scrolling a view alone moves nothing.
if(PART MATCHES "^(all|cursor|cursor_moves)$")
run(cursor_caret 3 "${Long}" CARET 150)
expect(cursor_caret "the cursor is on line 150" "caret_line == 150")
expect(cursor_caret "the page shows the cursor's line" "web_y > 100 and web_line <= 150 and 150 - web_line < 60")
expect(cursor_caret "the source did not move" "text_line < 1")
run(cursor_text 3 "${Long}" SCROLL text:0.5)
expect(cursor_text "scrolling the source leaves the page" "web_y == 0")
run(cursor_page 3 "${Long}" SCROLL preview:0.5)
expect(cursor_page "scrolling the page leaves the source" "text_line < 1 and web_y > 100")
endif()
if(PART MATCHES "^(all|cursor|cursor_edits)$")
run(cursor_type 3 "${Long}" CARET 150 TYPE x)
expect(cursor_type "an edit does not send the page to the top" "web_y > 100 and web_line <= 151 and 151 - web_line < 60")
expect(cursor_type "the source's top line is believable" "text_line > 100 and text_line < 200")
run(cursor_uneven 3 "${Uneven}" CARET 100)
expect(cursor_uneven "the page shows the cursor's line in a page of tall blocks" "web_y > 100 and web_line <= 100")
endif()

# The memory report (PRIMESTRUCT_UI_MEMORY_REPORT): a run with the preview on writes the app's footprint and the web
# content process's, once after the page loaded and once after two scripted refreshes. The numbers are not compared with
# anything: only that both fields are there and are numbers.
if(PART STREQUAL "memory")
  set(report "${WORK_DIR}/memory.txt")
  set(ENV{PRIMESTRUCT_UI_SNAPSHOT} "${WORK_DIR}/memory.png")
  set(ENV{PRIMESTRUCT_UI_MEMORY_REPORT} "${report}")
  set(ENV{PRIMESTRUCT_UI_REPORT} "${WORK_DIR}/memory_pages.txt")
  set(ENV{PRIMESTRUCT_UI_MEMORY_REFRESHES} "1,2")
  set(ENV{PRIMESTRUCT_UI_OPEN} "${Long}")
  set(ENV{PRIMESTRUCT_UI_COMMANDS} "1000008")
  set(ENV{PRIMESTRUCT_UI_PREFS} "restoreSession=0")
  execute_process(COMMAND "${EditorExe}" RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL 0 OR NOT EXISTS "${report}")
    message(FATAL_ERROR "memory report run exited with '${rc}' and no report: ${out}${err}")
  endif()
  file(READ "${report}" text)
  foreach(field app_footprint web_footprint sample.loaded.app sample.loaded.web0 sample.refreshes_1.web0
          sample.refreshes_2.web0 sample.after_picture.app)
    string(REGEX MATCH "(^|\n)${field}=([0-9]+)\n" found "${text}")
    if(found STREQUAL "")
      set(Failures "${Failures}\n  the report has no number for ${field}")
    endif()
  endforeach()
  # Two scripted refreshes changed the page in place: the delegate saw the one navigation of the first load.
  file(READ "${WORK_DIR}/memory_pages.txt" pages)
  string(REGEX MATCH "(^|\n)web_navigations=([0-9]+)\n" navigations "${pages}")
  if(NOT CMAKE_MATCH_2 STREQUAL "1")
    set(Failures "${Failures}\n  the refreshes were not in place: web_navigations=${CMAKE_MATCH_2} (expected 1)")
  endif()
  if(Failures STREQUAL "")
    message(STATUS "memory report written with both footprints")
  endif()
endif()

if(NOT Failures STREQUAL "")
  message(FATAL_ERROR "preview scroll scenarios failed:${Failures}")
endif()
message(STATUS "preview scroll scenarios passed")
