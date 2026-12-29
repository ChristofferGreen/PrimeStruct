primestructUseComponentIncludeDirs()

add_library(primec_gfx_headless_lib STATIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeGfxHeadless.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeGfxHeadlessPng.cpp
  ${CMAKE_CURRENT_SOURCE_DIR}/src/headless/NativeGfxHeadlessShader.cpp)
target_include_directories(primec_gfx_headless_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
target_link_libraries(primec_gfx_headless_lib PUBLIC primec_ui_headless_lib)
if(APPLE)
  target_link_libraries(primec_gfx_headless_lib PRIVATE z)
  target_compile_definitions(primec_gfx_headless_lib PRIVATE PRIMESTRUCT_GFX_HAS_ZLIB=1)
else()
  find_package(ZLIB)
  if(ZLIB_FOUND)
    target_link_libraries(primec_gfx_headless_lib PRIVATE ZLIB::ZLIB)
    target_compile_definitions(primec_gfx_headless_lib PRIVATE PRIMESTRUCT_GFX_HAS_ZLIB=1)
  endif()
endif()
primestructEnableWarnings(primec_gfx_headless_lib)

if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  add_library(primec_gfx_metal_lib STATIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src/metal/NativeGfxMetal.mm
    ${CMAKE_CURRENT_SOURCE_DIR}/src/metal/NativeGfxMetalShaders.mm)
  set_target_properties(primec_gfx_metal_lib PROPERTIES OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED ON)
  target_compile_options(primec_gfx_metal_lib PRIVATE -fobjc-arc)
  target_include_directories(primec_gfx_metal_lib PUBLIC ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  target_link_libraries(primec_gfx_metal_lib PUBLIC
    primec_ui_appkit_lib
    "-framework Metal"
    "-framework QuartzCore"
    "-framework AppKit"
    "-framework CoreGraphics"
    "-framework ImageIO")
  primestructEnableWarnings(primec_gfx_metal_lib)

  add_executable(native_gfx_metal_probe ${CMAKE_SOURCE_DIR}/tests/fixtures/gfx/viewport_metal_probe.cpp)
  target_link_libraries(native_gfx_metal_probe PRIVATE primec_gfx_metal_lib)
  target_include_directories(native_gfx_metal_probe PRIVATE ${PRIMESTRUCT_PUBLIC_INCLUDE_DIRS})
  primestructEnableWarnings(native_gfx_metal_probe)
endif()
