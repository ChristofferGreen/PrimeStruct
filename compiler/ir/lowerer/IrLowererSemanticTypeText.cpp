#include "IrLowererSemanticTypeText.h"

#include "IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

void appendSemanticProductTypeTextCandidate(const SemanticProductTargetAdapter &semanticTargets,
                                            std::vector<std::string> &candidateTypeTexts,
                                            const std::string &typeText,
                                            SymbolId typeTextId) {
  if (semanticTargets.semanticProgram != nullptr && typeTextId != InvalidSymbolId) {
    std::string resolvedTypeText = std::string(
        semanticProgramResolveCallTargetString(*semanticTargets.semanticProgram, typeTextId));
    if (!resolvedTypeText.empty()) {
      candidateTypeTexts.push_back(trimTemplateTypeText(resolvedTypeText));
      return;
    }
  }
  const std::string fallbackTypeText = trimTemplateTypeText(typeText);
  if (!fallbackTypeText.empty()) {
    candidateTypeTexts.push_back(fallbackTypeText);
  }
}

} // namespace primec::ir_lowerer
