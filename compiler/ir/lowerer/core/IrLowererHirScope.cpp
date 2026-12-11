#include "core/IrLowererHirScope.h"

#include <optional>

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
