# The components of compiler/ and runtime/ each own an include/primec/<area>/ directory with their public headers
# (TODO-6876). Sources include them as "primec/<area>/Header.h"; every library exposes the same list of directories, so
# the include spelling does not depend on which component a header lives in. architecture.toml holds the real
# dependency graph, which scripts/check_include_layers.py checks; TODO-7309 narrows these directories to it.
# Only these directories are public: no library propagates the repository root, a src/ directory or tests/.
set(PRIMESTRUCT_PUBLIC_INCLUDE_DIRS
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/support/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/syntax/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/sema/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/ir/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/driver/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/backends/registry/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/backends/opt_cpp/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/backends/glsl/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/backends/native/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/compiler/backends/wasm/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/runtime/vm/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/runtime/embed/include>"
  "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/runtime/ui/include>"
)
list(APPEND PRIMESTRUCT_PUBLIC_INCLUDE_DIRS "$<INSTALL_INTERFACE:include>")
