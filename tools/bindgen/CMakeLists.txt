# primec-bindgen reads C headers with libclang. It is optional and standalone: primec and the embedding library never
# link libclang or LLVM (scripts/checks/check_bindgen_isolation.py in the repo hygiene checks). The tool is built only
# when the libclang shared library is found; `primec bind` then runs it from the directory of primec.
find_library(PRIMESTRUCT_LIBCLANG NAMES clang libclang
  HINTS /Library/Developer/CommandLineTools/usr/lib /opt/homebrew/opt/llvm/lib /usr/lib/llvm/lib
        /usr/lib/llvm-18/lib /usr/lib/llvm-17/lib /usr/lib/llvm-16/lib /usr/lib64)
if(PRIMESTRUCT_LIBCLANG)
  add_executable(primec-bindgen primec_bindgen.cpp BindgenExtract.cpp BindgenEffects.cpp
                                BindgenProcess.cpp BindgenRender.cpp)
  target_link_libraries(primec-bindgen PRIVATE ${PRIMESTRUCT_LIBCLANG})
  set_target_properties(primec-bindgen PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})
  primestructEnableWarnings(primec-bindgen)
  set(PRIMESTRUCT_BINDGEN_AVAILABLE ON PARENT_SCOPE)
  message(STATUS "PrimeStruct: primec-bindgen enabled (libclang: ${PRIMESTRUCT_LIBCLANG})")
else()
  set(PRIMESTRUCT_BINDGEN_AVAILABLE OFF PARENT_SCOPE)
  message(STATUS "PrimeStruct: libclang not found, primec-bindgen is not built")
endif()
