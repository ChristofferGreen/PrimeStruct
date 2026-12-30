# Generates ${CMAKE_BINARY_DIR}/runtime-manifest.json next to `primec` describing PrimeStruct's
# built-in runtime components (`ui:appkit`, `ui:headless`, `gfx:metal`, `gfx:headless`).
# `primec --runtime=<name>` resolves this file relative to `selfExecutablePath()` so callers do
# not need hardcoded `-I`, `.a`, or `-framework` flags.

function(primestruct_json_escape outVar input)
  string(REPLACE "\\" "\\\\" escaped "${input}")
  string(REPLACE "\"" "\\\"" escaped "${escaped}")
  set(${outVar} "${escaped}" PARENT_SCOPE)
endfunction()

set(_rm_bin_dir "${CMAKE_BINARY_DIR}")
set(_rm_src_dir "${CMAKE_SOURCE_DIR}")
set(_rm_prefix "${CMAKE_STATIC_LIBRARY_PREFIX}")
set(_rm_suffix "${CMAKE_STATIC_LIBRARY_SUFFIX}")
set(_rm_dylib_prefix "${CMAKE_SHARED_LIBRARY_PREFIX}")
set(_rm_dylib_suffix "${CMAKE_SHARED_LIBRARY_SUFFIX}")

primestruct_json_escape(_rm_bin_dir_json "${_rm_bin_dir}")
primestruct_json_escape(_rm_ui_inc_json "${_rm_src_dir}/runtime/ui/include")
primestruct_json_escape(_rm_gfx_inc_json "${_rm_src_dir}/runtime/gfx/include")

primestruct_json_escape(_rm_ui_highlight_lib "${_rm_bin_dir}/${_rm_prefix}primec_ui_highlight_lib${_rm_suffix}")
primestruct_json_escape(_rm_ui_headless_lib "${_rm_bin_dir}/${_rm_prefix}primec_ui_headless_lib${_rm_suffix}")
primestruct_json_escape(_rm_gfx_headless_lib "${_rm_bin_dir}/${_rm_prefix}primec_gfx_headless_lib${_rm_suffix}")

set(_rm_gfx_headless_link_libs "[]")
if(APPLE)
  set(_rm_gfx_headless_link_libs "[\"z\"]")
else()
  find_package(ZLIB QUIET)
  if(ZLIB_FOUND)
    set(_rm_gfx_headless_link_libs "[\"z\"]")
  endif()
endif()

set(_rm_entries "")

if(PRIMESTRUCT_BUILD_NATIVE_UI AND APPLE)
  primestruct_json_escape(_rm_ui_appkit_lib "${_rm_bin_dir}/${_rm_prefix}primec_ui_appkit_lib${_rm_suffix}")
  primestruct_json_escape(_rm_ui_appkit_dylib "${_rm_bin_dir}/${_rm_dylib_prefix}ps_ui_appkit${_rm_dylib_suffix}")
  primestruct_json_escape(_rm_gfx_metal_lib "${_rm_bin_dir}/${_rm_prefix}primec_gfx_metal_lib${_rm_suffix}")

  string(APPEND _rm_entries
"    \"ui:appkit\": {\n"
"      \"include_dirs\": [\"${_rm_ui_inc_json}\"],\n"
"      \"static_libs\": [\"${_rm_ui_appkit_lib}\", \"${_rm_ui_highlight_lib}\"],\n"
"      \"dylib\": \"${_rm_ui_appkit_dylib}\",\n"
"      \"cmake_target\": \"primec_ui_appkit_lib primec_ui_highlight_lib\",\n"
"      \"dylib_cmake_target\": \"primec_ui_appkit_dylib\",\n"
"      \"frameworks\": [\"AppKit\", \"Foundation\", \"CoreServices\", \"UniformTypeIdentifiers\", \"AVFoundation\", \"CoreMedia\", \"MediaToolbox\", \"AudioToolbox\", \"Accelerate\", \"QuartzCore\"],\n"
"      \"link_libs\": [],\n"
"      \"requires\": []\n"
"    },\n"
"    \"gfx:metal\": {\n"
"      \"include_dirs\": [\"${_rm_gfx_inc_json}\"],\n"
"      \"static_libs\": [\"${_rm_gfx_metal_lib}\"],\n"
"      \"cmake_target\": \"primec_gfx_metal_lib\",\n"
"      \"frameworks\": [\"Metal\", \"QuartzCore\", \"AppKit\", \"CoreGraphics\", \"CoreServices\", \"ImageIO\", \"Foundation\"],\n"
"      \"link_libs\": [],\n"
"      \"requires\": [\"ui:appkit\"]\n"
"    },\n")
endif()

string(APPEND _rm_entries
"    \"ui:headless\": {\n"
"      \"include_dirs\": [\"${_rm_ui_inc_json}\"],\n"
"      \"static_libs\": [\"${_rm_ui_headless_lib}\", \"${_rm_ui_highlight_lib}\"],\n"
"      \"cmake_target\": \"primec_ui_headless_lib primec_ui_highlight_lib\",\n"
"      \"frameworks\": [],\n"
"      \"link_libs\": [],\n"
"      \"requires\": []\n"
"    },\n"
"    \"gfx:headless\": {\n"
"      \"include_dirs\": [\"${_rm_gfx_inc_json}\"],\n"
"      \"static_libs\": [\"${_rm_gfx_headless_lib}\"],\n"
"      \"cmake_target\": \"primec_gfx_headless_lib\",\n"
"      \"frameworks\": [],\n"
"      \"link_libs\": ${_rm_gfx_headless_link_libs},\n"
"      \"requires\": [\"ui:headless\"]\n"
"    }\n")

string(CONCAT _rm_json
"{\n"
"  \"version\": 1,\n"
"  \"build_dir\": \"${_rm_bin_dir_json}\",\n"
"  \"runtimes\": {\n"
"${_rm_entries}"
"  }\n"
"}\n")

file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/runtime-manifest.json" CONTENT "${_rm_json}")
