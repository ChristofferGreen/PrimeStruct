#include "core/IrLowererHirProgramView.h"
#include "pipeline/IrLowererLowerLocalsSetup.h"
#include "core/IrLowererHirDefinitionView.h"

#include <memory>

#include "bindings/IrLowererStorageResolution.h"

namespace primec::ir_lowerer {

bool runLowerLocalsSetup(
    std::vector<std::string> &stringTable,
    IrFunction &function,
    const HirProgramView &program,
    const HirDefinitionView &entryDef,
    const std::string &entryPath,
    const std::unordered_map<std::string, HirDefinitionPtr> &defMap,
    const std::unordered_map<std::string, std::string> &importAliases,
    const std::unordered_set<std::string> &structNames,
    const std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByName,
    SetupLocalsOrchestration &setupLocalsOrchestrationOut,
    std::string &errorOut) {
  auto entryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup =
      std::make_shared<EntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup>();
  if (!buildProgramEntryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup(
          stringTable,
          function,
          program,
          entryDef,
          entryPath,
          defMap,
          importAliases,
          structNames,
          structFieldInfoByName.size(),
          [&](const AppendStructLayoutFieldFn &appendStructLayoutField) {
            appendStructLayoutFieldsFromFieldBindings(
                structFieldInfoByName, defMap, appendStructLayoutField);
          },
          *entryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup,
          errorOut)) {
    return false;
  }

  populateSetupLocalsOrchestration(
      *entryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup,
      setupLocalsOrchestrationOut);
  setupLocalsOrchestrationOut.ownedSetup =
      std::move(entryReturnRuntimeEntrySetupMathTypeStructAndUninitializedResolutionSetup);
  return true;
}

} // namespace primec::ir_lowerer
