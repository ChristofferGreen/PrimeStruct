#pragma once

#include <memory>
#include <string>
#include <utility>

#include "primec/hir/Hir.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

// The HIR of a hand-built binding or expression: one function with a local, or an expression, for each node id given, typed
// from the type text. The binding adapters answer a binding from the HIR in scope, so a test that builds the bindings by
// hand keeps a scope of this kind alive while it asks them. The scope is the thread's scope until the object is destroyed.
class HirNodeTypesScope {
public:
  HirNodeTypesScope() {
    primec::HirFunction function;
    function.id = 1;
    module_.defTable.push_back({primec::HirDefKind::Function, 0});
    module_.functions.push_back(std::move(function));
  }

  HirNodeTypesScope &local(uint64_t semanticNodeId, const std::string &typeText) {
    primec::HirLocalDecl decl;
    decl.localId = static_cast<primec::LocalId>(module_.functions.front().locals.size() + 1);
    decl.typeId = module_.types.internFromText(typeText, module_.symbols);
    decl.semanticNodeId = semanticNodeId;
    module_.functions.front().locals.push_back(std::move(decl));
    return *this;
  }

  HirNodeTypesScope &expr(uint64_t semanticNodeId, const std::string &typeText) {
    primec::HirExpr value;
    value.semanticNodeId = semanticNodeId;
    value.typeId = module_.types.internFromText(typeText, module_.symbols);
    module_.exprs.push_back(std::move(value));
    return *this;
  }

  // Installs the scope once every node is added.
  void install() {
    scope_ = std::make_unique<primec::ir_lowerer::HirLoweringScope>(&module_);
  }

private:
  primec::HirModule module_;
  std::unique_ptr<primec::ir_lowerer::HirLoweringScope> scope_;
};
