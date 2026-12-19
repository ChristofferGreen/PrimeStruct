#pragma once

#include "primec/ast/Ast.h"
#include "primec/hir/Hir.h"

namespace primec {

// Fills `HirModule::astNodes`, `astCallables` and `astNodeIdConflicts` from the AST the module was lowered from:
// every `Expr` with a `semanticNodeId` in the definitions and executions of `program`, with the facts the typed HIR
// nodes do not keep (see `HirAstNode`), and one `HirAstCallable` per definition and execution in program order with
// the call graph and effect facts the whole-program analyses of the lowerer read. `lowerAstToHir` calls it; a test
// that builds a program by hand calls it to give a module those facts.
void publishAstNodeFacts(const Program &program, HirModule &module);

} // namespace primec
