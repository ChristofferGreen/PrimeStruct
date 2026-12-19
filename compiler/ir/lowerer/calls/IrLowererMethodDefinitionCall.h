#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>

#include "calls/IrLowererDirectDefinitionCall.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowering of a method call that resolves to a definition needs, on top of the direct call services.
struct MethodDefinitionCallServices {
  const DirectDefinitionCallServices &direct;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  // Whether `candidate` reads an element of a fresh builtin vector that lives to the end of the statement.
  std::function<bool(const HirExprView &, const LocalMap &)> readsStatementVectorTemporary;
};

// Lowers a method call: the internal soa `field_count` and `field_capacity` reads, and a call whose receiver type
// names a definition (or whose path a direct helper covers), inlined. The error a failed lookup left is restored.
// Returns the result of the rule that handled `expr` (false with the error set on failure), or nothing when `expr`
// is not a method call this resolves and lowering goes on.
std::optional<bool> tryLowerMethodDefinitionCall(const MethodDefinitionCallServices &services,
                                                 const HirExprView &expr,
                                                 const LocalMap &localsIn);

} // namespace primec::ir_lowerer
