#include "core/IrLowererHirFacts.h"
#include "pipeline/IrLowererForeignStructChecks.h"

namespace primec::ir_lowerer {

std::vector<IrForeignStructCheck> buildForeignStructChecks() {
  std::vector<IrForeignStructCheck> checks;
  if (!hasHirPublishedFacts()) {
    return checks;
  }
  for (const auto &definition : hirDefinitions()) {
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
