# primec-lsp is a standalone stdio Language Server Protocol server reusing
# primec_driver_lib (compile pipeline diagnostics, ProgramOutline, SourceFormatter).
add_library(primec_lsp_lib
  LspJson.cpp
  LspTransport.cpp
  LspWorkspace.cpp
  LspServer.cpp
)
target_include_directories(primec_lsp_lib PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(primec_lsp_lib PUBLIC
  primec_driver_lib
)
primestructEnableWarnings(primec_lsp_lib)

add_executable(primec-lsp
  main.cpp
)
target_link_libraries(primec-lsp PRIVATE
  primec_lsp_lib
)
set_target_properties(primec-lsp PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
primestructEnableWarnings(primec-lsp)
