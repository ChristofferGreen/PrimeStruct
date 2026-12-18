#pragma once

#include <set>
#include <string>

#include "primec/ast/Ast.h"

namespace primec::semantics {

// The names a lambda's text mentions, collected before it becomes a closure or a C callback function.
using LambdaNameSet = std::set<std::string>;

// Variables a lambda body reads (names only, not calls).
void collectValueNames(const Expr &expr, LambdaNameSet &out);
// Names a lambda body reads (variables and bare calls), for `[=]`/`[&]`.
void collectUsedNames(const Expr &expr, LambdaNameSet &out);
// Every identifier a lambda writes in a type position: transforms, template arguments of calls, and names.
void collectTypeIdentifiers(const Expr &expr, LambdaNameSet &out);
// The names the expression binds.
void collectBoundNames(const Expr &expr, LambdaNameSet &out);

} // namespace primec::semantics
