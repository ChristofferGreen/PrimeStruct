#pragma once

#include <string>
#include <unordered_map>
#include <vector>

#include "helpers/SemanticsHelpers.h"

namespace primec::semantics {

class TypeCheckerInference;

// Whether `value`, returned by a definition whose result type is inferred as a collection, is itself a collection
// value (`array<T>`, `vector<T>`, `soa<T>` or a map) by its binding or query type: a vector field (`b.items`) has no
// collection return kind of its own, but its type is the one the definition's result was inferred from.
bool isInferredCollectionReturnValue(TypeCheckerInference &inference,
                                     const Expr &value,
                                     const std::vector<ParameterInfo> &params,
                                     const std::unordered_map<std::string, BindingInfo> &locals);

} // namespace primec::semantics
