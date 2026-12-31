#pragma once

// The canonical form of a compiled program: the validated AST and the generic definitions as parsed, printed by
// `compiler/syntax/src/ast/AstPrinter.cpp` (the text the definition hashes of the outline come from). The raise lint and the formatter
// compare two compiles of one program through it: equal text means the rewrite did not change what the program means.

#include "primec/pipeline/CompilePipeline.h"

#include <string>
#include <unordered_map>
#include <unordered_set>

namespace primec {

std::string canonicalProgramText(const CompilePipelineOutput &output);

// The canonical form with the written type of every local binding left out and the type the compiler resolved for each
// one added (the `local` binding facts of the semantic product, the alias spellings `int` and `float` read as `i32` and
// `f32`, in program order). `[i32] step{2}` and `step{2}` give the same text exactly when the written type is the type
// inference gives, which is what the raise lint's `inferred-binding-type` rule needs to prove. The definitions as parsed
// also leave out the template arguments of their calls (what they resolved to is in the validated definitions), so
// `twice<i32>(4)` and `twice(4)` are equal exactly when both resolve to the same instance. The bindings of a struct
// (its fields) and the generic definitions as written keep their types and arguments.
std::string inferredCanonicalProgramText(const CompilePipelineOutput &output);

// The canonical form in which a method call `x.f(a)` and the free call `f(x, a)` are the same exactly when the validator
// resolved both to one target: the validated definitions with each call printed through its resolved path (as the
// outline's definition hashes do), and the definitions as parsed with method calls read as free calls. The raise lint's
// `method-call` rule compares in it.
std::string callCanonicalProgramText(const CompilePipelineOutput &output);

// Subset helpers for incremental raise-lint verification (compare only `defPaths`).
std::string canonicalSubsetText(const CompilePipelineOutput &output,
                                const std::unordered_set<std::string> &defPaths);
std::string inferredCanonicalSubsetText(
    const CompilePipelineOutput &output,
    const std::unordered_set<std::string> &defPaths,
    const std::unordered_map<std::string, std::string> *precomputedUniqueShortTypes = nullptr);
std::string callCanonicalSubsetText(const CompilePipelineOutput &output,
                                    const std::unordered_set<std::string> &defPaths);
std::unordered_map<std::string, std::string>
buildCanonicalUniqueShortTypeMap(const std::vector<Definition> &definitions);
// Returns true if the definition is safe to validate incrementally (not a field-declaring type or generic).
bool isIncrementallyLintableDefinition(const Definition &definition);
// Prints a single parsed definition normalized for the requested comparison mode (0=Canonical, 1=Inferred, 2=Calls).
std::string printNormalizedParsedDefinition(const Definition &definition, int mode);
// Fast allocation-free structural equality check for parsed definitions and executions.
// Includes `hasImplicitSuffix` so literal-suffix removals are detected as dirty for incremental validation.
bool parsedDefinitionsStructurallyEqual(const Definition &a, const Definition &b);
bool parsedExecutionsStructurallyEqual(const std::vector<Execution> &a,
                                        const std::vector<Execution> &b);

} // namespace primec
