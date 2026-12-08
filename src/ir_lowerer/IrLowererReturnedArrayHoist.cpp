#include "primec/ir_lowerer/IrLowererReturnedArrayHoist.h"

#include <algorithm>
#include <optional>

#include "primec/ir_lowerer/IrLowererReturnedArray.h"
#include "primec/ir_lowerer/IrLowererSetupTypeHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

// The definition `arg` calls when it returns an array that can own a heap buffer, else null.
const Definition *returnedArrayCallee(const ReturnedArrayHoistInput &input, const Expr &arg) {
  if (arg.kind() != Expr::Kind::Call || arg.isBinding || arg.isMethodCall || arg.isFieldAccess ||
      arg.isBraceConstructor) {
    return nullptr;
  }
  const Definition *callee = input.resolveDefinitionCall(arg);
  if (callee == nullptr || !definitionResultIsArray(*callee,
                                                    input.resolveDefinitionCall,
                                                    input.setupStage.returnedArrayResult)) {
    return nullptr;
  }
  ReturnInfo info;
  return input.getReturnInfo && input.getReturnInfo(callee->fullPath, info) &&
                 returnsOwnableArray(info)
             ? callee
             : nullptr;
}

// The `array<T>` type `callee` declares for its result when `T` is a struct, which the hidden binding takes so its
// elements are sized like a declared local's; nothing for a scalar element or an inferred result.
std::optional<Transform> declaredStructArrayType(const Definition &callee) {
  for (const Transform &transform : callee.transforms) {
    std::string elementType;
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      std::string base;
      if (!splitTemplateTypeName(
              trimTemplateTypeText(transform.templateArgs.front()), base, elementType) ||
          base != "array") {
        return std::nullopt;
      }
    } else if (transform.name == "array" && transform.templateArgs.size() == 1) {
      elementType = transform.templateArgs.front();
    } else {
      continue;
    }
    elementType = trimTemplateTypeText(elementType);
    if (valueKindFromTypeName(elementType) != LocalInfo::ValueKind::Unknown) {
      return std::nullopt;
    }
    Transform arrayType;
    arrayType.name = "array";
    arrayType.templateArgs = {elementType};
    return arrayType;
  }
  return std::nullopt;
}

Expr makeHiddenBinding(const Expr &arg, int32_t id, const Definition &callee) {
  Expr hiddenBinding;
  hiddenBinding.setKind(Expr::Kind::Call);
  hiddenBinding.isBinding = true;
  hiddenBinding.setName("__returned_array_" + std::to_string(id));
  hiddenBinding.setNamespacePrefix(arg.namespacePrefix());
  hiddenBinding.sourceLine = arg.sourceLine;
  hiddenBinding.sourceColumn = arg.sourceColumn;
  hiddenBinding.mutableArgs().push_back(arg);
  if (std::optional<Transform> arrayType = declaredStructArrayType(callee); arrayType.has_value()) {
    hiddenBinding.mutableTransforms().push_back(std::move(*arrayType));
  }
  return hiddenBinding;
}

} // namespace

bool mayHoistReturnedArrayArguments(const LowerSetupStageState &setupStage, const Expr &expr) {
  return expr.kind() == Expr::Kind::Call && !expr.isBinding && !expr.isFieldAccess &&
         !expr.args().empty() && !setupStage.fileScopeStack.empty() &&
         setupStage.statementNesting > 0 &&
         std::any_of(expr.args().begin(), expr.args().end(), [](const Expr &arg) {
           return arg.kind() == Expr::Kind::Call && !arg.isBinding && !arg.isMethodCall &&
                  !arg.isFieldAccess && !arg.isBraceConstructor;
         });
}

bool hoistReturnedArrayArguments(const ReturnedArrayHoistInput &input,
                                 const LocalMap &locals,
                                 const Expr &expr,
                                 ReturnedArrayHoistResult &result) {
  LowerSetupStageState &setupStage = input.setupStage;
  auto &fileScopeStack = setupStage.fileScopeStack;
  if (expr.kind() != Expr::Kind::Call || expr.isBinding || expr.isFieldAccess ||
      expr.args().empty() || fileScopeStack.empty() || setupStage.statementNesting <= 0) {
    return false;
  }
  if (std::none_of(expr.args().begin(), expr.args().end(), [&](const Expr &arg) {
        return returnedArrayCallee(input, arg) != nullptr;
      })) {
    return false;
  }
  const bool readsOnly = callReadsReturnedArrays(
      expr, locals, input.resolveDefinitionCall, input.getReturnInfo, input.inferStructExprPath);
  if (!readsOnly) {
    result.arrayCallee = returnedArrayCallee(input, expr);
    if (result.arrayCallee == nullptr || expr.isMethodCall) {
      return false;
    }
  }
  result.rewritten = expr;
  result.locals = locals;
  for (size_t i = 0; i < expr.args().size(); ++i) {
    const Expr &arg = expr.args()[i];
    const Definition *argCallee = returnedArrayCallee(input, arg);
    if (argCallee == nullptr) {
      continue;
    }
    const Expr hiddenBinding = makeHiddenBinding(arg, input.allocTempLocal(), *argCallee);
    const size_t scopeDepth = fileScopeStack.size() - 1;
    const size_t entriesBefore = fileScopeStack[scopeDepth].size();
    if (!input.emitStatement(hiddenBinding, result.locals)) {
      result.failed = true;
      return true;
    }
    for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
      if (fileScopeStack[scopeDepth][entry] < 0) {
        setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
      }
    }
    const auto hiddenIt = result.locals.find(hiddenBinding.name());
    if (result.arrayCallee != nullptr && hiddenIt != result.locals.end() &&
        hiddenIt->second.dropFlagLocal >= 0) {
      result.hoisted.push_back({hiddenIt->second.index, hiddenIt->second.dropFlagLocal});
    }
    Expr nameExpr;
    nameExpr.setKind(Expr::Kind::Name);
    nameExpr.setName(hiddenBinding.name());
    nameExpr.setNamespacePrefix(arg.namespacePrefix());
    result.rewritten.mutableArgs()[i] = std::move(nameExpr);
  }
  return true;
}

void emitReturnedArrayAliasHandoff(std::vector<IrInstruction> &instructions,
                                   const Int32ProviderFn &allocTempLocal,
                                   const std::vector<HoistedReturnedArray> &hoisted,
                                   int32_t resultFlagLocal,
                                   int32_t parentFlagLocal) {
  if (hoisted.empty()) {
    return;
  }
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  if (resultFlagLocal < 0) {
    // The result carries no ownership flag, so it could be a hoisted buffer nobody would free: leave them alone.
    for (const HoistedReturnedArray &hidden : hoisted) {
      instructions.push_back({IrOpcode::PushI32, 0});
      instructions.push_back({IrOpcode::StoreLocal, local(hidden.flagLocal)});
    }
    return;
  }
  const int32_t resultLocal = allocTempLocal();
  instructions.push_back({IrOpcode::StoreLocal, local(resultLocal)});
  for (const HoistedReturnedArray &hidden : hoisted) {
    instructions.push_back({IrOpcode::LoadLocal, local(resultLocal)});
    instructions.push_back({IrOpcode::LoadLocal, local(hidden.slotLocal)});
    instructions.push_back({IrOpcode::CmpEqI64, 0});
    const size_t skipJump = instructions.size();
    instructions.push_back({IrOpcode::JumpIfZero, 0});
    instructions.push_back({IrOpcode::LoadLocal, local(hidden.flagLocal)});
    instructions.push_back({IrOpcode::StoreLocal, local(resultFlagLocal)});
    if (parentFlagLocal >= 0) {
      instructions.push_back({IrOpcode::LoadLocal, local(hidden.flagLocal)});
      instructions.push_back({IrOpcode::StoreLocal, local(parentFlagLocal)});
    }
    instructions.push_back({IrOpcode::PushI32, 0});
    instructions.push_back({IrOpcode::StoreLocal, local(hidden.flagLocal)});
    instructions[skipJump].imm = static_cast<uint64_t>(instructions.size());
  }
  instructions.push_back({IrOpcode::LoadLocal, local(resultLocal)});
}

} // namespace primec::ir_lowerer
