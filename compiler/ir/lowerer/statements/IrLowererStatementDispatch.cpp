#include "core/IrLowererFunctionEmitter.h"
#include "statements/IrLowererStatementDispatch.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include "core/IrLowererMadeStructNames.h"

#include <algorithm>

#include "bindings/IrLowererBindingStatement.h"
#include "statements/IrLowererBuiltinStatements.h"
#include "collections/IrLowererKeyValueHelperCanonicalization.h"
#include "statements/IrLowererReturnStatement.h"
#include "statements/IrLowererStatementCalls.h"
#include "statements/IrLowererStorageStatements.h"
#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererLocalDebugNames.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "collections/IrLowererReturnedArray.h"
#include "flow/IrLowererScopeCleanup.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

using StatementRule = std::optional<bool> (*)(const StatementServices &,
                                              const HirExprView &,
                                              LocalMap &);

// A string literal statement has no value to lower.
std::optional<bool>
tryRejectStringLiteralStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &) {
  if (!stmt.isBinding && stmt.kind() == HirExprKind::StringLiteral) {
    s.error = "native backend does not support string literal statements";
    return false;
  }
  return std::nullopt;
}

std::optional<bool>
tryLowerLoopStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  for (const auto &loopRule : {&tryEmitLoopStatement,
                               &tryEmitWhileStatement,
                               &tryEmitForStatement,
                               &tryEmitRepeatStatement}) {
    if (const std::optional<bool> loopResult = loopRule(stmt, localsIn, s.loopStatementServices);
        loopResult.has_value()) {
      return loopResult;
    }
  }
  return std::nullopt;
}

std::optional<bool> tryLowerExpressionStatement(const StatementServices &s,
                                                const HirExprView &stmt,
                                                LocalMap &localsIn) {
  return tryEmitExprStatement(s.exprStatementServices, stmt, localsIn);
}

} // namespace

bool lowerStatement(const StatementServices &s, const HirExprView &stmtInput, LocalMap &localsIn) {
  // A statement with no spelling to rewrite is read from the HIR as it is.
  std::optional<HirBuiltExpr> normalizedStmt;
  if (needsKeyValueHelperCanonicalization(s, stmtInput)) {
    normalizedStmt = stmtInput.toExpr();
    canonicalizeExplicitBuiltinKeyValueHelpers(s, *normalizedStmt);
  }
  const HirExprView stmt = normalizedStmt.has_value() ? HirExprView(*normalizedStmt) : stmtInput;
  static constexpr StatementRule Rules[] = {&tryRejectStringLiteralStatement,
                                            &tryLowerBindingStatement,
                                            &tryLowerUninitializedInitDropStatement,
                                            &tryLowerUninitializedTakeStatement,
                                            &tryLowerPrintPathSpaceStatement,
                                            &tryLowerPickStatement,
                                            &tryLowerReturnStatement,
                                            &tryLowerMatchIfStatement,
                                            &tryLowerLoopStatement,
                                            &tryLowerExpressionStatement};
  for (const StatementRule rule : Rules) {
    if (const std::optional<bool> result = rule(s, stmt, localsIn); result.has_value()) {
      return *result;
    }
  }
  return lowerCallStatement(s, stmt, localsIn);
}

bool emitStatementWithTemporaries(const StatementServices &s,
                                  const HirExprView &stmt,
                                  LocalMap &localsIn) {
  const size_t firstTemporary = s.setupStage.statementTemporaryDrops.size();
  const size_t firstInstruction =
      IrLowererFunctionEmitter(s.function.instructions).currentPosition();
  const size_t firstDebugEntry = s.function.localDebugSlots.size();
  const int32_t firstStatementSlot = s.setupStage.nextLocal;
  // `return(c)` of an array local that owns a heap buffer, or of a call that returns one, passes the ownership on
  // to the caller (IrLowererReturnedArray.h).
  const bool returnsOwnedArray = isReturnCall(stmt) && stmt.args().size() == 1 &&
                                 s.activeInlineContext != nullptr &&
                                 s.activeInlineContext->ownedResultFlagLocal >= 0;
  // `return(value.field)` of an array field the expansion owns returns the field's buffer from a hidden local.
  std::optional<HirBuiltExpr> fieldReturn;
  LocalMap fieldReturnLocals;
  if (returnsOwnedArray) {
    const HirExprView returned = stmt.args().front();
    const auto returnedIt =
        returned.kind() == HirExprKind::Name ? localsIn.find(returned.name()) : localsIn.end();
    int32_t fieldArrayLocal = -1;
    if (returnedIt != localsIn.end()) {
      ir_lowerer::emitReturnedArrayHandoff(
          s.function.instructions, returnedIt->second, s.activeInlineContext->ownedResultFlagLocal);
      ir_lowerer::emitReturnedArrayViewHandoff(s.function.instructions,
                                               localsIn,
                                               returnedIt->second,
                                               s.activeInlineContext->ownedResultFlagLocal);
    } else if (fieldArrayLocal = ir_lowerer::emitReturnedArrayFieldHandoff(
                   s.function.instructions,
                   [&]() { return s.allocTempLocal(); },
                   returned,
                   localsIn,
                   s.resolveStructSlotLayout,
                   s.activeInlineContext->ownedResultFlagLocal);
               fieldArrayLocal >= 0) {
      LocalInfo fieldArrayInfo;
      fieldArrayInfo.kind = LocalInfo::Kind::Value;
      fieldArrayInfo.valueKind = LocalInfo::ValueKind::Int64;
      fieldArrayInfo.index = fieldArrayLocal;
      const std::string hiddenName = "__returned_field_array_" + std::to_string(fieldArrayLocal);
      fieldReturnLocals = localsIn;
      fieldReturnLocals.emplace(hiddenName, fieldArrayInfo);
      HirBuiltExpr nameExpr;
      nameExpr.setKind(HirExprKind::Name);
      nameExpr.setName(hiddenName);
      markLowererMadeLocalName(nameExpr, fieldReturnLocals);
      fieldReturn = stmt.toExpr();
      fieldReturn->mutableArgs().front() = std::move(nameExpr);
    } else if (s.activeInlineContext->resultOwnsLiteralElements &&
               ir_lowerer::isArrayLiteralExpr(returned)) {
      // The literal's elements are temporaries of this expansion: the caller owns them with the frame array.
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::PushI32,
                static_cast<uint64_t>(ir_lowerer::OwnedArrayLocalFlag::Elements));
      IrLowererFunctionEmitter(s.function.instructions)
          .emit(IrOpcode::StoreLocal,
                static_cast<uint64_t>(s.activeInlineContext->ownedResultFlagLocal));
    } else if (returned.kind() == HirExprKind::Call && !returned.isBinding &&
               !returned.isMethodCall) {
      HirDefinitionPtr returnedCallee = s.resolveDefinitionCall(returned);
      s.activeInlineContext->forwardDefPath =
          returnedCallee != nullptr ? returnedCallee->fullPath : std::string{};
    }
  }
  const size_t previousStatementScopeFloor = s.setupStage.statementScopeFloor;
  s.setupStage.statementScopeFloor =
      s.setupStage.fileScopeStack.empty() ? 0 : s.setupStage.fileScopeStack.size() - 1;
  ++s.setupStage.statementNesting;
  const bool lowered = fieldReturn.has_value() ? lowerStatement(s, *fieldReturn, fieldReturnLocals)
                                               : lowerStatement(s, stmt, localsIn);
  --s.setupStage.statementNesting;
  s.setupStage.statementScopeFloor = previousStatementScopeFloor;
  if (returnsOwnedArray && s.activeInlineContext != nullptr) {
    s.activeInlineContext->forwardDefPath.clear();
  }
  if (lowered && stmt.isBinding && s.setupStage.userSourceColumns &&
      s.setupStage.inlineDebugDepth == 0) {
    recordBindingDebugSlots(
        s.function, stmt, localsIn, firstInstruction, s.resolveStructSlotLayout);
  }
  if (lowered && s.setupStage.userSourceColumns && s.setupStage.inlineDebugDepth == 0) {
    ir_lowerer::recordStatementTemporarySlots(
        s.function, firstDebugEntry, firstStatementSlot, s.setupStage.nextLocal);
  }
  while (s.setupStage.statementTemporaryDrops.size() > firstTemporary) {
    const int32_t scopeEntry = s.setupStage.statementTemporaryDrops.back();
    s.setupStage.statementTemporaryDrops.pop_back();
    if (!lowered || isReturnCall(stmt)) {
      continue;
    }
    for (auto &scope : s.fileScopeStack) {
      const auto found = std::find(scope.begin(), scope.end(), scopeEntry);
      if (found == scope.end()) {
        continue;
      }
      scope.erase(found);
      const LowerSetupStageState::DropEntry entry =
          s.setupStage.dropEntries[static_cast<size_t>(-scopeEntry - 1)];
      (void)emitDropEntryCleanup(entry, s.scopeCleanupServices);
      break;
    }
  }
  return lowered;
}

} // namespace primec::ir_lowerer
