#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>

#include "calls/IrLowererCallHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"

namespace primec::ir_lowerer {

// What the classification of a vector element read needs: the struct and call queries and the semantic product.
// Built once per lowering.
struct BuiltinVectorElementServices {
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::function<bool(const std::string &, const std::string &, StructSlotFieldInfo &)>
      resolveStructFieldSlot;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
};

// `items[i]` of a builtin vector written inside a `/std/` namespace resolves to the stdlib vector `at` helper (or
// `at_unsafe`, with a generated suffix); the lowerer emits it as the element's own address, so it is a place that
// the vector keeps owning, not a temporary a read destroys. Whether the call `callExpr` to `callee` is such a read.
bool isBuiltinVectorElementHelperCall(const BuiltinVectorElementServices &services,
                                      const HirExprView &callExpr,
                                      const HirDefinitionView &callee,
                                      const LocalMap &locals);

} // namespace primec::ir_lowerer
