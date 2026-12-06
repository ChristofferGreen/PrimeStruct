#pragma once

#include <cstddef>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/ir_lowerer/IrLowererSemanticProductTargetAdapters.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct MethodFamilyResolutionContext {
  const std::vector<Expr> &args;
  const LocalMap &localsIn;
  const std::unordered_map<std::string, const Definition *> &defMap;
  const std::unordered_set<std::string> &structNames;
  const std::unordered_map<std::string, std::string> &importAliases;
  const ExprLocalsValueKindFn &inferExprKind;
  const ExprStringFn &resolveExprPath;
  const SemanticProgram *semanticProgram = nullptr;
  const SemanticProductIndex *semanticIndex = nullptr;
  const Expr *methodCallExpr = nullptr;
};

// Resolves a definition within an overload (`__ovN`) or template specialization
// (`__t...`) family deterministically by receiver and argument types.
// Returns nullptr cleanly with empty `errorOut` when no candidate matches, or sets
// `errorOut` when multiple candidates remain ambiguously tied.
const Definition *resolveDefinitionFamilyByArityAndTypes(
    const std::string &path,
    size_t argCount,
    bool requireDeclaredArity,
    bool allowImplicitReceiver,
    const MethodFamilyResolutionContext &context,
    std::string &errorOut);

} // namespace primec::ir_lowerer
