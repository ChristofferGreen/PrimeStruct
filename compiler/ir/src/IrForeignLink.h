#pragma once

#include "primec/ir/Ir.h"

#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace primec {

// The map entry of a foreign import of the library that no merged function calls.
constexpr size_t ForeignNotMerged = std::numeric_limits<size_t>::max();

// "(i32, pointer) -> u8": the signature of an import as text, for diagnostics and comparison.
std::string foreignSignatureText(const IrForeignImport &import);

// Whether two imports are the same function: the same abi, symbol, parameter kinds and result kind. The library and
// header do not matter.
bool sameForeignFunction(const IrForeignImport &a, const IrForeignImport &b);

// Merges the foreign imports of `library` into `module` by (abi, symbol, signature) and fills `map` with where each
// import of the library went (`ForeignNotMerged` for one `used` leaves out). An import with the same abi and symbol
// but another signature is an error that names the symbol and both signatures in sorted order, so the text does not
// depend on which module was linked first. The `lib` and `header` of a merged import become the sorted set of both
// (comma separated).
bool mergeForeignImports(IrModule &module,
                         const IrModule &library,
                         const std::vector<bool> *used,
                         std::vector<size_t> &map,
                         std::string &error);

} // namespace primec
