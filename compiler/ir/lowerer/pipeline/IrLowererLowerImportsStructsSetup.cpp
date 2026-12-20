#include "core/IrLowererHirProgramView.h"
#include "pipeline/IrLowererLowerImportsStructsSetup.h"
#include "core/IrLowererHirDefinitionView.h"

#include <functional>

#include "structs/IrLowererStructLayoutHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/frontend/FrontendSyntax.h"

namespace primec::ir_lowerer {

bool runLowerImportsStructsSetup(
    const HirProgramView &program,
    IrModule &outModule,
    std::unordered_map<std::string, HirDefinitionPtr> &defMapOut,
    std::unordered_set<std::string> &structNamesOut,
    std::unordered_map<std::string, std::string> &importAliasesOut,
    std::unordered_map<std::string, std::vector<LayoutFieldBinding>> &structFieldInfoByNameOut,
    std::string &errorOut) {
  defMapOut.clear();
  structNamesOut.clear();
  importAliasesOut.clear();
  structFieldInfoByNameOut.clear();

  buildDefinitionMapAndStructNames(program.definitions, defMapOut, structNamesOut);
  importAliasesOut = buildImportAliasesFromProgram(program.imports, program.definitions, defMapOut);

  auto resolveStructTypePath = [&](const std::string &typeName, const std::string &namespacePrefix) -> std::string {
    return resolveStructTypePathCandidateFromScope(typeName, namespacePrefix, structNamesOut, importAliasesOut);
  };

  if (!collectStructLayoutFieldBindingsFromProgramContext(
          program,
          structNamesOut,
          resolveStructTypePath,
          defMapOut,
          importAliasesOut,
          structFieldInfoByNameOut,
          errorOut)) {
    return false;
  }

  std::unordered_map<std::string, IrStructLayout> layoutCache;
  std::unordered_set<std::string> layoutStack;
  std::function<bool(const HirDefinitionView &, IrStructLayout &)> computeStructLayout;
  computeStructLayout = [&](const HirDefinitionView &def, IrStructLayout &layoutOut) -> bool {
    auto computeUncachedLayout = [&](IrStructLayout &layout, std::string &layoutError) -> bool {
      return computeStructLayoutFromFieldInfo(
          def,
          structFieldInfoByNameOut,
          resolveStructTypePath,
          defMapOut,
          computeStructLayout,
          layout,
          layoutError);
    };
    return computeStructLayoutWithCache(
        def.fullPath, layoutCache, layoutStack, computeUncachedLayout, layoutOut, errorOut);
  };

  if (!appendProgramStructLayouts(
          program, defMapOut, computeStructLayout, outModule.structLayouts, errorOut)) {
    return false;
  }

  return true;
}

} // namespace primec::ir_lowerer
