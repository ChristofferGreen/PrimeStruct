#pragma once

#include "primec/ast/Ast.h"
#include "primec/hir/Hir.h"

namespace primec::hir_detail {

// Fills `HirModule::astNodes` and `astCallables` from the AST the module was lowered from: every `Expr` with a
// `semanticNodeId` in the definitions and executions of `program`, with the facts the typed HIR nodes do not keep (see
// `HirAstNode`).
void publishAstNodeFacts(const Program &program, HirModule &module);

} // namespace primec::hir_detail
