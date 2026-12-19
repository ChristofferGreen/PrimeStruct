#pragma once

#include <optional>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "bindings/IrLowererStorageResolution.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the lowering of `take` and `borrow` of uninitialized storage and of a call with a body needs: the function
// being built, the storage and struct layout queries, and the emitters of the file scope a body runs in. Built once
// per lowering; the emitters are references because the expression lowerer assigns them after the services exist.
struct StorageAccessServices {
  LowerSetupStageState &setupStage;
  int32_t &nextLocal;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerReturnEmitStatementFn &emitStatement;
  const Int32ProviderFn &allocTempLocal;
  const LowerReturnEmitStructCopyFn &emitStructCopyFromPtrs;
  const ResolveUninitializedStorageAccessFromFieldIndexFn &resolveUninitializedStorage;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  const ActionFn &pushFileScope;
  const ActionFn &popFileScope;
  const LowerReturnEmitFileScopeCleanupFn &emitFileScopeCleanup;
};

// `take(storage)` moves the value out of uninitialized storage (a local, a field or the target of a pointer) and
// `borrow(storage)` yields its address; a moved struct is copied to a fresh record and a moved vector's owner flag in
// its field is cleared. Returns the result of the rule (false with the error set on failure), or nothing when `expr`
// is not a `take` or `borrow` of resolvable storage.
std::optional<bool> tryEmitStorageTakeOrBorrow(const StorageAccessServices &services,
                                               const HirExprView &expr,
                                               const LocalMap &localsIn);

// A call that carries a body (`f(x) { ... }` that is not a block): the call is emitted without it, and the body's
// statements run in a scope of their own with the call's value held. Returns nothing when `expr` has no such body.
std::optional<bool> tryEmitCallWithBody(const StorageAccessServices &services,
                                        const HirExprView &expr,
                                        const LocalMap &localsIn);

} // namespace primec::ir_lowerer
