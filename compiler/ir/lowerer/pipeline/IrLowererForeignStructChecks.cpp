#include "pipeline/IrLowererForeignStructChecks.h"

namespace primec::ir_lowerer {

std::vector<IrForeignStructCheck> buildForeignStructChecks(const SemanticProgram *semanticProgram) {
  std::vector<IrForeignStructCheck> checks;
  if (semanticProgram == nullptr) {
    return checks;
  }
  for (const auto &definition : semanticProgram->definitions) {
    if (!definition.hasCLayout || definition.cLayoutHeader.empty()) {
      continue;
    }
    IrForeignStructCheck check;
    check.header = definition.cLayoutHeader;
    check.cName = definition.name;
    check.sizeBytes = definition.cLayoutSizeBytes;
    check.alignmentBytes = definition.cLayoutAlignmentBytes;
    check.fields = definition.cLayoutFields;
    checks.push_back(std::move(check));
  }
  return checks;
}

} // namespace primec::ir_lowerer
