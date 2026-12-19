#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "calls/IrLowererCallHelpers.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

// What the lowering of a field read (`receiver.field`) needs from the expression lowerer: the function being
// built, the struct queries, and the emitters of the receiver and of the hidden bindings a temporary receiver gets.
// Built once per lowering; the emitters are references because the expression lowerer assigns them after the
// services exist.
struct FieldAccessServices {
  LowerSetupStageState &setupStage;
  const CallResolutionAdapters &callResolutionAdapters;
  std::string &error;
  int32_t &nextLocal;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const Int32ProviderFn &allocTempLocal;
  const LowerReturnEmitInlineDefinitionCallFn &emitInlineDefinitionCall;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  std::function<bool(const std::string &, const std::string &, StructSlotFieldInfo &)>
      resolveStructFieldSlot;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  // The struct path of a call result nobody binds that needs destroying (empty for any other expression).
  std::function<std::string(const HirExprView &, const LocalMap &)> discardedTemporaryStructPath;
  std::function<LocalInfo::ValueKind(const std::string &)> valueKindFromTypeName;
};

// Lowers the field read `expr`: a static field (its initializer), a field of a temporary receiver (a scalar is read
// and the receiver destroyed; a struct, `String` or array field makes the receiver a hidden local of the statement),
// the raw storage bridge of a builtin soa vector, or the field of a struct place. Returns false with the error set
// on failure.
bool emitFieldAccess(const FieldAccessServices &services,
                     const HirExprView &expr,
                     const LocalMap &localsIn);

} // namespace primec::ir_lowerer
