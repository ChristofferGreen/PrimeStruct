#include "core/IrLowererHirScope.h"

#include <optional>
#include <string>

#include "primec/hir/HirLowerer.h"

namespace primec::ir_lowerer {

namespace {

struct ActiveHir {
  const HirModule *module = nullptr;
  std::optional<HirIndex> index;
};

thread_local ActiveHir *activeHir = nullptr;

} // namespace

HirLoweringScope::HirLoweringScope(const HirModule *module) {
  if (activeHir == nullptr) {
    activeHir = new ActiveHir{module, std::nullopt};
    installed_ = true;
  }
}

HirLoweringScope::HirLoweringScope(const HirModule *module,
                                   const Program &program,
                                   const SemanticProgram *semanticProgram) {
  if (activeHir != nullptr) {
    return;
  }
  if (module == nullptr && semanticProgram != nullptr) {
    auto lowered = std::make_unique<HirModule>();
    std::string error;
    if (lowerAstToHir(program, *semanticProgram, *lowered, error)) {
      owned_ = std::move(lowered);
      module = owned_.get();
    }
  }
  activeHir = new ActiveHir{module, std::nullopt};
  installed_ = true;
}

HirLoweringScope::~HirLoweringScope() {
  if (installed_) {
    delete activeHir;
    activeHir = nullptr;
  }
}

const HirIndex *currentHirIndex() {
  if (activeHir == nullptr || activeHir->module == nullptr) {
    return nullptr;
  }
  if (!activeHir->index.has_value()) {
    activeHir->index.emplace(*activeHir->module);
  }
  return &*activeHir->index;
}

} // namespace primec::ir_lowerer
