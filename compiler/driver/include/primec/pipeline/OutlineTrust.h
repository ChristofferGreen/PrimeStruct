#pragma once

// The machine trust of an outline entry (docs/architecture/AiWorkflowPlan.md section 5.3, docs/spec/integration-and-tooling.md, Program
// Outline, Trust): the evidence the compiler and the tests give for a definition, as a ladder. Reviewed is a person's mark and
// lives next to it, not on it.

#include <string>

namespace primec {

enum class OutlineTrust { None = 0, Tested = 1, Contracted = 2 };

// The level of a function or method: contracted when it has a `require` or an `ensure`, else tested when a test ran one of its
// instructions, else none (it compiles).
inline OutlineTrust outlineTrustOf(bool hasContracts, bool reachedByTest) {
  if (hasContracts) {
    return OutlineTrust::Contracted;
  }
  return reachedByTest ? OutlineTrust::Tested : OutlineTrust::None;
}

inline const char *outlineTrustName(OutlineTrust trust) {
  switch (trust) {
  case OutlineTrust::Contracted:
    return "contracted";
  case OutlineTrust::Tested:
    return "tested";
  case OutlineTrust::None:
    break;
  }
  return "none";
}

// Folds a child's level into an enclosing entry's (`trust` is -1 while the entry has no function beneath it yet): the lowest
// level wins, and among equals the definition whose path sorts first, so the result does not depend on the visiting order.
inline void
foldOutlineTrust(int &trust, std::string &cause, int childTrust, const std::string &childCause) {
  if (childTrust < 0) {
    return;
  }
  if (trust < 0 || childTrust < trust || (childTrust == trust && childCause < cause)) {
    trust = childTrust;
    cause = childCause;
  }
}

} // namespace primec
