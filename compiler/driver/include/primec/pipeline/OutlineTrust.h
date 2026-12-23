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

// Formal verification proof status of an outline entry (docs/architecture/FormalVerificationPlan.md, section 4.2).
enum class OutlineProofStatus { None = 0, PropertyTested = 1, Bounded = 2, Proved = 3, Failed = 4 };

inline std::string outlineProofStatusText(OutlineProofStatus status, int bound) {
  switch (status) {
  case OutlineProofStatus::Proved:
    return "proved";
  case OutlineProofStatus::Bounded:
    return "bounded(" + std::to_string(bound) + ")";
  case OutlineProofStatus::PropertyTested:
    return "property_tested";
  case OutlineProofStatus::Failed:
    return "failed";
  case OutlineProofStatus::None:
    break;
  }
  return "none";
}

// Folds a child's proof status into a namespace's aggregate status (worst/weakest status wins):
// failed < none < bounded(min N) < property_tested < proved.
// `hasProofStatus` tracks whether any non-test child has contributed yet.
inline void foldOutlineProofStatus(bool &hasProofStatus,
                                   OutlineProofStatus &status,
                                   int &bound,
                                   OutlineProofStatus childStatus,
                                   int childBound) {
  if (!hasProofStatus) {
    hasProofStatus = true;
    status = childStatus;
    bound = childStatus == OutlineProofStatus::Bounded ? childBound : 0;
    return;
  }
  auto rank = [](OutlineProofStatus s) -> int {
    switch (s) {
    case OutlineProofStatus::Failed:
      return 0;
    case OutlineProofStatus::None:
      return 1;
    case OutlineProofStatus::Bounded:
      return 2;
    case OutlineProofStatus::PropertyTested:
      return 3;
    case OutlineProofStatus::Proved:
      return 4;
    }
    return 1;
  };
  const int curRank = rank(status);
  const int childRank = rank(childStatus);
  if (childRank < curRank) {
    status = childStatus;
    bound = childStatus == OutlineProofStatus::Bounded ? childBound : 0;
  } else if (childRank == curRank && status == OutlineProofStatus::Bounded) {
    if (childBound > 0 && (bound <= 0 || childBound < bound)) {
      bound = childBound;
    }
  }
}

// Vacuity check status of an outline entry.
enum class OutlineVacuityStatus { None = 0, Checked = 1, Warning = 2, Vacuous = 3 };

inline const char *outlineVacuityStatusName(OutlineVacuityStatus status) {
  switch (status) {
  case OutlineVacuityStatus::Checked:
    return "checked";
  case OutlineVacuityStatus::Warning:
    return "warning";
  case OutlineVacuityStatus::Vacuous:
    return "vacuous";
  case OutlineVacuityStatus::None:
    break;
  }
  return "none";
}

inline void foldOutlineVacuityStatus(OutlineVacuityStatus &status, OutlineVacuityStatus child) {
  if (static_cast<int>(child) > static_cast<int>(status)) {
    status = child;
  }
}

} // namespace primec
