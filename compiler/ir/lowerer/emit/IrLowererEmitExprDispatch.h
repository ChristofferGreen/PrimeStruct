#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>

#include "calls/IrLowererCallHeadRules.h"
#include "access/IrLowererCollectionAccessCalls.h"
#include "access/IrLowererCountAccessCalls.h"
#include "calls/IrLowererDirectDefinitionCall.h"
#include "emit/IrLowererEmitTailCallDispatch.h"
#include "access/IrLowererFieldAccessEmit.h"
#include "pipeline/IrLowererLowerExprEmitSetup.h"
#include "pipeline/IrLowererLowerSetupStage.h"
#include "calls/IrLowererMethodDefinitionCall.h"
#include "emit/IrLowererNameLiteralEmit.h"
#include "operators/IrLowererOperatorExprRules.h"
#include "results/IrLowererResultCombinators.h"
#include "results/IrLowererResultFileCalls.h"
#include "core/IrLowererSharedTypes.h"
#include "statements/IrLowererStatementTemporaryReads.h"
#include "access/IrLowererStorageAccess.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// The services of every rule family `emitExprDispatch` runs. Built once per lowering after the families' own
// services; the emitters are references because the expression lowerer assigns them after the services exist.
struct EmitExprServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  const ExprLocalsPredicateFn &emitExpr;
  const LowerExprEmitMovePassthroughCallFn &emitMovePassthroughCall;
  const ExprPredicateFn &emitFloatLiteral;
  const StatementTemporaryServices &statementTemporary;
  const NameLiteralServices &nameLiteral;
  const CallHeadServices &callHead;
  const FieldAccessServices &fieldAccess;
  const StorageAccessServices &storageAccess;
  // The `try(...)` family and the collection helper family keep their long argument lists in the code that
  // builds them; each returns nothing when the call is not theirs.
  std::function<std::optional<bool>(const HirExprView &, const LocalMap &)> tryHelper;
  const ResultCombinatorServices &resultCombinator;
  const ResultFileCallServices &resultFile;
  std::function<std::optional<bool>(const HirExprView &, const LocalMap &)> collectionHelpers;
  const TailCallServices &tailCall;
  const OperatorExprServices &operatorExpr;
  const DirectDefinitionCallServices &directDefinition;
  const CountAccessServices &countAccess;
  const MethodDefinitionCallServices &methodDefinition;
  const CollectionAccessServices &collectionAccess;
};

// Lowers one expression: lambdas are rejected, a read of a statement temporary and a `move` pass through first, then
// literals and names, then a call goes through its rule families in order (call head, field read, key-value alias,
// storage take or borrow, call with a body, `try`, Result accessors, files and buffers, collection helpers, the
// native tail, operators, direct definitions, counts, methods and collection access). Returns false with the error
// set on failure.
bool emitExprDispatch(const EmitExprServices &services,
                      const HirExprView &expr,
                      const LocalMap &localsIn);

} // namespace primec::ir_lowerer
