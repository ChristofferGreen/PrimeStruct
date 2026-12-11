#pragma once

#include <string>
#include <vector>

#include "core/IrLowererSemanticProductTargetAdapters.h"
#include "primec/frontend/SymbolInterner.h"
#include "primec/frontend/TypeTable.h"

namespace primec::ir_lowerer {

// A type a semantic-product fact published: its (trimmed) text and the parsed reference beside it.
struct SemanticTypeCandidate {
  std::string text;
  TypeId typeId = InvalidTypeId;
};

// Appends the type of a semantic-product fact to `candidates`: the product's own text when `typeTextId` names one,
// else `typeText` (trimmed), with the fact's `typeId`; an empty text appends nothing.
void appendSemanticProductTypeTextCandidate(const SemanticProductTargetAdapter &semanticTargets,
                                            std::vector<SemanticTypeCandidate> &candidates,
                                            const std::string &typeText,
                                            SymbolId typeTextId,
                                            TypeId typeId);

} // namespace primec::ir_lowerer
