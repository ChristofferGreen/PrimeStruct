#include "core/IrLowererFunctionEmitter.h"
#include "core/IrLowererHirBindingTypes.h"
#include "core/IrLowererHirExprView.h"
#include "statements/IrLowererLoopStatements.h"

#include <functional>
#include <string>
#include <vector>

#include "bindings/IrLowererBindingTransformHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererFlowHelpers.h"
#include "core/IrLowererHelpers.h"
#include "core/IrLowererHirFacts.h"
#include "core/IrLowererSemanticTypeRef.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

// A loop body is a call with body arguments and nothing else: `loop(n) { ... }`, `while(c) { ... }`.
bool isLoopBlockEnvelope(const HirExprView &candidate) {
  if (candidate.kind() != HirExprKind::Call || candidate.isBinding || candidate.isMethodCall) {
    return false;
  }
  if (!candidate.args().empty() || !candidate.templateArgs().empty()) {
    return false;
  }
  if (!candidate.hasBodyArguments && candidate.bodyArguments().empty()) {
    return false;
  }
  return true;
}

// `for(init cond step body)` whose condition declares a binding: the binding takes the type the semantic product
// recorded for it, or the type its own transform spells.
bool declareForConditionBinding(const HirExprView &cond,
                                LocalMap &loopLocals,
                                const LoopStatementServices &services) {
  IrFunction &function = services.function;
  std::string &error = services.error;
  const auto &inferExprKind = services.inferExprKind;
  int32_t &nextLocal = services.nextLocal;
  const auto &isBindingMutable = services.isBindingMutable;
  const auto &bindingKind = services.bindingKind;
  const auto &bindingValueKind = services.bindingValueKind;
  const auto &inferStructExprPath = services.inferStructExprPath;
  const auto &applyStructArrayInfo = services.applyStructArrayInfo;
  const auto &applyStructValueInfo = services.applyStructValueInfo;
  const auto *const &activeInlineContext = services.activeInlineContext;
  auto isSemanticForConditionBindingCandidate = [&](const HirExprView &bindingExpr) {
    std::string explicitTypeName;
    std::vector<std::string> explicitTemplateArgs;
    if (!extractFirstBindingTypeTransform(bindingExpr, explicitTypeName, explicitTemplateArgs)) {
      return true;
    }
    return trimTemplateTypeText(explicitTypeName) == "auto";
  };
  HirBuiltExpr semanticForConditionBindingExpr;
  HirExprPtr conditionBindingForDeclaration = HirExprPtr(cond);
  if (hasHirPublishedFacts() && cond.semanticNodeId != 0 &&
      isSemanticForConditionBindingCandidate(cond)) {
    std::string bindingTypeText;
    findHirBindingFactTypeText(cond, bindingTypeText);
    if (bindingTypeText.empty()) {
      const std::string scopePath =
          activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
      error = "missing semantic-product for-condition binding fact: " + scopePath + " -> local " +
              (cond.name().empty() ? std::string("<unnamed>") : cond.name());
      return false;
    }
    semanticForConditionBindingExpr = cond.toExpr();
    semanticForConditionBindingExpr.markRewritten();
    semanticForConditionBindingExpr.mutableTransforms().clear();
    HirBuiltTransform bindingTypeTransform =
        makeSemanticTypeTransform(InvalidTypeId, bindingTypeText);
    semanticForConditionBindingExpr.mutableTransforms().push_back(std::move(bindingTypeTransform));
    conditionBindingForDeclaration = &semanticForConditionBindingExpr;
  }
  if (!ir_lowerer::declareForConditionBinding(
          *conditionBindingForDeclaration,
          loopLocals,
          nextLocal,
          [&](const HirExprView &bindingExpr) { return isBindingMutable(bindingExpr); },
          [&](const HirExprView &bindingExpr) { return bindingKind(bindingExpr); },
          [&](const HirExprView &bindingExpr, LocalInfo::Kind kind) {
            return bindingValueKind(bindingExpr, kind);
          },
          [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
            return inferExprKind(valueExpr, valueLocals);
          },
          [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
            return inferStructExprPath(valueExpr, valueLocals);
          },
          [&](const HirExprView &bindingExpr, LocalInfo &info) {
            applyStructArrayInfo(bindingExpr, info);
          },
          [&](const HirExprView &bindingExpr, LocalInfo &info) {
            applyStructValueInfo(bindingExpr, info);
          },
          error)) {
    return false;
  }
  return true;
}

} // namespace

std::optional<bool> tryEmitLoopStatement(const HirExprView &stmt,
                                         const LocalMap &localsIn,
                                         const LoopStatementServices &services) {
  IrFunction &function = services.function;
  std::string &error = services.error;
  const auto &emitExpr = services.emitExpr;
  const auto &inferExprKind = services.inferExprKind;
  const auto &allocTempLocal = services.allocTempLocal;
  const auto &emitLoopCountNegative = services.emitLoopCountNegative;
  const auto &pushFileScope = services.pushFileScope;
  const auto &popFileScope = services.popFileScope;
  const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  const auto &fileScopeStack = services.fileScopeStack;
  const auto &emitStatement = services.emitStatement;
  if (!isLoopCall(stmt)) {
    return std::nullopt;
  }
  if (stmt.args().size() != 2) {
    error = "loop requires count and body";
    return false;
  }
  const HirExprView countExpr = stmt.args()[0];
  if (!emitExpr(countExpr, localsIn)) {
    return false;
  }
  LocalInfo::ValueKind countKind = LocalInfo::ValueKind::Unknown;
  if (!ir_lowerer::resolveCountedLoopKind(inferExprKind(countExpr, localsIn),
                                          false,
                                          "loop count requires integer",
                                          countKind,
                                          error)) {
    return false;
  }

  ir_lowerer::CountedLoopControl loopControl;
  if (!ir_lowerer::emitCountedLoopPrologue(
          countKind,
          [&]() { return allocTempLocal(); },
          [&]() { return IrLowererFunctionEmitter(function.instructions).currentPosition(); },
          [&](IrOpcode op, uint64_t imm) {
            IrLowererFunctionEmitter(function.instructions).emit(op, imm);
          },
          [&](size_t instructionIndex, int32_t imm) {
            patchJumpTarget(function, instructionIndex, static_cast<uint64_t>(imm));
          },
          [&]() { emitLoopCountNegative(); },
          loopControl,
          error)) {
    return false;
  }

  const HirExprView body = stmt.args()[1];
  if (!isLoopBlockEnvelope(body)) {
    error = "loop body requires a block envelope";
    return false;
  }
  pushFileScope();
  LocalMap bodyLocals = localsIn;
  for (const auto &bodyStmt : body.bodyArguments()) {
    if (!emitStatement(bodyStmt, bodyLocals)) {
      return false;
    }
  }
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();

  ir_lowerer::emitCountedLoopIterationStep(loopControl, [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(function.instructions).emit(op, imm);
  });
  ir_lowerer::patchCountedLoopEnd(
      loopControl,
      [&]() { return IrLowererFunctionEmitter(function.instructions).currentPosition(); },
      [&](size_t instructionIndex, int32_t imm) {
        patchJumpTarget(function, instructionIndex, static_cast<uint64_t>(imm));
      });
  return true;
}

std::optional<bool> tryEmitWhileStatement(const HirExprView &stmt,
                                          const LocalMap &localsIn,
                                          const LoopStatementServices &services) {
  IrFunction &function = services.function;
  std::string &error = services.error;
  const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  const auto &inferExprKind = services.inferExprKind;
  const auto &pushFileScope = services.pushFileScope;
  const auto &popFileScope = services.popFileScope;
  const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  const auto &fileScopeStack = services.fileScopeStack;
  const auto &emitStatement = services.emitStatement;
  if (!isWhileCall(stmt)) {
    return std::nullopt;
  }
  if (stmt.args().size() != 2) {
    error = "while requires condition and body";
    return false;
  }
  const HirExprView cond = stmt.args()[0];
  const HirExprView body = stmt.args()[1];
  if (!isLoopBlockEnvelope(body)) {
    error = "while body requires a block envelope";
    return false;
  }
  const size_t checkIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  if (!emitScopedValueExpr(cond, localsIn)) {
    return false;
  }
  LocalInfo::ValueKind condKind = inferExprKind(cond, localsIn);
  if (condKind == LocalInfo::ValueKind::Unknown) {
    std::string builtinComparison;
    if (getBuiltinComparisonName(cond, builtinComparison)) {
      condKind = LocalInfo::ValueKind::Bool;
    }
  }
  if (condKind != LocalInfo::ValueKind::Bool) {
    error = "while condition requires bool";
    return false;
  }
  const size_t jumpEndIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);

  // Each iteration's body is its own scope: its owning locals are destroyed before the
  // condition is checked again.
  pushFileScope();
  LocalMap bodyLocals = localsIn;
  if (!ir_lowerer::emitBodyStatements(body.bodyArguments(),
                                      bodyLocals,
                                      [&](const HirExprView &bodyStmt, LocalMap &statementLocals) {
                                        return emitStatement(bodyStmt, statementLocals);
                                      })) {
    return false;
  }
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();

  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::Jump, static_cast<uint64_t>(checkIndex));
  const size_t endIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  patchJumpTarget(function, jumpEndIndex, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  return true;
}

std::optional<bool> tryEmitForStatement(const HirExprView &stmt,
                                        const LocalMap &localsIn,
                                        const LoopStatementServices &services) {
  IrFunction &function = services.function;
  std::string &error = services.error;
  const auto &emitExpr = services.emitExpr;
  const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  const auto &inferExprKind = services.inferExprKind;
  const auto &pushFileScope = services.pushFileScope;
  const auto &popFileScope = services.popFileScope;
  const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  const auto &fileScopeStack = services.fileScopeStack;
  const auto &emitStatement = services.emitStatement;
  if (!isForCall(stmt)) {
    return std::nullopt;
  }
  if (stmt.args().size() != 4) {
    error = "for requires init, condition, step, and body";
    return false;
  }
  // Run `for`-init in its own cleanup frame so owning init locals are destroyed
  // immediately on loop exit rather than leaking until enclosing scope exit.
  pushFileScope();
  LocalMap loopLocals = localsIn;
  if (!emitStatement(stmt.args()[0], loopLocals)) {
    return false;
  }
  const HirExprView cond = stmt.args()[1];
  const HirExprView step = stmt.args()[2];
  const HirExprView body = stmt.args()[3];
  if (!isLoopBlockEnvelope(body)) {
    error = "for body requires a block envelope";
    return false;
  }
  if (cond.isBinding && !declareForConditionBinding(cond, loopLocals, services)) {
    return false;
  }

  const size_t checkIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  LocalInfo::ValueKind condKind = LocalInfo::ValueKind::Unknown;
  if (cond.isBinding) {
    if (!ir_lowerer::emitForConditionBindingInit(
            cond,
            loopLocals,
            [&](const HirExprView &valueExpr, const LocalMap &valueLocals) {
              return emitScopedValueExpr(valueExpr, valueLocals);
            },
            [&](IrOpcode op, uint64_t imm) {
              IrLowererFunctionEmitter(function.instructions).emit(op, imm);
            },
            error)) {
      return false;
    }
    HirBuiltExpr condName;
    condName.setKind(HirExprKind::Name);
    condName.setName(cond.name());
    condName.setNamespacePrefix(cond.namespacePrefix());
    if (!emitExpr(condName, loopLocals)) {
      return false;
    }
    condKind = inferExprKind(condName, loopLocals);
  } else {
    if (!emitScopedValueExpr(cond, loopLocals)) {
      return false;
    }
    condKind = inferExprKind(cond, loopLocals);
  }
  if (condKind == LocalInfo::ValueKind::Unknown) {
    std::string builtinComparison;
    if (getBuiltinComparisonName(cond, builtinComparison)) {
      condKind = LocalInfo::ValueKind::Bool;
    }
  }
  if (condKind != LocalInfo::ValueKind::Bool) {
    error = "for condition requires bool";
    return false;
  }
  const size_t jumpEndIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  IrLowererFunctionEmitter(function.instructions).emit(IrOpcode::JumpIfZero, 0);

  if (!ir_lowerer::emitBodyStatementsWithFileScope(
          body.bodyArguments(),
          loopLocals,
          [&](const HirExprView &bodyStmt, LocalMap &bodyLocals) {
            return emitStatement(bodyStmt, bodyLocals);
          },
          [&]() { return emitStatement(step, loopLocals); },
          [&]() { pushFileScope(); },
          [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
          [&]() { popFileScope(); })) {
    return false;
  }

  IrLowererFunctionEmitter(function.instructions)
      .emit(IrOpcode::Jump, static_cast<uint64_t>(checkIndex));
  const size_t endIndex = IrLowererFunctionEmitter(function.instructions).currentPosition();
  patchJumpTarget(function, jumpEndIndex, static_cast<uint64_t>(static_cast<int32_t>(endIndex)));
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();
  return true;
}

std::optional<bool> tryEmitRepeatStatement(const HirExprView &stmt,
                                           const LocalMap &localsIn,
                                           const LoopStatementServices &services) {
  IrFunction &function = services.function;
  std::string &error = services.error;
  const auto &emitExpr = services.emitExpr;
  const auto &inferExprKind = services.inferExprKind;
  const auto &allocTempLocal = services.allocTempLocal;
  const auto &pushFileScope = services.pushFileScope;
  const auto &popFileScope = services.popFileScope;
  const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  const auto &fileScopeStack = services.fileScopeStack;
  const auto &emitStatement = services.emitStatement;
  if (!isRepeatCall(stmt)) {
    return std::nullopt;
  }
  if (stmt.args().size() != 1) {
    error = "repeat requires exactly one argument";
    return false;
  }
  if (!emitExpr(stmt.args().front(), localsIn)) {
    return false;
  }
  LocalInfo::ValueKind countKind = LocalInfo::ValueKind::Unknown;
  if (!ir_lowerer::resolveCountedLoopKind(inferExprKind(stmt.args().front(), localsIn),
                                          true,
                                          "repeat count requires integer or bool",
                                          countKind,
                                          error)) {
    return false;
  }

  ir_lowerer::CountedLoopControl loopControl;
  if (!ir_lowerer::emitCountedLoopPrologue(
          countKind,
          [&]() { return allocTempLocal(); },
          [&]() { return IrLowererFunctionEmitter(function.instructions).currentPosition(); },
          [&](IrOpcode op, uint64_t imm) {
            IrLowererFunctionEmitter(function.instructions).emit(op, imm);
          },
          [&](size_t instructionIndex, int32_t imm) {
            patchJumpTarget(function, instructionIndex, static_cast<uint64_t>(imm));
          },
          std::function<void()>{},
          loopControl,
          error)) {
    return false;
  }

  pushFileScope();
  LocalMap bodyLocals = localsIn;
  for (const auto &bodyStmt : stmt.bodyArguments()) {
    if (!emitStatement(bodyStmt, bodyLocals)) {
      return false;
    }
  }
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();

  ir_lowerer::emitCountedLoopIterationStep(loopControl, [&](IrOpcode op, uint64_t imm) {
    IrLowererFunctionEmitter(function.instructions).emit(op, imm);
  });
  ir_lowerer::patchCountedLoopEnd(
      loopControl,
      [&]() { return IrLowererFunctionEmitter(function.instructions).currentPosition(); },
      [&](size_t instructionIndex, int32_t imm) {
        patchJumpTarget(function, instructionIndex, static_cast<uint64_t>(imm));
      });
  return true;
}

} // namespace primec::ir_lowerer
