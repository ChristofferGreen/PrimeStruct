#include "statements/IrLowererStatementCalls.h"

#include "pipeline/IrLowererLowerStatementsCallsStep.h"
#include "inference/IrLowererSetupTypeCollectionHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "collections/IrLowererVectorRecordLayoutHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

bool lowerCallStatement(const StatementServices &s, const Expr &stmt, const LocalMap &localsIn) {
  const bool lowered = ir_lowerer::runLowerStatementsCallsStep(
      {
          .semanticProgram = s.semanticProgram,
          .semanticIndex = &s.callResolutionAdapters.semanticProductTargets.semanticIndex,
          .inferExprKind =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return s.inferExprKind(valueExpr, valueLocals);
              },
          .inferStructExprPath =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return s.inferStructExprPath(valueExpr, valueLocals);
              },
          .emitExpr =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return s.emitExpr(valueExpr, valueLocals);
              },
          .allocTempLocal = [&]() { return s.allocTempLocal(); },
          .resolveExprPath = [&](const Expr &valueExpr) { return s.resolveExprPath(valueExpr); },
          .findDefinitionByPath = [&](const std::string &path) -> const Definition * {
            auto it = s.defMap.find(path);
            return it == s.defMap.end() ? nullptr : it->second;
          },
          .resolveDestroyHelperForStruct = [](const std::string &) -> const Definition * {
            return nullptr;
          },
          .resolveMoveHelperForStruct = [](const std::string &) -> const Definition * {
            return nullptr;
          },
          .isArrayCountCall =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return s.isArrayCountCall(callExpr, callLocals);
              },
          .isStringCountCall =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return s.isStringCountCall(callExpr, callLocals);
              },
          .isVectorCapacityCall =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return s.isVectorCapacityCall(callExpr, callLocals);
              },
          .resolveStructSlotLayout =
              [&](const std::string &structPath, StructSlotLayoutInfo &layoutOut) {
                return s.resolveStructSlotLayout(structPath, layoutOut);
              },
          .resolveMethodCallDefinition =
              [&](const Expr &callExpr, const LocalMap &callLocals) {
                return s.resolveMethodCallDefinition(callExpr, callLocals);
              },
          .resolveDefinitionCall =
              [&](const Expr &callExpr) { return s.resolveDefinitionCall(callExpr); },
          .getReturnInfo =
              [&](const std::string &definitionPath, ReturnInfo &returnInfo) {
                return s.getReturnInfo(definitionPath, returnInfo);
              },
          .emitInlineDefinitionCall =
              [&](const Expr &callExpr,
                  const Definition &callee,
                  const LocalMap &callLocals,
                  bool expectValue) {
                return s.emitInlineDefinitionCall(callExpr, callee, callLocals, expectValue);
              },
          .emitArrayIndexOutOfBounds = [&]() { s.emitArrayIndexOutOfBounds(); },
          .emitVectorCapacityExceeded = [&]() { s.emitVectorCapacityExceeded(); },
          .emitVectorPopOnEmpty = [&]() { s.emitVectorPopOnEmpty(); },
          .emitVectorIndexOutOfBounds = [&]() { s.emitVectorIndexOutOfBounds(); },
          .emitVectorReserveNegative = [&]() { s.emitVectorReserveNegative(); },
          .emitVectorReserveExceeded = [&]() { s.emitVectorReserveExceeded(); },
          .emitPushedVectorCopy = s.emitPushedVectorCopy,
          .emitPushedStructCopy =
              [&](int32_t destPtrLocal,
                  int32_t srcPtrLocal,
                  const std::string &structPath,
                  const LocalMap &callLocals) {
                bool ranCopyHelper = false;
                return ir_lowerer::emitStructCopyHelpersFromPtrs(
                    destPtrLocal,
                    srcPtrLocal,
                    structPath,
                    [&](const std::string &path) -> const Definition * {
                      auto copyIt = s.defMap.find(path + "/Copy");
                      return copyIt == s.defMap.end() ? nullptr : copyIt->second;
                    },
                    [&](const std::string &path, StructSlotLayoutInfo &layoutOut) {
                      return s.resolveStructSlotLayout(path, layoutOut);
                    },
                    [&]() { return s.allocTempLocal(); },
                    s.function.instructions,
                    callLocals,
                    s.emitInlineDefinitionCall,
                    ranCopyHelper,
                    s.error);
              },
          .isResultOkSumArgument =
              [&](const Expr &valueExpr) { return s.sumHelpers.isLegacyResultOkCall(valueExpr); },
          .emitResultOkArgument = [&](const Expr &okArg,
                                      const std::string &structPath,
                                      const LocalMap &callLocals) -> std::optional<bool> {
            return s.sumHelpers.emitLegacyResultOkAsSumPointer(okArg, structPath, callLocals);
          },
          .isTemporaryStructSource =
              [&](const Expr &valueExpr, const LocalMap &valueLocals) {
                return s.stateOut.isTemporaryStructCopySource(valueExpr, valueLocals);
              },
          .resolveDroppedVectorElementStructPath = s.resolveDroppedVectorElementStructPath,
          .emitStructDestroyFromPtr = s.emitStructDestroyFromPtr,
          .resolveVectorRecordElementTypeText = [&](const std::string &structPath) -> std::string {
            const auto recordIt = s.defMap.find(structPath);
            if (recordIt == s.defMap.end() || recordIt->second == nullptr ||
                recordIt->second->instanceOfTemplate != vectorBackingTypePath() ||
                recordIt->second->instanceTemplateArgs.size() != 1) {
              return {};
            }
            return recordIt->second->instanceTemplateArgs.front();
          },
          .instructions = &s.function.instructions,
      },
      stmt,
      localsIn,
      s.error);
  if (!lowered && s.error.empty()) {
    s.error = "IR lower return-emit statements call step failed without diagnostic";
  }
  return lowered;
}

} // namespace primec::ir_lowerer
