#pragma once

#include "primec/ast/Ast.h"

#include <functional>
#include <string>
#include <unordered_set>

namespace primec::semantics {

using ProofRecordFn =
    std::function<void(const std::string &kind, const std::string &text, int line, int column)>;

// Desugars `[type where(pred)] Alias { Base }` into `[alias<Base>] Alias() {}` so the existing
// type-alias rewriter erases it to `Base` at runtime with zero overhead, while recording the
// refinement predicates in `program.proofAnnotations`.
bool desugarRefinementTypeAliases(Program &program,
                                  std::string &error,
                                  int &errorLine,
                                  int &errorColumn);

// Validates and strips `[invariant(...)]` transforms from a struct definition, recording each
// predicate via `recordFn`.
bool lowerStructInvariants(Definition &def,
                           const ProofRecordFn &recordFn,
                           std::string &error,
                           int &errorLine,
                           int &errorColumn);

// Validates `[lemma pure prove ...]` on a function definition, ensures it returns `void`, strips
// its proof-only `ensure(...)` transforms, and records it via `recordFn`.
bool lowerLemmaTransforms(Definition &def,
                          const ProofRecordFn &recordFn,
                          std::string &error,
                          int &errorLine,
                          int &errorColumn);

// Collects the full paths of all `[lemma]` definitions recorded in `program.proofAnnotations`.
std::unordered_set<std::string> collectLemmaPaths(const Program &program);

// Erases definitions whose `fullPath` is in `lemmaPaths`.
void eraseLemmaDefinitions(Program &program, const std::unordered_set<std::string> &lemmaPaths);

// Extracts `N` from `[prove(bounded(N))]`, or empty when the argument is anything else.
std::string boundedArgumentOf(const Transform &prove);

bool mentionsIdentifier(const std::string &text, const std::string &name);
void collectBindingNames(const Expr &expr, std::unordered_set<std::string> &names);
bool isEffectfulBuiltinName(const std::string &name);

} // namespace primec::semantics
