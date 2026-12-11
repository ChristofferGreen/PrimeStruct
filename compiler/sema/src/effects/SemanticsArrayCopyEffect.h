#pragma once

#include "helpers/SemanticsHelpers.h"

namespace primec::semantics {

// A `mut` `array<T>` local owns a heap buffer (docs/spec/value-lifecycle.md, Copies): a binding or `assign` of an
// array place or a call result copies the array into one, so it requires the `heap_alloc` effect like a collection
// literal does. An array literal (the local takes its frame array over) and `move(x)` allocate nothing.
// A `mut` builtin `vector<T>` local bound to, or assigned, a vector place (a name, a field, an element) owns a copy
// of it in a new buffer the same way; a fresh vector (a constructor, a call) is taken over. A definition with a
// `copy` array or vector parameter copies its argument on entry, so it requires the effect too.

// Whether `binding` is a `mut` `array<T>` binding.
bool isMutableArrayBinding(const BindingInfo &binding);

// Whether binding or assigning `value` to a `mut` array local copies it into a heap buffer: anything but an array
// literal or `move(x)`.
bool arrayValueCopiesIntoHeap(const Expr &value);

// Whether `binding` is a `mut` builtin `vector<T>` binding.
bool isMutableVectorBinding(const BindingInfo &binding);

// Whether binding or assigning `value` to a `mut` vector local copies a place into a new buffer: a name, a field
// read or an element read.
bool vectorValueCopiesIntoHeap(const Expr &value);

// Whether `binding` is a `copy` parameter of type `array<T>` or builtin `vector<T>`. In a template instance a
// parameter whose type is one of `instanceTemplateArgs` was declared as a type parameter (`[T copy] value`): what its
// copy allocates depends on `T`, which the generic definition cannot declare, so it is not counted.
bool isCopiedCollectionParameter(const BindingInfo &binding,
                                 const std::vector<std::string> &instanceTemplateArgs);

} // namespace primec::semantics
