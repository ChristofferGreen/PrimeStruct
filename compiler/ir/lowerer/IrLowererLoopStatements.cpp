#include "IrLowererLoopStatements.h"

#include <functional>
#include <string>
#include <vector>

#include "IrLowererBindingTransformHelpers.h"
#include "IrLowererFlowHelpers.h"
#include "IrLowererHelpers.h"
#include "IrLowererSemanticProductTargetAdapters.h"
#include "IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

// A loop body is a call with body arguments and nothing else: `loop(n) { ... }`, `while(c) { ... }`.
bool isLoopBlockEnvelope(const Expr &candidate) {
  if (candidate.kind() != Expr::Kind::Call || candidate.isBinding || candidate.isMethodCall) {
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
bool declareForConditionBinding(const Expr &cond,
                                LocalMap &loopLocals,
                                const LoopStatementServices &services) {
  [[maybe_unused]] IrFunction &function = services.function;
  [[maybe_unused]] std::string &error = services.error;
  [[maybe_unused]] const auto &emitExpr = services.emitExpr;
  [[maybe_unused]] const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  [[maybe_unused]] const auto &inferExprKind = services.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = services.allocTempLocal;
  [[maybe_unused]] const auto &emitLoopCountNegative = services.emitLoopCountNegative;
  [[maybe_unused]] const auto &pushFileScope = services.pushFileScope;
  [[maybe_unused]] const auto &popFileScope = services.popFileScope;
  [[maybe_unused]] const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  [[maybe_unused]] const auto &fileScopeStack = services.fileScopeStack;
  [[maybe_unused]] const auto &emitStatement = services.emitStatement;
  [[maybe_unused]] int32_t &nextLocal = services.nextLocal;
  [[maybe_unused]] const auto &callResolutionAdapters = services.callResolutionAdapters;
  [[maybe_unused]] const auto &isBindingMutable = services.isBindingMutable;
  [[maybe_unused]] const auto &bindingKind = services.bindingKind;
  [[maybe_unused]] const auto &hasExplicitBindingTypeTransform =
      services.hasExplicitBindingTypeTransform;
  [[maybe_unused]] const auto &bindingValueKind = services.bindingValueKind;
  [[maybe_unused]] const auto &inferStructExprPath = services.inferStructExprPath;
  [[maybe_unused]] const auto &applyStructArrayInfo = services.applyStructArrayInfo;
  [[maybe_unused]] const auto &applyStructValueInfo = services.applyStructValueInfo;
  [[maybe_unused]] const auto *const &activeInlineContext = services.activeInlineContext;
  auto isSemanticForConditionBindingCandidate = [&](const Expr &bindingExpr) {
    std::string explicitTypeName;
    std::vector<std::string> explicitTemplateArgs;
    if (!extractFirstBindingTypeTransform(bindingExpr, explicitTypeName, explicitTemplateArgs)) {
      return true;
    }
    return trimTemplateTypeText(explicitTypeName) == "auto";
  };
  auto makeSemanticBindingTypeTransform = [&](const std::string &bindingTypeText) {
    Transform semanticTypeTransform;
    std::string semanticTypeBase;
    std::string semanticTypeArgList;
    if (splitTemplateTypeName(bindingTypeText, semanticTypeBase, semanticTypeArgList)) {
      semanticTypeTransform.name = trimTemplateTypeText(semanticTypeBase);
      if (!semanticTypeArgList.empty()) {
        if (!splitTemplateArgs(semanticTypeArgList, semanticTypeTransform.templateArgs)) {
          semanticTypeTransform.templateArgs.push_back(trimTemplateTypeText(semanticTypeArgList));
        }
      }
    } else {
      semanticTypeTransform.name = trimTemplateTypeText(bindingTypeText);
    }
    return semanticTypeTransform;
  };
  Expr semanticForConditionBindingExpr;
  const Expr *conditionBindingForDeclaration = &cond;
  if (callResolutionAdapters.semanticProgram != nullptr && cond.semanticNodeId != 0 &&
      isSemanticForConditionBindingCandidate(cond)) {
    const SemanticProgramBindingFact *bindingFact =
        findSemanticProductBindingFact(callResolutionAdapters.semanticProductTargets, cond);
    std::string bindingTypeText;
    if (bindingFact != nullptr) {
      if (bindingFact->bindingTypeTextId != InvalidSymbolId) {
        bindingTypeText = std::string(semanticProgramResolveCallTargetString(
            *callResolutionAdapters.semanticProgram, bindingFact->bindingTypeTextId));
      }
      if (bindingTypeText.empty()) {
        bindingTypeText = bindingFact->bindingTypeText;
      }
      bindingTypeText = trimTemplateTypeText(bindingTypeText);
    }
    if (bindingTypeText.empty()) {
      const std::string scopePath =
          activeInlineContext != nullptr ? activeInlineContext->defPath : function.name;
      error = "missing semantic-product for-condition binding fact: " + scopePath + " -> local " +
              (cond.name().empty() ? std::string("<unnamed>") : cond.name());
      return false;
    }
    semanticForConditionBindingExpr = cond;
    semanticForConditionBindingExpr.semanticNodeId = 0;
    semanticForConditionBindingExpr.mutableTransforms().clear();
    semanticForConditionBindingExpr.mutableTransforms().push_back(
        makeSemanticBindingTypeTransform(bindingTypeText));
    conditionBindingForDeclaration = &semanticForConditionBindingExpr;
  }
  if (!ir_lowerer::declareForConditionBinding(
          *conditionBindingForDeclaration,
          loopLocals,
          nextLocal,
          [&](const Expr &bindingExpr) { return isBindingMutable(bindingExpr); },
          [&](const Expr &bindingExpr) { return bindingKind(bindingExpr); },
          [&](const Expr &bindingExpr) { return hasExplicitBindingTypeTransform(bindingExpr); },
          [&](const Expr &bindingExpr, LocalInfo::Kind kind) {
            return bindingValueKind(bindingExpr, kind);
          },
          [&](const Expr &valueExpr, const LocalMap &valueLocals) {
            return inferExprKind(valueExpr, valueLocals);
          },
          [&](const Expr &valueExpr, const LocalMap &valueLocals) {
            return inferStructExprPath(valueExpr, valueLocals);
          },
          [&](const Expr &bindingExpr, LocalInfo &info) {
            applyStructArrayInfo(bindingExpr, info);
          },
          [&](const Expr &bindingExpr, LocalInfo &info) {
            applyStructValueInfo(bindingExpr, info);
          },
          error)) {
    return false;
  }
  return true;
}

} // namespace

std::optional<bool> tryEmitLoopStatement(const Expr &stmt,
                                         const LocalMap &localsIn,
                                         const LoopStatementServices &services) {
  [[maybe_unused]] IrFunction &function = services.function;
  [[maybe_unused]] std::string &error = services.error;
  [[maybe_unused]] const auto &emitExpr = services.emitExpr;
  [[maybe_unused]] const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  [[maybe_unused]] const auto &inferExprKind = services.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = services.allocTempLocal;
  [[maybe_unused]] const auto &emitLoopCountNegative = services.emitLoopCountNegative;
  [[maybe_unused]] const auto &pushFileScope = services.pushFileScope;
  [[maybe_unused]] const auto &popFileScope = services.popFileScope;
  [[maybe_unused]] const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  [[maybe_unused]] const auto &fileScopeStack = services.fileScopeStack;
  [[maybe_unused]] const auto &emitStatement = services.emitStatement;
  if (!isLoopCall(stmt)) {
    return std::nullopt;
  }
  if (stmt.args().size() != 2) {
    error = "loop requires count and body";
    return false;
  }
  const Expr &countExpr = stmt.args()[0];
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
          [&]() { return function.instructions.size(); },
          [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
          [&](size_t instructionIndex, int32_t imm) {
            function.instructions[instructionIndex].imm = imm;
          },
          [&]() { emitLoopCountNegative(); },
          loopControl,
          error)) {
    return false;
  }

  const Expr &body = stmt.args()[1];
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

  ir_lowerer::emitCountedLoopIterationStep(
      loopControl, [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); });
  ir_lowerer::patchCountedLoopEnd(
      loopControl,
      [&]() { return function.instructions.size(); },
      [&](size_t instructionIndex, int32_t imm) {
        function.instructions[instructionIndex].imm = imm;
      });
  return true;
}

std::optional<bool> tryEmitWhileStatement(const Expr &stmt,
                                          const LocalMap &localsIn,
                                          const LoopStatementServices &services) {
  [[maybe_unused]] IrFunction &function = services.function;
  [[maybe_unused]] std::string &error = services.error;
  [[maybe_unused]] const auto &emitExpr = services.emitExpr;
  [[maybe_unused]] const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  [[maybe_unused]] const auto &inferExprKind = services.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = services.allocTempLocal;
  [[maybe_unused]] const auto &emitLoopCountNegative = services.emitLoopCountNegative;
  [[maybe_unused]] const auto &pushFileScope = services.pushFileScope;
  [[maybe_unused]] const auto &popFileScope = services.popFileScope;
  [[maybe_unused]] const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  [[maybe_unused]] const auto &fileScopeStack = services.fileScopeStack;
  [[maybe_unused]] const auto &emitStatement = services.emitStatement;
  if (!isWhileCall(stmt)) {
    return std::nullopt;
  }
  if (stmt.args().size() != 2) {
    error = "while requires condition and body";
    return false;
  }
  const Expr &cond = stmt.args()[0];
  const Expr &body = stmt.args()[1];
  if (!isLoopBlockEnvelope(body)) {
    error = "while body requires a block envelope";
    return false;
  }
  const size_t checkIndex = function.instructions.size();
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
  const size_t jumpEndIndex = function.instructions.size();
  function.instructions.push_back({IrOpcode::JumpIfZero, 0});

  // Each iteration's body is its own scope: its owning locals are destroyed before the
  // condition is checked again.
  pushFileScope();
  LocalMap bodyLocals = localsIn;
  if (!ir_lowerer::emitBodyStatements(
          body.bodyArguments(), bodyLocals, [&](const Expr &bodyStmt, LocalMap &statementLocals) {
            return emitStatement(bodyStmt, statementLocals);
          })) {
    return false;
  }
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();

  function.instructions.push_back({IrOpcode::Jump, static_cast<uint64_t>(checkIndex)});
  const size_t endIndex = function.instructions.size();
  function.instructions[jumpEndIndex].imm = static_cast<int32_t>(endIndex);
  return true;
}

std::optional<bool> tryEmitForStatement(const Expr &stmt,
                                        const LocalMap &localsIn,
                                        const LoopStatementServices &services) {
  [[maybe_unused]] IrFunction &function = services.function;
  [[maybe_unused]] std::string &error = services.error;
  [[maybe_unused]] const auto &emitExpr = services.emitExpr;
  [[maybe_unused]] const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  [[maybe_unused]] const auto &inferExprKind = services.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = services.allocTempLocal;
  [[maybe_unused]] const auto &emitLoopCountNegative = services.emitLoopCountNegative;
  [[maybe_unused]] const auto &pushFileScope = services.pushFileScope;
  [[maybe_unused]] const auto &popFileScope = services.popFileScope;
  [[maybe_unused]] const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  [[maybe_unused]] const auto &fileScopeStack = services.fileScopeStack;
  [[maybe_unused]] const auto &emitStatement = services.emitStatement;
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
  const Expr &cond = stmt.args()[1];
  const Expr &step = stmt.args()[2];
  const Expr &body = stmt.args()[3];
  if (!isLoopBlockEnvelope(body)) {
    error = "for body requires a block envelope";
    return false;
  }
  if (cond.isBinding && !declareForConditionBinding(cond, loopLocals, services)) {
    return false;
  }

  const size_t checkIndex = function.instructions.size();
  LocalInfo::ValueKind condKind = LocalInfo::ValueKind::Unknown;
  if (cond.isBinding) {
    if (!ir_lowerer::emitForConditionBindingInit(
            cond,
            loopLocals,
            [&](const Expr &valueExpr, const LocalMap &valueLocals) {
              return emitScopedValueExpr(valueExpr, valueLocals);
            },
            [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
            error)) {
      return false;
    }
    Expr condName;
    condName.setKind(Expr::Kind::Name);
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
  const size_t jumpEndIndex = function.instructions.size();
  function.instructions.push_back({IrOpcode::JumpIfZero, 0});

  if (!ir_lowerer::emitBodyStatementsWithFileScope(
          body.bodyArguments(),
          loopLocals,
          [&](const Expr &bodyStmt, LocalMap &bodyLocals) {
            return emitStatement(bodyStmt, bodyLocals);
          },
          [&]() { return emitStatement(step, loopLocals); },
          [&]() { pushFileScope(); },
          [&]() { emitFileScopeCleanup(fileScopeStack.back()); },
          [&]() { popFileScope(); })) {
    return false;
  }

  function.instructions.push_back({IrOpcode::Jump, static_cast<uint64_t>(checkIndex)});
  const size_t endIndex = function.instructions.size();
  function.instructions[jumpEndIndex].imm = static_cast<int32_t>(endIndex);
  emitFileScopeCleanup(fileScopeStack.back());
  popFileScope();
  return true;
}

std::optional<bool> tryEmitRepeatStatement(const Expr &stmt,
                                           const LocalMap &localsIn,
                                           const LoopStatementServices &services) {
  [[maybe_unused]] IrFunction &function = services.function;
  [[maybe_unused]] std::string &error = services.error;
  [[maybe_unused]] const auto &emitExpr = services.emitExpr;
  [[maybe_unused]] const auto &emitScopedValueExpr = services.emitScopedValueExpr;
  [[maybe_unused]] const auto &inferExprKind = services.inferExprKind;
  [[maybe_unused]] const auto &allocTempLocal = services.allocTempLocal;
  [[maybe_unused]] const auto &emitLoopCountNegative = services.emitLoopCountNegative;
  [[maybe_unused]] const auto &pushFileScope = services.pushFileScope;
  [[maybe_unused]] const auto &popFileScope = services.popFileScope;
  [[maybe_unused]] const auto &emitFileScopeCleanup = services.emitFileScopeCleanup;
  [[maybe_unused]] const auto &fileScopeStack = services.fileScopeStack;
  [[maybe_unused]] const auto &emitStatement = services.emitStatement;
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
          [&]() { return function.instructions.size(); },
          [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); },
          [&](size_t instructionIndex, int32_t imm) {
            function.instructions[instructionIndex].imm = imm;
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

  ir_lowerer::emitCountedLoopIterationStep(
      loopControl, [&](IrOpcode op, uint64_t imm) { function.instructions.push_back({op, imm}); });
  ir_lowerer::patchCountedLoopEnd(
      loopControl,
      [&]() { return function.instructions.size(); },
      [&](size_t instructionIndex, int32_t imm) {
        function.instructions[instructionIndex].imm = imm;
      });
  return true;
}

} // namespace primec::ir_lowerer
