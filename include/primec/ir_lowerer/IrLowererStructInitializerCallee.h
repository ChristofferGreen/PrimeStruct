#pragma once

#include <string>
#include <string_view>

#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// True when `path` names a generated specialization of the stdlib collection type `typeName` of
// `collectionName` (the type's own path followed by `__` and the specialization key).
bool matchesGeneratedSpecializedCollectionType(std::string_view path,
                                               std::string_view collectionName,
                                               std::string_view typeName);

// True when `path` is one of the stdlib constructor helpers of the vector collection (the base constructor and its
// fixed-size wrappers), possibly a generated specialization.
bool isCollectionVectorConstructorPath(std::string path);

// True when `callee` is one of those constructor helpers.
bool isCollectionVectorConstructorCallee(const Definition *callee);

} // namespace primec::ir_lowerer
