#include "core/IrLowererFunctionEmitter.h"
#include "collections/IrLowererReturnedArrayHoist.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <optional>

#include "collections/IrLowererReturnedArray.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

namespace {

// The definition `arg` calls when it returns an array that can own a heap buffer, else null.
HirDefinitionPtr returnedArrayCallee(const ReturnedArrayHoistInput &input, const HirExprView &arg) {
  if (arg.kind() != HirExprKind::Call || arg.isBinding || arg.isMethodCall || arg.isFieldAccess ||
      arg.isBraceConstructor) {
    return nullptr;
  }
  HirDefinitionPtr callee = input.resolveDefinitionCall(arg);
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
std::optional<HirBuiltTransform> declaredStructArrayType(const HirDefinitionView &callee) {
  for (const HirExprTransformView transform : callee.transforms) {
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
    HirBuiltTransform arrayType;
    arrayType.name = "array";
    arrayType.templateArgs = {elementType};
    return arrayType;
  }
  return std::nullopt;
}

HirBuiltExpr
makeHiddenBinding(const HirExprView &arg, int32_t id, const HirDefinitionView &callee) {
  HirBuiltExpr hiddenBinding;
  hiddenBinding.setKind(HirExprKind::Call);
  hiddenBinding.isBinding = true;
  hiddenBinding.setName("__returned_array_" + std::to_string(id));
  hiddenBinding.setNamespacePrefix(arg.namespacePrefix());
  hiddenBinding.sourceLine = arg.sourceLine;
  hiddenBinding.sourceColumn = arg.sourceColumn;
  hiddenBinding.mutableArgs().push_back(arg.toExpr());
  // The binding holds the value of `arg`: its type is the HIR type of that call.
  hiddenBinding.rewrittenFromNodeId = arg.hirNodeId();
  if (std::optional<HirBuiltTransform> arrayType = declaredStructArrayType(callee);
      arrayType.has_value()) {
    hiddenBinding.mutableTransforms().push_back(std::move(*arrayType));
  }
  return hiddenBinding;
}

// Binds the call `arg` of `callee` to a hidden local of `locals` that frees the returned array at the end of the
// statement; gives the hidden local's name. Returns false when lowering the binding failed.
bool bindHiddenReturnedArray(const ReturnedArrayHoistInput &input,
                             LocalMap &locals,
                             const HirExprView &arg,
                             const HirDefinitionView &callee,
                             std::string &hiddenNameOut) {
  LowerSetupStageState &setupStage = input.setupStage;
  auto &fileScopeStack = setupStage.fileScopeStack;
  const HirBuiltExpr hiddenBinding = makeHiddenBinding(arg, input.allocTempLocal(), callee);
  const size_t scopeDepth = fileScopeStack.size() - 1;
  const size_t entriesBefore = fileScopeStack[scopeDepth].size();
  if (!input.emitStatement(hiddenBinding, locals)) {
    return false;
  }
  for (size_t entry = entriesBefore; entry < fileScopeStack[scopeDepth].size(); ++entry) {
    if (fileScopeStack[scopeDepth][entry] < 0) {
      setupStage.statementTemporaryDrops.push_back(fileScopeStack[scopeDepth][entry]);
    }
  }
  hiddenNameOut = hiddenBinding.name();
  return true;
}

} // namespace

bool bindDiscardedReturnedArray(const ReturnedArrayHoistInput &input,
                                const LocalMap &locals,
                                const HirExprView &stmt,
                                bool &lowered) {
  if (input.setupStage.fileScopeStack.empty() || input.setupStage.statementNesting <= 0) {
    return false;
  }
  HirDefinitionPtr callee = returnedArrayCallee(input, stmt);
  if (callee == nullptr) {
    return false;
  }
  LocalMap hiddenLocals = locals;
  std::string hiddenName;
  lowered = bindHiddenReturnedArray(input, hiddenLocals, stmt, *callee, hiddenName);
  return true;
}

bool mayHoistReturnedArrayArguments(const LowerSetupStageState &setupStage,
                                    const HirExprView &expr) {
  return expr.kind() == HirExprKind::Call && !expr.isBinding && !expr.isFieldAccess &&
         !expr.args().empty() && !setupStage.fileScopeStack.empty() &&
         setupStage.statementNesting > 0 &&
         std::any_of(expr.args().begin(), expr.args().end(), [](const HirExprView &arg) {
           return arg.kind() == HirExprKind::Call && !arg.isBinding && !arg.isMethodCall &&
                  !arg.isFieldAccess && !arg.isBraceConstructor;
         });
}

bool hoistReturnedArrayArguments(const ReturnedArrayHoistInput &input,
                                 const LocalMap &locals,
                                 const HirExprView &expr,
                                 ReturnedArrayHoistResult &result) {
  LowerSetupStageState &setupStage = input.setupStage;
  auto &fileScopeStack = setupStage.fileScopeStack;
  if (expr.kind() != HirExprKind::Call || expr.isBinding || expr.isFieldAccess ||
      expr.args().empty() || fileScopeStack.empty() || setupStage.statementNesting <= 0) {
    return false;
  }
  if (std::none_of(expr.args().begin(), expr.args().end(), [&](const HirExprView &arg) {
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
  result.rewritten = expr.toExpr();
  result.locals = locals;
  for (size_t i = 0; i < expr.args().size(); ++i) {
    const HirExprView arg = expr.args()[i];
    HirDefinitionPtr argCallee = returnedArrayCallee(input, arg);
    if (argCallee == nullptr) {
      continue;
    }
    std::string hiddenName;
    if (!bindHiddenReturnedArray(input, result.locals, arg, *argCallee, hiddenName)) {
      result.failed = true;
      return true;
    }
    const auto hiddenIt = result.locals.find(hiddenName);
    if (result.arrayCallee != nullptr && hiddenIt != result.locals.end() &&
        hiddenIt->second.dropFlagLocal >= 0) {
      result.hoisted.push_back({hiddenIt->second.index, hiddenIt->second.dropFlagLocal});
    }
    HirBuiltExpr nameExpr;
    nameExpr.setKind(HirExprKind::Name);
    nameExpr.setName(hiddenName);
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
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(hidden.flagLocal));
    }
    return;
  }
  const int32_t resultLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(resultLocal));
  for (const HoistedReturnedArray &hidden : hoisted) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(resultLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(hidden.slotLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI64, 0);
    const size_t skipJump = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(hidden.flagLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(resultFlagLocal));
    if (parentFlagLocal >= 0) {
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(hidden.flagLocal));
      IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(parentFlagLocal));
    }
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(hidden.flagLocal));
    patchJumpToHere(instructions, skipJump);
  }
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(resultLocal));
}

} // namespace primec::ir_lowerer
