#pragma once

#include <string>
#include <vector>

#include "definitions/CStructLayoutOfDefinition.h"
#include "helpers/SemanticsHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::semantics {

// Validates `[shader(vertex)]` and `[shader(fragment)]` definitions:
// stage argument, purity (`effects(none)`), non-generic/non-entry, and
// flat `layout(c)` vertex/uniform/varying/fragment signatures.
// Returns an empty string when valid, or a diagnostic sentence otherwise.
std::string shaderDeclarationProblem(const Definition &def,
                                     const std::vector<ParameterInfo> &params,
                                     const CStructLookup &structLookup,
                                     const std::string &entryPath);

} // namespace primec::semantics
