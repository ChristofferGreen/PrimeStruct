#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <vector>

#include "collections/IrLowererKeyValueDirectHelper.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// The queries and emitters the lowering of the primitive defaults, builtin element access, `count` and `capacity`
// calls needs, so it does not capture the expression lowerer.
struct CountAccessServices {
  const KeyValueCallServices &keyValue;
  std::vector<IrInstruction> &instructions;
  std::string &error;
  ExprLocalsValueKindFn inferExprKind;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::function<LocalInfo::ValueKind(const std::string &)> valueKindFromTypeName;
  std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      resolveStringTableTarget;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  ExprLocalsPredicateFn isArrayCountCall;
  ExprLocalsPredicateFn isVectorCapacityCall;
  ExprLocalsPredicateFn isStringCountCall;
  ExprLocalsPredicateFn isEntryArgsName;
  std::function<void()> emitArrayIndexOutOfBounds;
  std::function<int32_t()> allocTempLocal;
  std::function<void()> emitStringIndexOutOfBounds;
};

// Lowers a call to a definition-free builtin: the default value of a primitive type, the builtin element access
// (`at`, `at_unsafe`), `count` of strings, and `count` and `capacity` of arrays, vectors and entry arguments. Returns
// the result of the rule that handled `expr` (false with `services.error` set on failure), or nothing when no rule
// applies and lowering goes on.
std::optional<bool> tryLowerCountAccessCall(const CountAccessServices &services,
                                            const HirExprView &expr,
                                            const LocalMap &localsIn);

} // namespace primec::ir_lowerer
