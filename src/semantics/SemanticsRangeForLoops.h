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
//
// The index loop carries the element binding's type as `[__range_for_element<T>(item, items)]`, so the
// validator compares `T` with the type of `items[index]` once types are known (template parameters are
// substituted in it like any binding type).
bool rewriteRangeForLoops(Program &program, std::string &error, int &errorLine, int &errorColumn);

// The name of the transform that carries the element type on a rewritten range loop.
inline constexpr const char *RangeForElementTransformName = "__range_for_element";

} // namespace primec::semantics
