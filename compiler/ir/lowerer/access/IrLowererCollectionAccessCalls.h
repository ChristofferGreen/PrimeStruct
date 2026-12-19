#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <vector>

#include "collections/IrLowererKeyValueDirectHelper.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// The queries and emitters the lowering of the collection access calls (vector capacity, key-value insert, `at` and
// `at_unsafe` of vectors, arrays and key-value maps, vector count and capacity) needs, so it does not capture the
// expression lowerer.
struct CollectionAccessServices {
  const KeyValueCallServices &keyValue;
  std::vector<IrInstruction> &instructions;
  std::string &error;
  ExprLocalsValueKindFn inferExprKind;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  std::function<int32_t()> allocTempLocal;
  std::function<void()> emitArrayIndexOutOfBounds;
  std::function<void()> emitMapKeyNotFound;
  std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      resolveStringTableTarget;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
};

// Lowers a call that no earlier rule of `emitExpr` handled: the collection access rules in order (the variadic entry
// constructor error, vector `capacity`, key-value insert, method and plain element access, bare key-value access,
// vector `count` and `capacity`). A call none of them covers is an error. Returns false with `services.error` set on
// failure.
bool lowerCollectionAccessCall(const CollectionAccessServices &services,
                               const HirExprView &expr,
                               const LocalMap &localsIn);

} // namespace primec::ir_lowerer
