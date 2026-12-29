#pragma once

// Tier 2 verification conditions (`docs/architecture/FormalVerificationPlan.md`, sections 3 and 5): the SMT-LIB2 text a
// solver checks to prove a `[pure prove]` or `[pure prove(bounded(N))]` function meets its contract.
//
// The VCs are built from the program as parsed (imports expanded, text filters applied, semantic validation not yet
// run): the contract text (`require`, `ensure`), the loop `[invariant]` and `[decreases]` transforms, quantifiers and
// struct meaning are all still there, and semantic validation has already accepted the program, so the types are right.
// Each function is executed symbolically: integers are bit-vectors that wrap, `bool` is `Bool`, an enum is a 32-bit
// index, a struct is its fields, a `vector<T>` or `array<T>` is an `(Array (_ BitVec 32) T)` and a length. Every
// obligation is one `(check-sat)` of the negated goal: `unsat` proves it.

#include "primec/ast/Ast.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec {

struct ProveObligation {
  // `require` (a callee's precondition), `ensure`, `bounds`, `divisor`, `assert`, `invariant-entry`,
  // `invariant-preserved`, `decreases-bounded`, `decreases`, `termination`, `unsupported`, or a vacuity check:
  // `vacuity-require` or `vacuity-ensure`.
  std::string kind;
  std::string description;
  // Where the construct is written, in the expanded source of the compile (0 when unknown).
  int line = 0;
  int column = 0;
  // An obligation the generator cannot express. It is never sent to a solver and counts as not proved.
  bool unsupported = false;
  // A vacuity check asks whether something is satisfiable, so `sat` is the good answer and `unsat` the finding (a
  // contradictory `require`, a tautological `ensure`). Every other obligation is proved by `unsat`.
  bool expectSat = false;
  // The `N` of `; obligation N` in the script (1-based, counting the checks only), 0 for an unsupported obligation.
  int number = 0;
  // The constants of the script (`ProveScript::symbols`) the goal reads, and those the facts of its point (path
  // condition and guards) read, through the `define-fun`s they use: sorted names. They tell a diagnosis what a model of
  // the failed check is made of (a parameter, a loop variable, the result of a callee).
  std::vector<std::string> goalSymbols;
  std::vector<std::string> contextSymbols;
};

// A constant the script declares. `role` is `parameter`, `local` (a variable a loop cut point sets free), `callee_result`
// (the result of a call, constrained by the callee's `ensure` only), `result` or `other`; `source` is the variable or,
// for a callee result, the path of the callee.
struct ProveSymbol {
  std::string name;
  std::string role;
  std::string source;
  // The SMT sort: `(_ BitVec 32)`, `Bool` or `(Array (_ BitVec 32) (_ BitVec 32))`.
  std::string sort;
};

// The constants a parameter is made of: the scalar `term`, a struct's `parts` (declaration order), a sequence's array
// `term` and `len`.
struct ProveTerm {
  std::string term;
  std::string len;
  std::vector<ProveTerm> parts;
};

struct ProveParameter {
  std::string name;
  ProveTerm term;
};

struct ProveScript {
  std::string path;
  // `[prove(bounded(N))]`: loops are unrolled N times and the iterations beyond are not considered.
  bool bounded = false;
  int bound = 0;
  // The SMT-LIB2 script: one `(check-sat)` for each obligation that is not `unsupported`, in order.
  std::string text;
  // Every obligation in source order, the unsupported ones included.
  std::vector<ProveObligation> obligations;
  // The reasons of the `assume("reason", ...)` statements the proof relies on (trust debt).
  std::vector<std::string> assumptions;
  // Every constant the script declares, in order, and how each parameter maps onto them.
  std::vector<ProveSymbol> symbols;
  std::vector<ProveParameter> parameters;
};

struct ProveSettings {
  // The step budget of one `(check-sat)` (`(set-option :rlimit N)`): deterministic, never a wall-clock timeout.
  uint64_t rlimit = 10000000;
};

// The functions of `definitions` that `prove` applies to, by path: the ones that carry it and the functions of a
// `[namespace pure prove]` (struct, enum, sum, extern and `[test]` definitions in it are left out).
std::vector<std::string> proveTargetPaths(const std::vector<Definition> &definitions);

// One script per path in `targets` (sorted by path), built from the parsed `definitions` of the whole program.
std::vector<ProveScript> generateProveScripts(const std::vector<Definition> &definitions,
                                              const std::vector<std::string> &targets,
                                              const ProveSettings &settings);

} // namespace primec
