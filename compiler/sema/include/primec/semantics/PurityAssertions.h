#pragma once

// The `[pure]` transform (docs/spec/transforms.md): a definition that asserts the first purity level. The check reads the
// level of PurityAnalysis.h, the same value the program outline and the purity lens show, so they cannot disagree. A
// `[pure]` definition is also checked as `effects(none)`, so a call that demands an effect is named by the effect check
// at the call; what is left for this check is a write through a parameter.

#include "primec/semantics/PurityAnalysis.h"

#include <optional>
#include <string>

namespace primec::semantics {

// Whether `definition` carries `[pure]`.
bool isDeclaredPure(const Definition &definition);

// What is wrong with the shape of `[pure]` on `definition` (arguments, a repeat, a definition that is not a function or
// a method, an `effects(...)` that is not `none`); empty when it is fine or the definition has no `[pure]`.
std::string pureTransformError(const Definition &definition);

// The first `[pure]` definition, in program order, whose level is not `pure`, with the reason and the position.
struct PureViolation {
  std::string message;
  int line = 0;
  int column = 0;
};
std::optional<PureViolation> findPureViolation(const Program &program,
                                               const EffectDemandGraph &graph);

} // namespace primec::semantics
