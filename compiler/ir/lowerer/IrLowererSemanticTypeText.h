#pragma once

#include <string>
#include <vector>

#include "IrLowererSemanticProductTargetAdapters.h"
#include "primec/frontend/SymbolInterner.h"

namespace primec::ir_lowerer {

// Appends the type text of a semantic-product fact to `candidateTypeTexts`: the product's own text when `typeTextId`
// names one, else `typeText` (trimmed); an empty text appends nothing.
void appendSemanticProductTypeTextCandidate(const SemanticProductTargetAdapter &semanticTargets,
                                            std::vector<std::string> &candidateTypeTexts,
                                            const std::string &typeText,
                                            SymbolId typeTextId);

} // namespace primec::ir_lowerer
