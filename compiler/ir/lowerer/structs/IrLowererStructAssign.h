#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <string>
#include <unordered_map>

#include "pipeline/IrLowererLowerSetupStage.h"
#include "structs/IrLowererLowerSumHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// The queries and emitters the assignment of a struct value (and of the builtin vector, `array<T>` and sum values
// that are copied like one) needs, so it does not capture the expression lowerer.
struct StructAssignServices {
  LowerSetupStageState &setupStage;
  SumHelpersContext &sumHelpers;
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  std::string &error;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  ResolveStructFieldSlotFn resolveStructFieldSlot;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<int32_t()> allocTempLocal;
  std::function<bool(int32_t, int32_t, int32_t)> emitStructCopySlots;
  std::function<bool(int32_t, int32_t, int32_t)> emitStructCopyFromPtrs;
  std::function<bool(const LowerSetupStageState::DropEntry &)> emitBuiltinVectorDrop;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  std::function<bool(const HirExprView &, const LocalMap &)> isTemporaryStructCopySource;
  std::function<void()> emitArrayIndexOutOfBounds;
};

// Emits `*destPtrLocal = *srcPtrLocal` for the `slotCount` slots of a value of `structPath`, running what the value
// needs: the copy helpers, the destroy of the value it replaces (skipped when the drop flag in `destDropFlagLocal`,
// if there is one, says the target holds nothing), and the take-over of a temporary `rhsExpr`. The path names the
// special targets of IrLowererOperatorConversionsAndCallsHelpers.h (builtin vector local or field, `array<T>` local
// or field). Returns false with `services.error` set when a helper fails.
bool emitStructAssign(const StructAssignServices &services,
                      const LocalMap &locals,
                      int32_t destPtrLocal,
                      int32_t srcPtrLocal,
                      int32_t slotCount,
                      const std::string &structPath,
                      const HirExprView &rhsExpr,
                      int32_t destDropFlagLocal);

} // namespace primec::ir_lowerer
