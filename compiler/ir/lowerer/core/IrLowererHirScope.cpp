#include "core/IrLowererHirFacts.h"
#include "core/IrLowererHirScope.h"

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>

#include "primec/hir/HirLowerer.h"

namespace primec::ir_lowerer {

namespace {

// A name-only call and the view of it (see `syntheticNamedCall`).
struct SyntheticCall {
  Expr expr;
  std::optional<HirExprView> view;
};

SyntheticCall &makeSyntheticCall(SyntheticCall &slot,
                                 const std::string &name,
                                 const std::string &namespacePrefix) {
  slot.expr = Expr();
  slot.expr.setKind(Expr::Kind::Call);
  slot.expr.setName(name);
  slot.expr.setNamespacePrefix(namespacePrefix);
  slot.view.emplace(slot.expr);
  return slot;
}

struct ActiveHir {
  const HirModule *module = nullptr;
  std::optional<HirIndex> index;
  // Owned by the lowering run: dropped with the scope.
  std::map<std::pair<std::string, std::string>, std::unique_ptr<SyntheticCall>> syntheticCalls;
  std::map<std::string, std::unique_ptr<SyntheticCall>> builtViews;
};

thread_local ActiveHir *activeHir = nullptr;

} // namespace

HirLoweringScope::HirLoweringScope(const HirModule *module) {
  if (activeHir == nullptr) {
    activeHir = new ActiveHir{module, std::nullopt, {}, {}};
    installed_ = true;
  }
}

HirLoweringScope::HirLoweringScope(const HirModule *module, bool replaceOuter) {
  if (!replaceOuter) {
    if (activeHir == nullptr) {
      activeHir = new ActiveHir{module, std::nullopt, {}, {}};
      installed_ = true;
    }
    return;
  }
  outer_ = activeHir;
  activeHir = new ActiveHir{module, std::nullopt, {}, {}};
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

SyntheticNamedCall syntheticNamedCall(const std::string &name, const std::string &namespacePrefix) {
  if (activeHir != nullptr) {
    std::unique_ptr<SyntheticCall> &slot = activeHir->syntheticCalls[{name, namespacePrefix}];
    if (slot == nullptr) {
      slot = std::make_unique<SyntheticCall>();
      makeSyntheticCall(*slot, name, namespacePrefix);
    }
    return SyntheticNamedCall(&*slot->view, nullptr);
  }
  auto owned = std::make_shared<SyntheticCall>();
  makeSyntheticCall(*owned, name, namespacePrefix);
  const HirExprView *view = &*owned->view;
  return SyntheticNamedCall(view, std::move(owned));
}

const HirExprView *scopedBuiltView(const std::string &key, const std::function<Expr()> &make) {
  if (activeHir == nullptr) {
    return nullptr;
  }
  std::unique_ptr<SyntheticCall> &slot = activeHir->builtViews[key];
  if (slot == nullptr) {
    slot = std::make_unique<SyntheticCall>();
    slot->expr = make();
    slot->view.emplace(slot->expr);
  }
  return &*slot->view;
}

} // namespace primec::ir_lowerer
