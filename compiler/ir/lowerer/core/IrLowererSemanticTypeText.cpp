#include "core/IrLowererSemanticTypeText.h"

#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

void appendSemanticProductTypeTextCandidate(const SemanticProductTargetAdapter &semanticTargets,
                                            std::vector<SemanticTypeCandidate> &candidates,
                                            const std::string &typeText,
                                            SymbolId typeTextId,
                                            TypeId typeId) {
  if (semanticTargets.semanticProgram != nullptr && typeTextId != InvalidSymbolId) {
    std::string resolvedTypeText = std::string(
        semanticProgramResolveCallTargetString(*semanticTargets.semanticProgram, typeTextId));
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
