# The components of compiler/ and runtime/ each own an include/primec/<area>/ directory with their public headers
# (TODO-6876). Sources include them as "primec/<area>/Header.h", so the spelling does not depend on which component a
# header lives in. architecture.toml holds the real dependency graph, which scripts/checks/check_include_layers.py checks.
#
# A target sees the include directories of its own component and of the components that component depends on, plus
# the components of an [[exceptions]] entry that starts at it (an edge the tree still has against the layering). Each
# component CMakeLists.txt calls primestructUseComponentIncludeDirs() before it defines a target; that sets
# PRIMESTRUCT_PUBLIC_INCLUDE_DIRS for the directory and its subdirectories. Only these directories are public: no
# library propagates the repository root, a src/ directory or tests/.
#
# PRIMESTRUCT_ALL_INCLUDE_DIRS lists the directories of every component, for test targets and host projects that are
# not components themselves; a component target must not use it.
# Read the component graph of architecture.toml: PRIMESTRUCT_COMPONENT_USES_<component> holds the components a
# component may see (its depends and the targets of its exceptions), with "/" written as "_".
set(PRIMESTRUCT_DECLARED_COMPONENTS)
set(PRIMESTRUCT_ARCHITECTURE_MANIFEST "${CMAKE_SOURCE_DIR}/architecture.toml")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PRIMESTRUCT_ARCHITECTURE_MANIFEST}")
file(READ "${PRIMESTRUCT_ARCHITECTURE_MANIFEST}" _primestruct_manifest)
string(REGEX REPLACE "#[^\n]*" "" _primestruct_manifest "${_primestruct_manifest}")
string(REGEX MATCHALL "\\[components\\.\"[^\"]+\"\\]\ndepends = \\[[^]]*\\]" _primestruct_component_tables
  "${_primestruct_manifest}")
foreach(_primestruct_table IN LISTS _primestruct_component_tables)
  string(REGEX MATCHALL "\"[^\"]+\"" _primestruct_names "${_primestruct_table}")
  list(POP_FRONT _primestruct_names _primestruct_component)
  string(REPLACE "\"" "" _primestruct_component "${_primestruct_component}")
  string(REPLACE "\"" "" _primestruct_uses "${_primestruct_names}")
  string(REPLACE "/" "_" _primestruct_key "${_primestruct_component}")
  set(PRIMESTRUCT_COMPONENT_USES_${_primestruct_key} ${_primestruct_uses})
  list(APPEND PRIMESTRUCT_DECLARED_COMPONENTS "${_primestruct_component}")
endforeach()
string(REGEX MATCHALL "\\[\\[exceptions\\]\\]\nname = \"[^\"]*\"\nfrom = \"[^\"]*\"\nto = \"[^\"]*\""
  _primestruct_exception_tables "${_primestruct_manifest}")
foreach(_primestruct_table IN LISTS _primestruct_exception_tables)
  string(REGEX MATCHALL "\"[^\"]+\"" _primestruct_names "${_primestruct_table}")
  list(GET _primestruct_names 1 _primestruct_from)
  list(GET _primestruct_names 2 _primestruct_to)
  string(REPLACE "\"" "" _primestruct_from "${_primestruct_from}")
  string(REPLACE "\"" "" _primestruct_to "${_primestruct_to}")
  string(REPLACE "/" "_" _primestruct_key "${_primestruct_from}")
  list(APPEND PRIMESTRUCT_COMPONENT_USES_${_primestruct_key} "${_primestruct_to}")
endforeach()

set(PRIMESTRUCT_ALL_INCLUDE_DIRS)
foreach(_primestruct_component IN LISTS PRIMESTRUCT_DECLARED_COMPONENTS)
  list(APPEND PRIMESTRUCT_ALL_INCLUDE_DIRS
    "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/${_primestruct_component}/include>")
endforeach()
list(APPEND PRIMESTRUCT_ALL_INCLUDE_DIRS "$<INSTALL_INTERFACE:include>")

# Set PRIMESTRUCT_PUBLIC_INCLUDE_DIRS for the component whose directory is the current one.
macro(primestructUseComponentIncludeDirs)
  file(RELATIVE_PATH _primestruct_here "${CMAKE_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}")
  if(NOT _primestruct_here IN_LIST PRIMESTRUCT_DECLARED_COMPONENTS)
    message(FATAL_ERROR "${_primestruct_here} is not a component of architecture.toml")
  endif()
  string(REPLACE "/" "_" _primestruct_key "${_primestruct_here}")
  set(PRIMESTRUCT_PUBLIC_INCLUDE_DIRS)
  foreach(_primestruct_component ${_primestruct_here} ${PRIMESTRUCT_COMPONENT_USES_${_primestruct_key}})
    list(APPEND PRIMESTRUCT_PUBLIC_INCLUDE_DIRS
      "$<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/${_primestruct_component}/include>")
  endforeach()
  list(REMOVE_DUPLICATES PRIMESTRUCT_PUBLIC_INCLUDE_DIRS)
  list(APPEND PRIMESTRUCT_PUBLIC_INCLUDE_DIRS "$<INSTALL_INTERFACE:include>")
endmacro()
