#pragma once

#include <string>

#include "primec/ast/Ast.h"

namespace primec::semantics {

// True when the definition carries `[extern]`.
bool isExternDefinition(const Definition &def);

// The rules of a foreign declaration `[extern(symbol="name", abi="c")]`: an empty body, an explicit return type, no
// template parameters, no `[host]`, a known `abi` ("c" or "cpp"), a `symbol` that is a C identifier, each key at most
// once, and `[pure]` only together with `[trusted]`. `isFreeFunction` is false for a struct member. Returns the problem
// as a sentence, empty when the declaration is well formed; the caller appends the definition's path.
std::string externDeclarationProblem(const Definition &def, bool isFreeFunction);

} // namespace primec::semantics
