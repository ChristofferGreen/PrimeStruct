#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "definitions/CStructLayout.h"
#include "primec/ast/Ast.h"

namespace primec::semantics {

// True when the definition carries `layout(...)`, `packed` or `align(n)`.
bool hasCLayoutTransforms(const Definition &def);

// True when the definition is a `[struct layout(c)]`.
bool isCLayoutStruct(const Definition &def);

// The shape rules of the layout transforms: `layout` takes `c` and is given once, `packed` and `align(n)` need
// `layout(c)`, and a `layout(c)` definition is a struct (the parser rejects template parameters). Returns the problem as a sentence,
// empty when well formed; the caller appends the definition's path.
std::string cLayoutDeclarationProblem(const Definition &def);

// Finds the struct definition a field type names, from the field's namespace; null when there is none.
using CStructLookup = std::function<const Definition *(const std::string &typeName, const std::string &namespacePrefix)>;

// A lookup over the definitions of a program: the type name as a path, then relative to the enclosing namespaces.
CStructLookup programCStructLookup(const std::vector<Definition> &definitions);

struct CDefinitionLayout {
  CStructLayout layout = {};
  // The instance field names, in order, next to `layout.fieldOffsets`.
  std::vector<std::string> fieldNames = {};
};

// Lays out a `layout(c)` struct: its fields (not `static` or `ctor_only`) must be `i8`..`u64`, `f32`, `f64`, `bool`,
// `RawPointer<T>` or another `layout(c)` struct, each with an explicit type. Returns false with the problem as a
// sentence in `error` (the caller appends the definition's path) otherwise.
bool computeDefinitionCLayout(const Definition &def,
                              const CStructLookup &lookup,
                              CDefinitionLayout &out,
                              std::string &error);

} // namespace primec::semantics
