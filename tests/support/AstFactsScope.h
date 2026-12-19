#pragma once

#include <memory>

#include "primec/ast/Ast.h"
#include "primec/hir/Hir.h"
#include "primec/hir/HirAstFacts.h"
#include "tests/support/ir_lowerer/IrLowererHirScope.h"

namespace primec::testing {

// The AST facts of a hand-built program (`publishAstNodeFacts`: the call graph, the effects transforms, the template
// instances) as the HIR of the lowering in progress. The whole-program analyses of the lowerer read them from the HIR in
// scope, so a test that calls one on a program it built keeps this object alive while it does. It is the thread's scope
// until the object is destroyed; the program must not change while it is.
class AstFactsScope {
public:
  explicit AstFactsScope(const Program &program) : module_(std::make_unique<HirModule>()) {
    publishAstNodeFacts(program, *module_);
    scope_ = std::make_unique<ir_lowerer::HirLoweringScope>(module_.get(), true);
  }

private:
  std::unique_ptr<HirModule> module_;
  std::unique_ptr<ir_lowerer::HirLoweringScope> scope_;
};

} // namespace primec::testing
