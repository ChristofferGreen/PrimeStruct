# Compiles tests/fixtures/gfx/viewport_headless_smoke.prime with --emit=optexe, links it against
# primec_gfx_headless_lib + primec_ui_headless_lib, runs it with PS_UI_CANVAS_SCRIPT="snap:viewport;quit",
# and verifies the generated viewport.svg embeds an in-memory PNG data URI.

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")

set(exe "${WORK_DIR}/viewport_headless_smoke")
set(source "${SOURCE_DIR}/tests/fixtures/gfx/viewport_headless_smoke.prime")

set(ENV{PRIMESTRUCT_STDLIB} "${SOURCE_DIR}/stdlib")
execute_process(
  COMMAND "${PRIMEC}"
          --emit=optexe
          -o "${exe}"
          "${source}"
          --link-arg "-I${SOURCE_DIR}/runtime/gfx/include"
          --link-arg "${BUILD_DIR}/libprimec_gfx_headless_lib.a"
          --link-arg "${BUILD_DIR}/libprimec_ui_headless_lib.a"
          --link-arg "${BUILD_DIR}/libprimec_ui_highlight_lib.a"
          --link-arg "-lz"
  RESULT_VARIABLE compileResult
  OUTPUT_VARIABLE compileOut
  ERROR_VARIABLE compileErr
)
if(NOT compileResult EQUAL 0)
  message(FATAL_ERROR "Failed to compile viewport_headless_smoke.prime (${compileResult}):\n${compileOut}\n${compileErr}")
endif()

set(ENV{PS_UI_CANVAS_SNAPSHOTS} "${WORK_DIR}")
set(ENV{PS_UI_CANVAS_SCRIPT} "snap:viewport;quit")
execute_process(
  COMMAND "${exe}"
  RESULT_VARIABLE runResult
  OUTPUT_VARIABLE runOut
  ERROR_VARIABLE runErr
)
if(NOT runResult EQUAL 0)
  message(FATAL_ERROR "viewport_headless_smoke exited with ${runResult}:\n${runOut}\n${runErr}")
endif()

set(svgPath "${WORK_DIR}/viewport.svg")
if(NOT EXISTS "${svgPath}")
  message(FATAL_ERROR "Expected SVG snapshot at ${svgPath}")
endif()
file(READ "${svgPath}" svgText)
string(FIND "${svgText}" "data:image/png;base64," idx)
if(idx EQUAL -1)
  message(FATAL_ERROR "SVG snapshot missing embedded PNG data URI:\n${svgText}")
endif()
