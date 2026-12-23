#pragma once

#include "BindgenModel.h"

#include <map>
#include <set>
#include <string>

namespace primec_bindgen {

// The inferred effect sets for functions found in analyzed LLVM IR.
// An empty set means the function is provably free of side effects (`pure` / `effects(none)`).
struct IrEffectReport {
  // Symbol name (C name, mangled C++ name, and short demangled C++ name when available)
  // -> sorted set of PrimeStruct effects.
  std::map<std::string, std::set<std::string>> effectsByName;

  // Looks up the inferred effects for a function by exact name, C name, or demangled name.
  // Returns nullptr when the symbol was not defined in any analyzed LLVM IR module.
  const std::set<std::string> *find(const std::string &name) const;
};

// Compiles `options.sources` to LLVM IR using `clang`/`clang++` (`-S -emit-llvm -O0`),
// analyzes the call graph for leaf effects, and computes the transitive fixpoint.
// Returns false and fills `error` when compilation fails or no source file can be read.
bool analyzeSourcesEffects(const BindgenOptions &options,
                           IrEffectReport &report,
                           std::string &error);

// Analyzes LLVM IR text directly (unit-testable entry point, no subprocess spawning).
bool analyzeLlvmIrText(const std::string &irText, IrEffectReport &report);

// Applies `options.verifyEffects` and/or `options.inferEffects` to `module` using `report`.
// Returns false and fills `error` when verification fails.
bool applyAndVerifyEffects(BindgenOptions &options,
                           const BindgenModule &module,
                           const IrEffectReport &report,
                           std::string &error);

} // namespace primec_bindgen
