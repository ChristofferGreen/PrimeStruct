#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>

#include "pipeline/IrLowererLowerExprEmitSetup.h"
#include "pipeline/IrLowererLowerReturnCallsSetup.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "results/IrLowererPackedResultPayload.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowering of the `Result` accessors, the file calls, the gpu builtins and the buffer builtins needs: the
// function being built, the call and type queries (shared with the packed Result payload classification) and the
// emitters. Built once per lowering; the emitters are references because the expression lowerer assigns them after
// the services exist.
struct ResultFileCallServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  const PackedResultPayloadServices &queries;
  const ExprLocalsPredicateFn &emitExpr;
  const Int32ProviderFn &allocTempLocal;
  const ResolveDefinitionCallFn &resolveDefinitionCall;
  const ResolveResultExprInfoWithLocalsFn &resolveResultExprInfo;
  const LowerReturnEmitInlineDefinitionCallFn &emitInlineDefinitionCall;
  const LowerReturnCallsEmitFileErrorWhyFn &emitFileErrorWhy;
  const LowerExprEmitUploadPassthroughCallFn &emitUploadPassthroughCall;
  const LowerExprEmitReadbackPassthroughCallFn &emitReadbackPassthroughCall;
  InternRuntimeErrorStringFn internString;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
  std::function<LocalInfo::Kind(const HirExprView &)> bindingKind;
  std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      resolveStringTableTarget;
  ExprLocalsPredicateFn isEntryArgsName;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
};

// Tries, in order, `Result.ok`, `Result.error`, `Result.why` (and the file error's `why`), `File` opened by view,
// `File` constructors, `File` handle methods (`write`, `write_line`, `close`), the gpu builtin loads, upload and
// readback, and the buffer builtins. Returns nothing when `expr` is none of them, true when emitted, and false with
// the error set on failure.
std::optional<bool> tryEmitResultFileCall(const ResultFileCallServices &services,
                                          const HirExprView &expr,
                                          const LocalMap &localsIn);

} // namespace primec::ir_lowerer
