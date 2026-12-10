#pragma once

// The rules of the raise lint (RaiseLint.h): one small named function per construct that is lower-level than it needs
// to be. A rule reads the tokens of one file and proposes rewrites; it does not decide whether a rewrite is safe, the
// lint does that by compiling the file with the rewrite applied.

#include "RaiseLintScan.h"
#include "primec/pipeline/RaiseLint.h"

#include <vector>

namespace primec {

struct RaiseRule {
  // The stable code of a finding (`PSL0001`) and the name of the rule (`literal-suffix`).
  const char *code;
  const char *name;
  std::vector<RaiseCandidate> (*scan)(const RaiseScan &);
  // The canonical form the rule's rewrites are compared in.
  RaiseComparison comparison;
};

// The rules in the order their findings are listed for the same position.
const std::vector<RaiseRule> &raiseRules();

// A number written with a suffix (`0i32`, `1.5f32`) that the compiler adds when it is left out.
std::vector<RaiseCandidate> scanLiteralSuffixes(const RaiseScan &scan);

// A call of an operator helper (`plus(a, b)`, `not(flag)`) that has an operator spelling.
std::vector<RaiseCandidate> scanOperatorCalls(const RaiseScan &scan);

// A call of `at(x, i)` that is the index `x[i]`.
std::vector<RaiseCandidate> scanIndexCalls(const RaiseScan &scan);

// A statement-position `if`, `while` or `loop` call with closure arguments that has a block form.
std::vector<RaiseCandidate> scanControlCalls(const RaiseScan &scan);

// A local binding `[T] name{init}` whose type may be left out, `[T mut]` becoming `[mut]`.
std::vector<RaiseCandidate> scanInferredBindingTypes(const RaiseScan &scan);

// A call `name<T>(...)` whose template arguments may be left out.
std::vector<RaiseCandidate> scanInferredTemplateArguments(const RaiseScan &scan);

// A free call `name(x, ...)` that reaches the same target as the method call `x.name(...)`.
std::vector<RaiseCandidate> scanMethodCalls(const RaiseScan &scan);

} // namespace primec
