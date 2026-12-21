#pragma once

#include <string>

#include "primec/semantics/Semantics.h"
#include "rewrites/SemanticsProofSites.h"

namespace primec::semantics {

// Proof constructs (`docs/architecture/FormalVerificationPlan.md`, section 3; `docs/spec/host-and-core-library.md`,
// "Proof constructs"): `[prove]`, loop `[invariant(...)]` and `[decreases(...)]`, statement `assert(...)` and
// `assume("reason", ...)`, and `[ghost]` locals and parameters. They are written for a prover and never run: they cost
// nothing at run time.
//
// `lowerProofConstructs` runs first, before the quantifier rewrite. It checks the syntax of each construct, writes it
// to `Program::proofAnnotations`, and turns every predicate into a `[ghost bool]` binding, so that the ordinary
// validator type-checks it with the names of its scope:
//
//   assert(p)                          [ghost bool] __proof_assert_N{p}
//   assume("why", p)                   [ghost bool] __proof_assume_N{p}
//   while(c) [invariant(p)] { body }   a ghost binding for each predicate at the top of the body
//   decreases(e)                       [ghost bool] __proof_decreases_N{e >= 0}
//   [namespace pure prove] ns { ... }  [pure prove] on each function of the namespace
//
// On an error, `errorLine` and `errorColumn` hold the position of the construct.
bool lowerProofConstructs(Program &program, std::string &error, int &errorLine, int &errorColumn);

// Runs after validation. It rejects a `[ghost]` value that reaches a run-time expression, and a ghost expression that
// calls an impure definition; then it erases every ghost binding (the user's and the predicates above), every
// assignment to a ghost local, and every ghost parameter together with the argument of each call that passes it, so
// that no pass after this one and no backend sees a proof construct. `[prove]` stays on its definition (it generates no
// code). Does nothing for a program without proof constructs.
bool eraseProofConstructs(Program &program,
                          const ProofSites &sites,
                          std::string &error,
                          int &errorLine,
                          int &errorColumn);

} // namespace primec::semantics
