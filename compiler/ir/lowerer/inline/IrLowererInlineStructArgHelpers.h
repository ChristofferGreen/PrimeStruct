#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// Initializes an `array<T>` field from a call that returns an array (arg, srcArrayLocal, destPtrLocal, field,
// emitViewCopy); returns false when `arg` is no such call (makeReturnedArrayFieldInit, IrLowererReturnedArray.h).
using ReturnedArrayFieldInitFn = std::function<bool(const HirExprView &,
                                                    int32_t,
                                                    int32_t,
                                                    const StructSlotFieldInfo &,
                                                    const std::function<bool()> &)>;

using ResolveInlineStructSlotLayoutFn = std::function<bool(const std::string &, StructSlotLayoutInfo &)>;
using InferInlineStructExprPathFn =
    std::function<std::string(const HirExprView &, const LocalMap &)>;
using InferInlineStructFieldLocalInfoFn =
    std::function<bool(const HirExprView &, const LocalMap &, LocalInfo &, std::string &)>;
using EmitInlineStructCopySlotsFn = std::function<bool(int32_t, int32_t, int32_t)>;

bool emitInlineStructDefinitionArguments(
    const std::string &calleePath,
    const HirExprViewRange &params,
    const std::vector<const Expr *> &orderedArgs,
    const LocalMap &callerLocals,
    bool requireValue,
    int32_t &nextLocal,
    const ResolveInlineStructSlotLayoutFn &resolveStructSlotLayout,
    const ExprLocalsValueKindFn &inferExprKind,
    const InferInlineStructExprPathFn &inferStructExprPath,
    const ExprLocalsPredicateFn &emitExpr,
    const InferInlineStructFieldLocalInfoFn &inferFieldLocalInfo,
    const EmitInlineStructCopySlotsFn &emitStructCopySlots,
    const Int32ProviderFn &allocTempLocal,
    const EmitInstructionFn &emitInstruction,
    std::string &error,
    std::optional<int32_t> destBaseLocal = std::nullopt,
    // Runs the `Copy` helpers for a field initialized from an
    // existing place: (destPtrLocal, srcPtrLocal, field).
    const std::function<bool(int32_t, int32_t, const StructSlotFieldInfo &)> &emitPlaceCopyHelpers =
        {},
    // Whether a field's argument is a temporary the field takes over rather than a place it
    // copies; shouldDisarmStructCopySourceExpr when unset.
    const std::function<bool(const HirExprView &, const LocalMap &)> &isTemporaryCopySource = {},
    // Initializes an `array<T>` field from a call that returns an array (arg, srcArrayLocal, destPtrLocal,
    // field, emitViewCopy): takes an owned buffer over instead of cloning it; returns false when `arg` is no such
    // call. `emitViewCopy` copies a result that views a place with its elements' copy code (emitReturnedArrayFieldInit).
    const ReturnedArrayFieldInitFn &emitReturnedArrayFieldInit = {});

bool emitInlineStructDefinitionArguments(const std::string &calleePath,
                                         const std::vector<const Expr *> &orderedArgs,
                                         const LocalMap &callerLocals,
                                         bool requireValue,
                                         int32_t &nextLocal,
                                         const ResolveInlineStructSlotLayoutFn &resolveStructSlotLayout,
                                         const ExprLocalsValueKindFn &inferExprKind,
                                         const InferInlineStructExprPathFn &inferStructExprPath,
                                         const ExprLocalsPredicateFn &emitExpr,
                                         const EmitInlineStructCopySlotsFn &emitStructCopySlots,
                                         const Int32ProviderFn &allocTempLocal,
                                         const EmitInstructionFn &emitInstruction,
                                         std::string &error);

} // namespace primec::ir_lowerer
