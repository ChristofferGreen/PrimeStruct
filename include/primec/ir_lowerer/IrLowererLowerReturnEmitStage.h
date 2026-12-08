#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererCountAccessHelpers.h"
#include "primec/ir_lowerer/IrLowererLowerExprEmitSetup.h"
#include "primec/ir_lowerer/IrLowererLowerReturnCallsSetup.h"
#include "primec/ir_lowerer/IrLowererLowerSetupStage.h"
#include "primec/ir_lowerer/IrLowererResultHelpers.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererStatementBindingHelpers.h"
#include "primec/ir_lowerer/IrLowererStringCallHelpers.h"
#include "primec/support/Diagnostics.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerReturnEmitInlineContext {
  std::string defPath;
  bool returnsVoid = false;
  bool returnsArray = false;
  LocalInfo::ValueKind returnKind = LocalInfo::ValueKind::Unknown;
  int32_t returnLocal = -1;
  // Set while the expansion returns an array: whether the result is an owned heap buffer (IrLowererReturnedArray.h),
  // and the definition whose call result a `return` hands on as it is.
  int32_t ownedResultFlagLocal = -1;
  std::string forwardDefPath;
  // The result's struct elements need copy or destroy code: a returned array literal hands its elements on
  // (OwnedArrayLocalFlag::Elements).
  bool resultOwnsLiteralElements = false;
  std::vector<size_t> returnJumps;
  // Depth of the cleanup scope stack with the callee body's scope on top; a return from a
  // nested block cleans the scopes above it before jumping to the call's exit.
  size_t bodyScopeDepth = 0;
  // Instruction index in the enclosing IrFunction where the inlined callee body begins.
  size_t bodyStartInstructionIndex = 0;
};

using LowerReturnEmitStatementFn = std::function<bool(const Expr &, LocalMap &)>;
using LowerReturnEmitStructCopyFn = std::function<bool(int32_t, int32_t, int32_t)>;
using LowerReturnEmitFileScopeCleanupFn = std::function<void(const std::vector<int32_t> &)>;
using LowerReturnEmitEmitBlockFn = std::function<bool(const Expr &, LocalMap &)>;
using LowerReturnEmitCompareToZeroFn = std::function<bool(LocalInfo::ValueKind, bool)>;
using LowerReturnEmitStringValueForCallFn =
    std::function<bool(const Expr &, const LocalMap &, LocalInfo::StringSource &, int32_t &, bool &)>;
using LowerReturnEmitInlineDefinitionCallFn =
    std::function<bool(const Expr &, const Definition &, const LocalMap &, bool)>;
using LowerReturnEmitAppendInstructionSourceRangeFn =
    std::function<void(const std::string &, const Expr &, size_t, size_t)>;

struct LowerReturnEmitStageState;

struct LowerReturnEmitStageInput {
  LowerSetupStageState *setupStage = nullptr;
  OnErrorByDefinition *onErrorByDef = nullptr;
  DiagnosticSinkReport *diagnosticInfo = nullptr;
  std::function<bool(LowerReturnEmitStageState &, std::string &)> consumeStage;
};

struct LowerReturnEmitStageState {
  LowerReturnEmitInlineContext *activeInlineContext = nullptr;
  std::unordered_set<std::string> inlineStack;
  bool hasMathImport = false;

  LowerReturnCallsEmitFileErrorWhyFn emitFileErrorWhy;
  LowerExprEmitMovePassthroughCallFn emitMovePassthroughCall;
  LowerExprEmitUploadPassthroughCallFn emitUploadPassthroughCall;
  LowerExprEmitReadbackPassthroughCallFn emitReadbackPassthroughCall;

  ExprPredicateFn hasExplicitBindingTypeTransform;
  ExprPredicateFn emitFloatLiteral;
  LowerReturnEmitCompareToZeroFn emitCompareToZero;
  GetSetupMathBuiltinNameFn getMathBuiltinName;
  GetSetupMathConstantNameFn getMathConstantName;
  ResolveDefinitionCallFn resolveDefinitionCall;
  ResolveResultExprInfoWithLocalsFn resolveResultExprInfo;
  LowerReturnEmitStringValueForCallFn emitStringValueForCall;
  EmitPrintArgForStatementFn emitPrintArg;

  ExprLocalsPredicateFn emitExpr;
  // Whether a call reads an element of a builtin vector in place (an element place, not a temporary).
  ExprLocalsPredicateFn isBuiltinVectorElementPlace;
  // Whether a struct value copied out of an expression is a temporary the copy takes over, not a place (resolved).
  ExprLocalsPredicateFn isTemporaryStructCopySource;
  LowerReturnEmitStatementFn emitStatement;
  LowerReturnEmitInlineDefinitionCallFn emitInlineDefinitionCall;
  Int32ProviderFn allocTempLocal;
  LowerReturnEmitStructCopyFn emitStructCopyFromPtrs;
  LowerReturnEmitStructCopyFn emitStructCopySlots;
  LowerReturnEmitFileScopeCleanupFn emitFileScopeCleanup;
  ActionFn emitFileScopeCleanupAll;
  // The shared exit path of the body being lowered (IrLowererSharedReturnExits.h): `beginSharedReturnExits` starts a
  // body, `emitSharedReturn` is the exit of a `return` that shares its cleanup (false: keep the inline cleanup),
  // `endsWithSharedReturnExit` says whether the last instruction is such an
  // exit, and `finishSharedReturnExits` emits the cleanup chains after the body.
  SharedReturnExits sharedReturnExits;
  std::function<void(bool)> beginSharedReturnExits;
  SharedReturnExitFn emitSharedReturn;
  std::function<bool()> endsWithSharedReturnExit;
  std::function<bool()> finishSharedReturnExits;
  ActionFn pushFileScope;
  ActionFn popFileScope;
  LowerReturnEmitEmitBlockFn emitBlock;
  LowerReturnEmitAppendInstructionSourceRangeFn appendInstructionSourceRange;
};

bool runLowerReturnEmitStage(const LowerReturnEmitStageInput &input,
                             LowerReturnEmitStageState &stateOut,
                             std::string &errorOut);

} // namespace primec::ir_lowerer
