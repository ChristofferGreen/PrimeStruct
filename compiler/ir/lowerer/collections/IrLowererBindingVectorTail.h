#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <unordered_map>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// The queries and emitters the builtin-vector tail of a binding statement needs, so it does not capture the
// statement lowerer.
struct BuiltinVectorBindingServices {
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  std::function<bool(int32_t, int32_t, int32_t)> emitStructCopySlots;
  std::function<int32_t()> allocTempLocal;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  // Whether `expr` is a struct temporary whose value may be taken over instead of copied.
  std::function<bool(const HirExprView &, const LocalMap &)> isTemporaryStructCopySource;
  // Whether `place` lies inside a vector temporary that ends with the statement.
  std::function<bool(const HirExprView &, const LocalMap &)> isPlaceInStatementVectorTemporary;
};

// Finishes a binding whose local `info` is already stored: a mutable builtin-vector binding initialized from another
// vector place owns a copy of the elements, and a binding that owns its record registers it with the innermost scope
// for destruction. `initMakesFreshVector` says the initializer made a fresh vector. Does nothing for other kinds.
bool lowerBuiltinVectorBindingTail(const HirExprView &stmt,
                                   const HirExprView &init,
                                   const HirExprView &bindingTypeExpr,
                                   LocalInfo &info,
                                   const LocalMap &locals,
                                   bool initMakesFreshVector,
                                   int32_t &nextLocal,
                                   std::vector<IrInstruction> &instructions,
                                   LowerSetupStageState &setupStage,
                                   const BuiltinVectorBindingServices &services,
                                   std::string &error);

} // namespace primec::ir_lowerer
