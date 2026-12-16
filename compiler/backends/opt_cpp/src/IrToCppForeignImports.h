#pragma once

#include "primec/ir/Ir.h"

#include <string>
#include <vector>

namespace primec {

// The C++ type of a foreign scalar (`int32_t`, `double`, `bool`, ...); null for a kind the C++ emitters cannot pass
// yet (a pointer, until struct and pointer arguments are supported).
const char *foreignCType(IrForeignValueKind kind);

// False with `error` set when an import cannot be declared in generated C++: an abi other than "c", a symbol that is
// not a C identifier, a header with a quote or a line break, or a kind `foreignCType` does not know.
bool validateForeignImportsForCpp(const std::vector<IrForeignImport> &imports, std::string &error);

// The `#include` of each distinct header the imports name, then one `extern "C"` prototype per distinct symbol from
// its signature. The prototype follows the include on purpose: a header that declares the symbol differently is a
// C++ compile error (conflicting declaration with C linkage), so a drifted header is found at build time.
std::string foreignImportDeclarations(const std::vector<IrForeignImport> &imports);

} // namespace primec
