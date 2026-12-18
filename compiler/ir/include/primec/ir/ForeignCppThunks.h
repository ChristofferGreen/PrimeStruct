#pragma once

#include "primec/ir/Ir.h"

#include <set>
#include <string>
#include <vector>

namespace primec {

// True when an import of `module` has abi "cpp".
bool moduleHasCppForeignImports(const IrModule &module);

// Turns the C++ imports of `module` (abi "cpp", whose symbol is a C++ call expression) into C imports a C-ABI caller
// can bind: each becomes the import `psx_cpp_<index>` with no header, and `source` receives one `extern "C"` thunk per
// import that evaluates the expression (the headers included once, `ps_cpp_try` defined once and only when a thunk
// uses it). Only the imports in `only` get a thunk and are rewritten when it is not null, so a bridge compiles just
// what the reachable code calls. Returns false with `error` set for a C++ import without a header or with a parameter
// or result the thunk cannot spell.
bool lowerCppImportsToThunks(IrModule &module,
                             const std::set<size_t> *only,
                             std::string &source,
                             std::string &error);

// Compiles `source` (from lowerCppImportsToThunks) into the shared library `libraryPath` with the C++ compiler and
// `linkArgs` (`-I`, `-l`, library files). Returns false with `error` set when the compile fails.
bool compileCppThunkLibrary(const std::string &source,
                            const std::vector<std::string> &linkArgs,
                            const std::string &libraryPath,
                            std::string &error);

} // namespace primec
