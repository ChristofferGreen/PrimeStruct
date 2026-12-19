#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>

#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "results/IrLowererPackedResultPayload.h"
#include "results/IrLowererResultHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowering of `Result.map`, `Result.and_then` and `Result.map2` needs: the function being built, the Result
// queries and the emitters. Built once per lowering; the emitters are references because the expression lowerer
// assigns them after the services exist.
struct ResultCombinatorServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  int32_t &nextLocal;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const Int32ProviderFn &allocTempLocal;
  const LowerReturnEmitStructCopyFn &emitStructCopyFromPtrs;
  const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  const PackedResultPayloadServices &payloadServices;
};

// `Result.map(result, lambda)`, `Result.and_then(result, lambda)` and `Result.map2(left, right, lambda)` over packed
// Results: the lambda's parameters are bound to the payload locals, its value is emitted on the success path, and an
// error is handed on as it is. Returns nothing when `expr` is none of them, true when emitted, and false with the
// error set on failure.
std::optional<bool> tryEmitResultCombinatorCall(const ResultCombinatorServices &services,
                                                const HirExprView &expr,
                                                const LocalMap &localsIn);

} // namespace primec::ir_lowerer
