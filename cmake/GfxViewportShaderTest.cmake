# Compiles tests/fixtures/gfx/viewport_shader_smoke.prime with --emit=optexe and links it against
# either the headless CPU rasterizer (BACKEND=headless) or Apple Metal GPU (BACKEND=metal).

file(REMOVE_RECURSE "${WORK_DIR}")
file(MAKE_DIRECTORY "${WORK_DIR}")

set(exe "${WORK_DIR}/viewport_shader_smoke_${BACKEND}")
set(source "${SOURCE_DIR}/tests/fixtures/gfx/viewport_shader_smoke.prime")
set(ENV{PRIMESTRUCT_STDLIB} "${SOURCE_DIR}/stdlib")

if(BACKEND STREQUAL "metal")
  set(linkArgs
    --link-arg "-I${SOURCE_DIR}/runtime/gfx/include"
    --link-arg "-I${SOURCE_DIR}/runtime/ui/include"
    --link-arg "${BUILD_DIR}/libprimec_gfx_metal_lib.a"
    --link-arg "${BUILD_DIR}/libprimec_ui_appkit_lib.a"
    --link-arg "${BUILD_DIR}/libprimec_ui_highlight_lib.a"
    --link-arg "-framework" --link-arg "Metal"
    --link-arg "-framework" --link-arg "QuartzCore"
    --link-arg "-framework" --link-arg "AppKit"
    --link-arg "-framework" --link-arg "CoreGraphics"
    --link-arg "-framework" --link-arg "ImageIO")
else()
  set(linkArgs
    --link-arg "-I${SOURCE_DIR}/runtime/gfx/include"
    --link-arg "-I${SOURCE_DIR}/runtime/ui/include"
    --link-arg "${BUILD_DIR}/libprimec_gfx_headless_lib.a"
    --link-arg "${BUILD_DIR}/libprimec_ui_headless_lib.a"
    --link-arg "${BUILD_DIR}/libprimec_ui_highlight_lib.a"
    --link-arg "-lz")
endif()

execute_process(
  COMMAND "${PRIMEC}"
          --emit=optexe
          -o "${exe}"
          "${source}"
          ${linkArgs}
  RESULT_VARIABLE compileResult
  OUTPUT_VARIABLE compileOut
  ERROR_VARIABLE compileErr
)
if(NOT compileResult EQUAL 0)
  message(FATAL_ERROR "Failed to compile viewport_shader_smoke.prime for ${BACKEND} (${compileResult}):\n${compileOut}\n${compileErr}")
endif()

set(ENV{PRIMESTRUCT_UI_SNAPSHOT} "${WORK_DIR}/snapshot.png")
set(ENV{PS_UI_CANVAS_SNAPSHOTS} "${WORK_DIR}")
set(ENV{PS_UI_CANVAS_SCRIPT} "snap:shader;quit")
execute_process(
  COMMAND "${exe}"
  RESULT_VARIABLE runResult
  OUTPUT_VARIABLE runOut
  ERROR_VARIABLE runErr
)
if(NOT runResult EQUAL 0)
  message(FATAL_ERROR "viewport_shader_smoke (${BACKEND}) exited with ${runResult}:\n${runOut}\n${runErr}")
endif()
