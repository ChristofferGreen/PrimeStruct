#include "core/IrLowererFunctionEmitter.h"
#include "statements/IrLowererStorageStatements.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "statements/IrLowererReturnShapes.h"
#include "statements/IrLowererReturnStatementPrep.h"
#include "collections/IrLowererReturnedArray.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSemanticTypeText.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "bindings/IrLowererStorageResolution.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

std::optional<bool> tryLowerUninitializedInitDropStatement(const StatementServices &s,
                                                           const HirExprView &stmt,
                                                           LocalMap &localsIn) {
  if (isSimpleCallName(stmt, "init") && stmt.args().size() == 2 &&
      stmt.args()[1].kind() == HirExprKind::Name) {
    // The initialized storage (a container slot, for example) owns the value now.
    ir_lowerer::emitReleaseDropFlag(
        localsIn, stmt.args()[1].name(), [&](IrOpcode op, uint64_t imm) {
          IrLowererFunctionEmitter(s.function.instructions).emit(op, imm);
        });
  }
  const auto uninitializedInitDropResult = ir_lowerer::tryEmitUninitializedStorageInitDropStatement(
      stmt,
      localsIn,
      s.function.instructions,
      [&](const HirExprView &storageExpr,
          const LocalMap &valueLocals,
          ir_lowerer::UninitializedStorageAccessInfo &accessOut,
          bool &resolvedOut) {
        return s.resolveUninitializedStorage(storageExpr, valueLocals, accessOut, resolvedOut);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.emitExpr(valueExpr, valueLocals);
      },
      [&](const std::string &structPath, ir_lowerer::StructSlotLayoutInfo &layoutOut) {
        if (HirDefinitionPtr sumDef = s.sumHelpers.resolveSumDefinitionByPath(structPath)) {
          int32_t totalSlots = 0;
          if (!s.sumHelpers.loweredSumSlotCount(*sumDef, totalSlots)) {
            return false;
          }
          layoutOut = {};
          layoutOut.structPath = sumDef->fullPath;
          layoutOut.totalSlots = totalSlots;
          return true;
        }
        return s.resolveStructSlotLayout(structPath, layoutOut);
      },
      [&]() { return s.allocTempLocal(); },
      [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slotCount) {
        return s.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slotCount);
      },
      [&](const HirExprView &callExpr) { return s.resolveDefinitionCall(callExpr); },
      s.error,
      [&](const ir_lowerer::UninitializedStorageAccessInfo &access,
          int32_t valuePtrLocal,
          bool &handledOut) {
        handledOut = false;
        HirDefinitionPtr sumDef =
            s.sumHelpers.resolveSumDefinitionByPath(access.typeInfo.structPath);
        if (sumDef == nullptr) {
          // A struct value dropped from storage (a container slot) runs its destroy helpers.
          const std::string &structPath = access.typeInfo.structPath;
          const auto findDestroyHelper = [&](const std::string &path) {
            return ir_lowerer::findStackDestroyHelper(s.defMap, path);
          };
          const auto resolveLayout = [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
            return s.resolveStructSlotLayout(path, layoutOut);
          };
          if (structPath.empty() || !ir_lowerer::structNeedsDestroyHelpers(
                                        structPath, findDestroyHelper, resolveLayout)) {
            return true;
          }
          handledOut = true;
          if (valuePtrLocal < 0) {
            return true;
          }
          return ir_lowerer::emitStructDestroyHelpersFromPtr(
              valuePtrLocal,
              structPath,
              findDestroyHelper,
              resolveLayout,
              [&]() { return s.allocTempLocal(); },
              s.function.instructions,
              localsIn,
              s.emitInlineDefinitionCall,
              s.error);
        }
        handledOut = true;
        if (valuePtrLocal < 0) {
          return true;
        }
        return s.sumHelpers.emitActiveSumPayloadDestroyFromSumPtr(*sumDef, valuePtrLocal, localsIn);
      },
      s.emitBuiltinVectorSlotInit);
  if (uninitializedInitDropResult == ir_lowerer::UninitializedStorageInitDropEmitResult::Error) {
    return false;
  }
  if (uninitializedInitDropResult == ir_lowerer::UninitializedStorageInitDropEmitResult::Emitted) {
    return true;
  }
  return std::nullopt;
}

std::optional<bool> tryLowerUninitializedTakeStatement(const StatementServices &s,
                                                       const HirExprView &stmt,
                                                       LocalMap &localsIn) {
  const auto uninitializedTakeResult = ir_lowerer::tryEmitUninitializedStorageTakeStatement(
      stmt,
      localsIn,
      s.function.instructions,
      [&](const HirExprView &storageExpr,
          const LocalMap &valueLocals,
          ir_lowerer::UninitializedStorageAccessInfo &accessOut,
          bool &resolvedOut) {
        return s.resolveUninitializedStorage(storageExpr, valueLocals, accessOut, resolvedOut);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.emitExpr(valueExpr, valueLocals);
      });
  if (uninitializedTakeResult == ir_lowerer::UninitializedStorageTakeEmitResult::Error) {
    return false;
  }
  if (uninitializedTakeResult == ir_lowerer::UninitializedStorageTakeEmitResult::Emitted) {
    return true;
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
