#pragma once

#include <string>

#include "structs/IrLowererStructTypeHelpers.h"

namespace primec::ir_lowerer {

// The struct path an expression of the HIR type text `typeText` has, as the lowerer lays the value out, or "" when the
// type is no struct: the text with `Reference`, `Pointer` and the `uninitialized` under them taken off (a bare `uninitialized<T>` is storage, not a `T`); a path that already is a
// specialized `map`, `soa` or `vector` struct, or a struct the program declares (`resolveStructTypeName`), is that path;
// `map<K, V>`, `soa<T>` and `vector<T>` are the specialization the program makes of them.
// `readsTaskResult` is true for a name that stands for the result of a task (the name read by a multi-wait), whose
// value is the `T` of its `Task<T>`.
std::string structPathOfHirTypeText(const std::string &typeText,
                                    const std::string &namespacePrefix,
                                    const ResolveStructTypeNameFn &resolveStructTypeName,
                                    bool readsTaskResult);

} // namespace primec::ir_lowerer
