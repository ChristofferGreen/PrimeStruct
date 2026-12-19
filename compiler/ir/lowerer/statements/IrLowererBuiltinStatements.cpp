#include "statements/IrLowererBuiltinStatements.h"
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

std::optional<bool> tryLowerPrintPathSpaceStatement(const StatementServices &s,
                                                    const HirExprView &stmt,
                                                    LocalMap &localsIn) {
  const auto printPathSpaceResult = ir_lowerer::tryEmitPrintPathSpaceStatementBuiltin(
      stmt,
      localsIn,
      [&](const HirExprView &argExpr,
          const LocalMap &valueLocals,
          const ir_lowerer::PrintBuiltin &builtin) {
        return s.emitPrintArg(argExpr, valueLocals, builtin);
      },
      [&](const HirExprView &callExpr) -> HirDefinitionPtr {
        if (callExpr.isMethodCall) {
          // A user struct method sharing a path-space builtin name
          // (`values.insert(key, value)`) is a definition call, not the
          // builtin; probe without leaking a resolution error.
          const std::string priorError = s.error;
          HirDefinitionPtr methodDefinition = s.resolveMethodCallDefinition(callExpr, localsIn);
          s.error = priorError;
          return methodDefinition;
        }
        return s.resolveDefinitionCall(callExpr);
      },
      [&](const HirExprView &argExpr, const LocalMap &valueLocals) {
        return s.emitExpr(argExpr, valueLocals);
      },
      s.function.instructions,
      s.error);
  if (printPathSpaceResult == ir_lowerer::StatementPrintPathSpaceEmitResult::Error) {
    return false;
  }
  if (printPathSpaceResult == ir_lowerer::StatementPrintPathSpaceEmitResult::Emitted) {
    return true;
  }
  return std::nullopt;
}

std::optional<bool>
tryLowerPickStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  const auto pickStatementResult = s.sumHelpers.tryEmitPickStatement(stmt, localsIn);
  if (pickStatementResult == LoweredSumPickEmitResult::Error) {
    return false;
  }
  if (pickStatementResult == LoweredSumPickEmitResult::Emitted) {
    return true;
  }
  return std::nullopt;
}

std::optional<bool>
tryLowerMatchIfStatement(const StatementServices &s, const HirExprView &stmt, LocalMap &localsIn) {
  const auto matchIfResult = ir_lowerer::tryEmitMatchIfStatement(
      stmt,
      localsIn,
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.emitExpr(valueExpr, valueLocals);
      },
      [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
        return s.inferExprKind(valueExpr, valueLocals);
      },
      [&](const HirExprView &blockExpr, LocalMap &blockLocals) {
        return s.emitBlock(blockExpr, blockLocals);
      },
      [&](const HirExprView &loweredStmt, LocalMap &statementLocals) {
        return s.emitStatement(loweredStmt, statementLocals);
      },
      s.function.instructions,
      s.error);
  if (matchIfResult == ir_lowerer::StatementMatchIfEmitResult::Error) {
    return false;
  }
  if (matchIfResult == ir_lowerer::StatementMatchIfEmitResult::Emitted) {
    return true;
  }
  return std::nullopt;
}

} // namespace primec::ir_lowerer
