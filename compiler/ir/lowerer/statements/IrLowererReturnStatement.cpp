#include "statements/IrLowererReturnStatement.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementContext.h"
#include "core/IrLowererSharedTypes.h"
#include "core/IrLowererHelpers.h"
#include "inline/IrLowererInlineParamHelpers.h"
#include "calls/IrLowererReferenceCallAddress.h"
#include "statements/IrLowererReturnShapes.h"
#include "statements/IrLowererReturnStatementPrep.h"
#include "collections/IrLowererReturnedArray.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSemanticTypeText.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "structs/IrLowererCLayoutStruct.h"
#include "structs/IrLowererStructReturnPathHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"
#include "bindings/IrLowererStorageResolution.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

namespace {

// The state one `return` statement is lowered with, and one member function per step.
class ReturnStatementEmitter {
public:
  ReturnStatementEmitter(const StatementServices &services,
                         const HirExprView &returnStmt,
                         LocalMap &locals)
      : s(services), stmt(returnStmt), localsIn(locals), emittedReturnStmt(HirExprPtr(returnStmt)),
        emittedReturnLocals(&locals) {
    declaredReturnDef = declaredReturnDefinition(s);
    const std::string declaredReturnBase =
        declaredReturnDef != nullptr ? declaredReturnTypeBase(*declaredReturnDef) : std::string{};
    declaredReturnIsReferenceHandle = declaredReturnBase == "Reference";
    declaredReturnIsPointerLikeHandle =
        declaredReturnBase == "Reference" || declaredReturnBase == "Pointer" ||
        (declaredReturnBase == "map" && !returnsStructInRealCallBlock(s));
    returnInlineContext = makeReturnInlineContext();
    // Stdlib Result sums are returned as sum storage pointers and never packed.
    HirDefinitionPtr returnSumDef = declaredSumReturnDefinition(s);
    returnsStdlibResultSum =
        returnSumDef != nullptr && s.sumHelpers.isStdlibResultSumDefinition(*returnSumDef);
    packedResultBlockSlots = declaredReturnDef != nullptr && s.realCallStructReturnLocal >= 0 &&
                                     !returnsStdlibResultSum && !returnInlineContext.has_value()
                                 ? realCallPackedResultSlots(
                                       *declaredReturnDef, s.structNames, s.resolveStructSlotLayout)
                                 : 0;
  }

  std::optional<bool> emit() {
    if (declaredReturnDef != nullptr) {
      if (const std::optional<bool> cLayout =
              tryEmitCLayoutReturn(s, stmt, declaredStructReturnPath(s), localsIn);
          cLayout.has_value()) {
        if (*cLayout && s.activeInlineContext != nullptr) {
          cleanNestedScopesBeforeInlineReturn(
              s.setupStage,
              s.activeInlineContext->bodyScopeDepth,
              s.activeInlineContext->returnJumps,
              [&](const std::vector<int32_t> &scope) { s.emitFileScopeCleanup(scope); });
        }
        return cLayout;
      }
    }
    if (const std::optional<bool> forwarded = tryEmitVoidForwardingReturn();
        forwarded.has_value()) {
      return forwarded;
    }
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      ir_lowerer::releaseReturnedLocals(
          stmt.args().front(), localsIn, s.function.instructions, s.sumHelpers);
    }
    if (const std::optional<bool> rewritten = rewriteVectorPlace(); rewritten.has_value()) {
      return rewritten;
    }
    if (const std::optional<bool> aggregate = emitSumOrAggregateReturn(); aggregate.has_value()) {
      return aggregate;
    }
    return emitReturnValue();
  }

private:
  const StatementServices &s;
  const HirExprView stmt;
  LocalMap &localsIn;
  HirDefinitionPtr declaredReturnDef = nullptr;
  bool declaredReturnIsReferenceHandle = false;
  bool declaredReturnIsPointerLikeHandle = false;
  std::optional<ReturnStatementInlineContext> returnInlineContext;
  ReturnRewrite returnRewrite;
  HirExprPtr emittedReturnStmt;
  const LocalMap *emittedReturnLocals;
  bool returnsStdlibResultSum = false;
  int32_t packedResultBlockSlots = 0;

  std::optional<ReturnStatementInlineContext> makeReturnInlineContext() const {
    if (!s.activeInlineContext) {
      return std::nullopt;
    }
    return ReturnStatementInlineContext{
        s.activeInlineContext->returnsVoid,
        s.activeInlineContext->returnsArray,
        s.activeInlineContext->returnKind,
        s.activeInlineContext->returnLocal,
        &s.activeInlineContext->returnJumps,
    };
  }

  // An inferred-void definition forwarding a void call: run the call, then return.
  std::optional<bool> tryEmitVoidForwardingReturn() {
    if (stmt.args().size() == 1 &&
        (s.activeInlineContext ? s.activeInlineContext->returnsVoid : s.returnsVoid)) {
      if (!s.emitStatement(stmt.args().front(), localsIn)) {
        return false;
      }
      HirBuiltExpr bareReturn = stmt.toExpr();
      bareReturn.mutableArgs().clear();
      bareReturn.mutableArgNames().clear();
      return s.emitStatement(bareReturn, localsIn);
    }
    return std::nullopt;
  }

  // `return(holder.values)` or `return(holders[i].values)` of a builtin vector that a place owns hands the caller a
  // vector of its own: the elements are copied into a new buffer, like a `mut` binding of the same place, and the
  // place keeps its vector. `return(local)` moves the local instead.
  std::optional<bool> rewriteVectorPlace() {
    if (isReturnCall(stmt) && stmt.args().size() == 1 && !s.fileScopeStack.empty() &&
        stmt.args().front().kind() == HirExprKind::Call && !stmt.args().front().isBinding &&
        (stmt.args().front().isFieldAccess ||
         ir_lowerer::isElementAccessCopySourceExpr(stmt.args().front())) &&
        !s.isTemporaryStructCopySource(stmt.args().front(), localsIn)) {
      bool rewrittenVectorPlace = false;
      if (!ir_lowerer::rewriteReturnedVectorPlace(
              stmt,
              localsIn,
              s.activeInlineContext != nullptr ? s.activeInlineContext->defPath : s.function.name,
              s.setupStage,
              s.returnPrepServices,
              returnRewrite,
              rewrittenVectorPlace,
              s.error)) {
        return false;
      }
      if (rewrittenVectorPlace) {
        emittedReturnStmt = &returnRewrite.stmt;
        emittedReturnLocals = &returnRewrite.locals;
      }
    }
    return std::nullopt;
  }

  // A function returning the stdlib Result sum always returns a pointer to its sum storage, whatever the payload
  // types, so every caller reads one representation.
  bool emitReturnSumStorage(int32_t ptrLocal, int32_t totalSlots) {
    return ir_lowerer::emitSumStorageReturn(
        ptrLocal,
        totalSlots,
        s.realCallStructReturnLocal,
        returnInlineContext,
        s.function.instructions,
        [&](int32_t destPtrLocal, int32_t srcPtrLocal, int32_t slots) {
          return s.emitStructCopyFromPtrs(destPtrLocal, srcPtrLocal, slots);
        },
        s.stateOut.emitSharedReturn,
        [&]() { s.emitFileScopeCleanupAll(); },
        s.sawReturn,
        s.error);
  }

  // An integer value that is not sum storage is a packed Result.
  bool returnValueIsPackedResult(const HirExprView &valueExpr) {
    return ir_lowerer::isPackedResultReturnValue(
        valueExpr,
        localsIn,
        [&](const HirExprView &e) { return s.resolveDefinitionCall(e); },
        [&](const HirDefinitionView &d) {
          return s.sumHelpers.declaredStdlibResultSumReturn(d) != nullptr;
        },
        s.inferStructExprPath,
        s.inferExprKind);
  }

  // The sum-storage returns of a function returning the stdlib Result sum, then the stabilized aggregate a real call
  // returns.
  std::optional<bool> emitSumOrAggregateReturn() {
    if (isReturnCall(stmt) && stmt.args().size() == 1) {
      HirDefinitionPtr returnSumDef = declaredSumReturnDefinition(s);
      const ir_lowerer::SumReturnResult sumReturn = ir_lowerer::tryEmitResultSumReturn(
          emittedReturnStmt->args().front(),
          localsIn,
          returnSumDef,
          returnsStdlibResultSum,
          [this](const HirExprView &valueExpr) { return returnValueIsPackedResult(valueExpr); },
          [this](int32_t ptrLocal, int32_t totalSlots) {
            return emitReturnSumStorage(ptrLocal, totalSlots);
          },
          s.setupStage,
          s.returnPrepServices,
          s.error);
      if (sumReturn == ir_lowerer::SumReturnResult::Failed) {
        return false;
      }
      if (sumReturn == ir_lowerer::SumReturnResult::Emitted) {
        return true;
      }
      if (!ir_lowerer::stabilizeAggregateReturn(
              localsIn,
              ir_lowerer::AggregateReturnInputs{s.function.name,
                                                s.realCallStructReturnLocal,
                                                returnInlineContext.has_value(),
                                                declaredReturnIsPointerLikeHandle,
                                                packedResultBlockSlots,
                                                [this]() { return declaredStructReturnPath(s); }},
              s.setupStage,
              s.returnPrepServices,
              returnRewrite,
              emittedReturnStmt,
              emittedReturnLocals,
              s.error)) {
        return false;
      }
    }
    return std::nullopt;
  }

  // The value itself, and the exits.
  std::optional<bool> emitReturnValue() {
    const auto returnResult = ir_lowerer::tryEmitReturnStatement(
        *emittedReturnStmt,
        *emittedReturnLocals,
        s.function.instructions,
        returnInlineContext,
        declaredReturnIsReferenceHandle,
        returnsStdlibResultSum ? std::optional<ResultReturnInfo>{} : s.currentReturnResult,
        s.returnsVoid,
        s.sawReturn,
        [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
          // `return(borrow_of(slot))` in a definition that returns a `Reference<T>` hands the reference on: the
          // address the callee yields stays an address (ReferenceCallAddressScope).
          std::optional<ir_lowerer::ReferenceCallAddressScope> addressScope;
          if (declaredReturnIsReferenceHandle && valueExpr.kind() == HirExprKind::Call &&
              !valueExpr.isMethodCall && !valueExpr.isBinding) {
            HirDefinitionPtr returnedCallee = s.resolveDefinitionCall(valueExpr);
            std::string referentType;
            if (returnedCallee != nullptr &&
                ir_lowerer::definitionReturnsReference(*returnedCallee, referentType)) {
              addressScope.emplace();
            }
          }
          return s.emitExpr(valueExpr, valueLocals);
        },
        [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
          return s.inferExprKind(valueExpr, valueLocals);
        },
        ir_lowerer::makeResolveResultExprInfoFromLocals(
            [&](const HirExprView &callExpr, const LocalMap &callLocals) {
              return s.resolveMethodCallDefinition(callExpr, callLocals);
            },
            [&](const HirExprView &callExpr) { return s.resolveDefinitionCall(callExpr); },
            [&](const std::string &definitionPath, ReturnInfo &returnInfoOut) {
              return s.getReturnInfo && s.getReturnInfo(definitionPath, returnInfoOut);
            },
            [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
              return s.inferExprKind(valueExpr, valueLocals);
            },
            &s.error),
        [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
          return s.inferArrayElementKind(valueExpr, valueLocals);
        },
        [&]() { s.emitFileScopeCleanupAll(); },
        s.error,
        s.stateOut.emitSharedReturn,
        ir_lowerer::makePackedResultBlockReturnAdjust(packedResultBlockSlots,
                                                      s.function.instructions,
                                                      s.allocTempLocal,
                                                      s.realCallStructReturnLocal,
                                                      s.emitStructCopyFromPtrs));
    if (returnResult == ir_lowerer::ReturnStatementEmitResult::Error) {
      return false;
    }
    if (returnResult == ir_lowerer::ReturnStatementEmitResult::Emitted) {
      // A return from a block nested in an inlined callee jumps to the call's exit, which only
      // cleans the callee body's scope: clean the scopes in between before the jump.
      if (s.activeInlineContext != nullptr) {
        ir_lowerer::cleanNestedScopesBeforeInlineReturn(
            s.setupStage,
            s.activeInlineContext->bodyScopeDepth,
            s.activeInlineContext->returnJumps,
            [&](const std::vector<int32_t> &scope) { s.emitFileScopeCleanup(scope); });
      }
      return true;
    }
    return std::nullopt;
  }
};

} // namespace

std::optional<bool>
tryLowerReturnStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  if (!isReturnCall(stmt)) {
    return std::nullopt;
  }
  return ReturnStatementEmitter(s, stmt, localsIn).emit();
}

} // namespace primec::ir_lowerer
