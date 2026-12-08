#pragma once

#include "SemanticsHelpers.h"

namespace primec::semantics {

// A `mut` `array<T>` local owns a heap buffer (docs/spec/value-lifecycle.md, Copies): a binding or `assign` of an
// array place or a call result copies the array into one, so it requires the `heap_alloc` effect like a collection
// literal does. An array literal (the local takes its frame array over) and `move(x)` allocate nothing.

// Whether `binding` is a `mut` `array<T>` binding.
bool isMutableArrayBinding(const BindingInfo &binding);

// Whether binding or assigning `value` to a `mut` array local copies it into a heap buffer: anything but an array
// literal or `move(x)`.
bool arrayValueCopiesIntoHeap(const Expr &value);

} // namespace primec::semantics
