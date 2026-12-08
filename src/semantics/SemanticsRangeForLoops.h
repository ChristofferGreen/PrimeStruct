#pragma once

#include <string>

#include "primec/semantics/Semantics.h"

namespace primec::semantics {

// Rewrites each range loop `for([T] item : items) { ... }` into the index loop it stands for
// (docs/spec/host-and-core-library.md, Range for), before any other semantic pass sees it:
//
//   for([i32 mut] index{0}; index < items.count(); ++index) { ... items[index] ... }
//
// The element name stands for `items[index]` in the body, so a read reads the element in place; with
// `[T mut]` an assignment to it writes the element, and without `mut` an
// assignment to it is an error. The collection is read through its own place when it is a name or a field
// path, and through a hidden local otherwise, so it is evaluated once. A body that changes the count of the
// walked collection is an error. On an error, `errorLine` and `errorColumn` hold the position of the `for`.
bool rewriteRangeForLoops(Program &program, std::string &error, int &errorLine, int &errorColumn);

} // namespace primec::semantics
