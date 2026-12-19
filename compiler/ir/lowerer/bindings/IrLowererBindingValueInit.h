#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>

#include "primec/ast/Ast.h"
#include "collections/IrLowererBindingVectorTail.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// The queries and emitters the value initializer of a binding statement needs, so it does not capture the statement
// lowerer.
struct ValueBindingServices {
  std::function<bool(const HirExprView &, const LocalMap &)> emitExpr;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<bool(const HirExprView &, const LocalMap &)> isTemporaryStructCopySource;
  std::function<int32_t()> allocTempLocal;
  // Whether the initializer makes a fresh `soa` for the binding `info`, which then owns its column.
  std::function<bool(const LocalInfo &, const HirExprView &)> initializerMakesFreshSoa;
  // Whether the initializer makes a fresh builtin vector for the binding `info`.
  std::function<bool(const LocalInfo &, const HirExprView &)> initializerMakesFreshBuiltinVector;
  BuiltinVectorBindingServices vectorServices;
};

// Lowers the initializer of a binding that is not a struct copy: a file handle in a scope starts closed, a
// `Reference` binding of a call that returns a `Reference<T>` keeps the address the call yields, the value is stored
// in the binding's slot, and an owned array, `soa`, builtin vector or file handle registers with the innermost scope.
// Adds the binding to `locals` on success.
bool lowerValueBindingInit(const HirExprView &stmt,
                           const HirExprView &init,
                           const HirExprView &bindingTypeExpr,
                           LocalInfo &info,
                           LocalMap &locals,
                           LowerSetupStageState &setupStage,
                           const ValueBindingServices &services,
                           std::string &error);

} // namespace primec::ir_lowerer
