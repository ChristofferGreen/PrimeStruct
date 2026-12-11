#include "primec/semantics/EffectCeiling.h"

#include "effects/EffectChecker.h"

namespace primec {

std::vector<EffectCeilingViolation>
findEffectCeilingViolations(const Program &program,
                            const std::string &entryPath,
                            const std::vector<std::string> &allowedEffects,
                            const std::vector<std::string> &defaultEffects,
                            const std::vector<std::string> &entryDefaultEffects,
                            const std::function<bool(int, int)> &isTrustedLocation) {
  return semantics::EffectChecker::findCeilingViolations(
      program, entryPath, allowedEffects, defaultEffects, entryDefaultEffects, isTrustedLocation);
}

} // namespace primec
