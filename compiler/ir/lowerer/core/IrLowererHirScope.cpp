#include "core/IrLowererHirFacts.h"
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

HirLoweringScope::HirLoweringScope(const HirModule *module, bool replaceOuter) {
  if (!replaceOuter) {
    if (activeHir == nullptr) {
      activeHir = new ActiveHir{module, std::nullopt};
      installed_ = true;
    }
    return;
  }
  outer_ = activeHir;
  activeHir = new ActiveHir{module, std::nullopt};
  replaced_ = true;
}

HirLoweringScope::~HirLoweringScope() {
  if (replaced_) {
    delete activeHir;
    activeHir = static_cast<ActiveHir *>(outer_);
    return;
  }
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
