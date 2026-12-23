#pragma once

#include "primec/ast/Ast.h"

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace primec::semantics {

bool hasTransformNamed(const std::vector<Transform> &transforms, std::string_view name);
const Transform *findTransformNamed(const std::vector<Transform> &transforms,
                                    std::string_view name);
size_t countTransformsNamed(const std::vector<Transform> &transforms, std::string_view name);
bool isGhostBinding(const Expr &expr);
bool isAssignmentName(const std::string &name);
std::string placeRoot(const Expr &place);

// True when `parameter` has both `Reference<...>` and `mut` transforms.
bool isExclusiveMutRefParam(const Expr &parameter);

// True when `def` declares at least one exclusive `Reference<T> mut` parameter.
bool hasExclusiveMutRefParam(const Definition &def);

// True when `expr` contains any call to `old(...)`.
bool mentionsOldCall(const Expr &expr);

// Checks every `old(...)` call in `expr`: rejects it when `!allowed`, and otherwise checks arity == 1 with no template
// or body arguments.
bool validateOldUsage(const Expr &expr,
                      bool allowed,
                      const std::string &context,
                      std::string &error,
                      int &errorLine,
                      int &errorColumn);

// Rewrites `old(e)` to `e` in place so erased ghost predicates can type-check after proof annotations are recorded.
void stripOldCalls(Expr &expr);

// Validates `modifies(...)` transforms and `old(...)` inside `require(...)`/`ensure(...)` on `def`.
// Proof-only `ensure` clauses (those mentioning `old(...)`, or on `void` functions with `modifies`/`Reference<T> mut`)
// are recorded via `recordFn` and removed from the runtime `ensure` transform.
bool lowerModifiesAndContracts(
    Definition &def,
    const std::vector<Transform> &modifiesTransforms,
    bool hasProve,
    const std::function<void(const std::string &, const std::string &, int, int)> &recordFn,
    std::string &error,
    int &errorLine,
    int &errorColumn);

} // namespace primec::semantics
