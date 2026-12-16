#pragma once

#include "primec/ir/Ir.h"

#include <optional>
#include <string>
#include <vector>

namespace primec {

// The foreign kind of a scalar type name (`i32`, `f64`, `bool`, ...), or nothing for any other name.
std::optional<IrForeignValueKind> foreignScalarKindOfName(const std::string &name);

// Whether a parameter or the result of the import is a pointer.
bool foreignImportHasPointer(const IrForeignImport &import);

// The C++ type of a foreign scalar (`int32_t`, `double`, `bool`, ...), `void *` for a pointer.
const char *foreignCType(IrForeignValueKind kind);

// False with `error` set when an import cannot be declared in generated C++: an abi other than "c", a symbol that is
// not a C identifier, a header with a quote or a line break, or a void parameter.
bool validateForeignImportsForCpp(const std::vector<IrForeignImport> &imports, std::string &error);

// The `#include` of each distinct header the imports name, then one `extern "C"` prototype per distinct symbol from
// its signature. The prototype follows the include on purpose: a header that declares the symbol differently is a
// C++ compile error (conflicting declaration with C linkage), so a drifted header is found at build time.
std::string foreignImportDeclarations(const std::vector<IrForeignImport> &imports);

} // namespace primec
