#pragma once

// The `[test]` transform (docs/spec/transforms.md): a parameterless function that `primec --test` runs on the VM. A test
// is an ordinary definition that nothing calls, so a normal compile and run lower nothing of it.

#include "primec/ast/Ast.h"

#include <string>

namespace primec::semantics {

// Whether `definition` carries `[test]`.
bool isDeclaredTest(const Definition &definition);

// What is wrong with the shape of `[test]` on `definition` (arguments, a repeat, parameters, template arguments, a
// definition that is not a function); empty when it is fine or the definition has no `[test]`.
std::string testTransformError(const Definition &definition);

} // namespace primec::semantics
