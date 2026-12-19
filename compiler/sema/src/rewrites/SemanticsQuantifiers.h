#pragma once

#include <string>

#include "primec/semantics/Semantics.h"

namespace primec::semantics {

// Rewrites each bounded quantifier into the short-circuiting loop it stands for, before any other semantic pass sees
// it (docs/spec/host-and-core-library.md, Bounded quantifiers):
//
//   forall(k in lo..hi) { predicate }   a block that is true when `predicate` holds for every k in [lo, hi)
//   exists(k in lo..hi) { predicate }   a block that is true when `predicate` holds for some k in [lo, hi)
//
// An empty range (`lo >= hi`) gives true for `forall` and false for `exists`. The bound `hi` is read once; the loop
// stops at the first element that decides the answer. On an error, `errorLine` and `errorColumn` hold the position of
// the quantifier.
bool rewriteQuantifiers(Program &program, std::string &error, int &errorLine, int &errorColumn);

// Takes the `require`/`ensure` clauses with a quantifier or `->` of each instance of a template (they stay text on the
// template until its instances exist, with the template arguments substituted by monomorphization) and turns them into
// check functions, as `rewriteQuantifiers` does for a function that is not a template.
bool rewriteInstanceContractClauses(Program &program,
                                    std::string &error,
                                    int &errorLine,
                                    int &errorColumn);

} // namespace primec::semantics
