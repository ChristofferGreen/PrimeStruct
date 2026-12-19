#pragma once

#include <memory>

#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirScope.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/HirCallTargets.h"

namespace primec::ir_lowerer {

// The coverage checks read the facts through the lowerer helpers, which answer from the HIR in scope. Called alone (not
// through validateSemanticProductForLowering, whose scope holds the full HIR) a check keeps the facts of its product in a
// scope of its own for the duration of the check.
class ValidationHirScope {
public:
  explicit ValidationHirScope(const SemanticProgram *semanticProgram) {
    if (semanticProgram == nullptr || hasHirPublishedFacts()) {
      return;
    }
    module_ = std::make_unique<HirModule>(makeCallTargetsOnlyHirModule(*semanticProgram));
    scope_ = std::make_unique<HirLoweringScope>(module_.get());
  }

private:
  std::unique_ptr<HirModule> module_;
  std::unique_ptr<HirLoweringScope> scope_;
};

} // namespace primec::ir_lowerer
