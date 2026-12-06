#include "TypeChecker.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <functional>
#include <iterator>
#include <limits>
#include <optional>

namespace primec::semantics {

bool TypeChecker::validateEntry() {
  auto failEntryDiagnostic = [&](std::string message, const Definition *def = nullptr) -> bool {
    if (def != nullptr) {
      return diagnostics_.failDefinitionDiagnostic(*def, std::move(message));
    }
    return diagnostics_.failUncontextualizedDiagnostic(std::move(message));
  };
  const auto &entryMetadata = state_.validationPlan->entry;
  auto entryIt =
      entryMetadata.declared ? state_.defMap.find(entryMetadata.fullPath) : state_.defMap.end();
  if (entryIt == state_.defMap.end()) {
    return failEntryDiagnostic("missing entry definition " + entryMetadata.fullPath);
  }
  const auto &entryParams = state_.paramsByDef[entryMetadata.fullPath];
  if (!entryParams.empty()) {
    if (entryParams.size() != 1) {
      return failEntryDiagnostic("entry definition must take a single array<string> parameter: " +
                                     entryMetadata.fullPath,
                                 entryIt->second);
    }
    const ParameterInfo &param = entryParams.front();
    if (param.binding.typeName != "array" || param.binding.typeTemplateArg != "string") {
      return failEntryDiagnostic("entry definition must take a single array<string> parameter: " +
                                     entryMetadata.fullPath,
                                 entryIt->second);
    }
    if (param.defaultExpr != nullptr) {
      return failEntryDiagnostic(
          "entry parameter does not allow a default value: " + entryMetadata.fullPath,
          entryIt->second);
    }
  }
  return true;
}

} // namespace primec::semantics
