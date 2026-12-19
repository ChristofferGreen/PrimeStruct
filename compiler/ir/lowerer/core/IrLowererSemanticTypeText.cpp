#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSemanticTypeText.h"

#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

void appendSemanticProductTypeTextCandidate(std::vector<SemanticTypeCandidate> &candidates,
                                            const std::string &typeText,
                                            SymbolId typeTextId,
                                            TypeId typeId) {
  if (hasHirPublishedFacts() && typeTextId != InvalidSymbolId) {
    std::string resolvedTypeText = std::string(hirString(typeTextId));
    if (!resolvedTypeText.empty()) {
      candidates.push_back({trimTemplateTypeText(resolvedTypeText), typeId});
      return;
    }
  }
  const std::string fallbackTypeText = trimTemplateTypeText(typeText);
  if (!fallbackTypeText.empty()) {
    candidates.push_back({fallbackTypeText, typeId});
  }
}

} // namespace primec::ir_lowerer
