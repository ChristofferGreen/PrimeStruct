#pragma once

#include <string>

#include "primec/semantics/Semantics.h"

namespace primec::semantics {

// `[opaque handle destroy(fn)] Name() {}` declares a non-copyable handle for a foreign resource (docs/spec/
// transforms.md, Opaque handles). The rewrite makes it the struct it stands for: one `/std/ffi/RawPointer<c_void>`
// field `pointer` (the null pointer by default) and a `Destroy()` that calls `fn(this.pointer)` once, unless the
// pointer is null. A struct with `Destroy()` is move-only, so the existing lifecycle rules run `fn` exactly once on
// scope exit and early return, skip a moved-from handle and reject a copy.
bool rewriteOpaqueHandles(Program &program, std::string &error);

} // namespace primec::semantics
