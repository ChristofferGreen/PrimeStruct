#pragma once

#include <string>
#include <vector>

#include "primec/semantics/Semantics.h"

namespace primec::semantics {

bool applySemanticTransforms(Program &program,
                             const std::vector<std::string> &semanticTransforms,
                             std::string &error);

// Turns the single type transform of a definition (`[public i32]`) into its `return<i32>` transform, as validation does
// with `force` (the default `single_type_to_return`) or with an explicit `single_type_to_return` marker. A list with a
// `return` transform, or with no type transform or several, is left as it is. False with `error` set when a marker is
// misused.
bool applySingleTypeToReturn(std::vector<Transform> &transforms,
                             bool force,
                             const std::string &context,
                             std::string &error);

} // namespace primec::semantics
