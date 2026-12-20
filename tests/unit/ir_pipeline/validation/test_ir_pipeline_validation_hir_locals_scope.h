#pragma once

#include <memory>
#include <string>
#include <utility>

#include "primec/frontend/SemanticProduct.h"
#include "primec/hir/Hir.h"
#include "primec/hir/HirCallTargets.h"
#include "primec/hir/HirAstFacts.h"
#include "tests/support/ir_lowerer/IrLowererHirFacts.h"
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

  HirNodeTypesScope &
  local(uint64_t semanticNodeId, const std::string &typeText, bool hasExplicitType = false) {
    primec::HirLocalDecl decl;
    decl.localId = static_cast<primec::LocalId>(module_.functions.front().locals.size() + 1);
    decl.typeId = module_.types.internFromText(typeText, module_.symbols);
    decl.semanticNodeId = semanticNodeId;
    decl.hasExplicitType = hasExplicitType;
    module_.functions.front().locals.push_back(std::move(decl));
    return *this;
  }

  // The AST facts of the program, which carry the order its return types resolve in.
  HirNodeTypesScope &astFacts(const primec::Program &program) {
    primec::publishAstNodeFacts(program, module_);
    return *this;
  }

  HirNodeTypesScope &expr(uint64_t semanticNodeId, const std::string &typeText) {
    primec::HirExpr value;
    value.semanticNodeId = semanticNodeId;
    value.typeId = module_.types.internFromText(typeText, module_.symbols);
    module_.exprs.push_back(std::move(value));
    return *this;
  }

  // A function with the path and the return type, for the definitions a lowering asks the HIR about.
  HirNodeTypesScope &function(const std::string &fullPath,
                              const std::string &returnTypeText,
                              bool returnsBuiltinMap = false) {
    primec::HirFunction function;
    function.id = static_cast<primec::DefId>(module_.defTable.size() + 1);
    function.fullPathId = module_.symbols.intern(fullPath);
    function.returnTypeId = module_.types.internFromText(returnTypeText, module_.symbols);
    function.returnsBuiltinMap = returnsBuiltinMap;
    module_.defTable.push_back(
        {primec::HirDefKind::Function, static_cast<uint32_t>(module_.functions.size())});
    module_.defByPath.insert_or_assign(function.fullPathId, function.id);
    module_.functions.push_back(std::move(function));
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

// The published call targets of a hand-built semantic program, as the HIR of the lowering in progress: the lowerer helpers
// that ask for the direct, method or bridge-choice target of a call read them from the HIR in scope. Create it once the
// program holds every fact the test reads; a test that adds facts later calls refresh() again. It is the thread's scope
// until the object is destroyed.
class HirCallTargetsScope {
public:
  explicit HirCallTargetsScope(const primec::SemanticProgram &semanticProgram,
                               const primec::Program *program = nullptr) {
    refresh(semanticProgram, program);
  }
  // With the AST facts of `program` too (the whole-program analyses read them from the same HIR).
  HirCallTargetsScope(const primec::SemanticProgram &semanticProgram,
                      const primec::Program &program)
      : HirCallTargetsScope(semanticProgram, &program) {
  }

  void refresh(const primec::SemanticProgram &semanticProgram,
               const primec::Program *program = nullptr) {
    scope_.reset();
    module_ =
        std::make_unique<primec::HirModule>(primec::makeCallTargetsOnlyHirModule(semanticProgram));
    if (program != nullptr) {
      primec::publishAstNodeFacts(*program, *module_);
    }
    scope_ = std::make_unique<primec::ir_lowerer::HirLoweringScope>(module_.get(), true);
  }

private:
  std::unique_ptr<primec::HirModule> module_;
  std::unique_ptr<primec::ir_lowerer::HirLoweringScope> scope_;
};
