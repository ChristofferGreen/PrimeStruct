#include "primec/ir_lowerer/IrLowererReturnedArray.h"

#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

int32_t emitReturnedArrayFlagInit(std::vector<IrInstruction> &instructions,
                                  const Int32ProviderFn &allocTempLocal) {
  const int32_t flagLocal = allocTempLocal();
  instructions.push_back({IrOpcode::PushI32, 0});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(flagLocal)});
  return flagLocal;
}

void emitReturnedArrayHandoff(std::vector<IrInstruction> &instructions,
                              const LocalInfo &returned,
                              int32_t resultFlagLocal) {
  if (resultFlagLocal < 0 || returned.kind != LocalInfo::Kind::Array ||
      !returned.structTypeName.empty() || returned.dropFlagLocal < 0) {
    return;
  }
  instructions.push_back({IrOpcode::LoadLocal, static_cast<uint64_t>(returned.dropFlagLocal)});
  instructions.push_back({IrOpcode::StoreLocal, static_cast<uint64_t>(resultFlagLocal)});
}

void publishReturnedArrayResult(std::vector<IrInstruction> &instructions,
                                ReturnedArrayResult &published,
                                const LowerReturnEmitInlineContext &context,
                                const LowerReturnEmitInlineContext *parent) {
  published.defPath = context.defPath;
  published.ownedFlagLocal = context.ownedResultFlagLocal;
  if (parent != nullptr && parent->ownedResultFlagLocal >= 0 && context.ownedResultFlagLocal >= 0 &&
      parent->forwardDefPath == context.defPath) {
    instructions.push_back(
        {IrOpcode::LoadLocal, static_cast<uint64_t>(context.ownedResultFlagLocal)});
    instructions.push_back(
        {IrOpcode::StoreLocal, static_cast<uint64_t>(parent->ownedResultFlagLocal)});
  }
}

int32_t returnedArrayOwnedFlag(const ReturnedArrayResult &published, const Definition *callee) {
  if (callee == nullptr || published.defPath != callee->fullPath) {
    return -1;
  }
  return published.ownedFlagLocal;
}

bool callReadsReturnedArrays(
    const Expr &expr,
    const LocalMap &locals,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<std::string(const Expr &, const LocalMap &)> &inferStructExprPath) {
  if (isSimpleCallName(expr, "assign") && expr.args().size() == 2 &&
      expr.args().front().kind() == Expr::Kind::Name) {
    const auto targetIt = locals.find(expr.args().front().name());
    return targetIt != locals.end() && targetIt->second.kind == LocalInfo::Kind::Array &&
           targetIt->second.structTypeName.empty() && targetIt->second.dropFlagLocal >= 0;
  }
  if (isSimpleCallName(expr, "at") || isSimpleCallName(expr, "at_unsafe") ||
      isSimpleCallName(expr, "count") || isSimpleCallName(expr, "capacity")) {
    return true;
  }
  if (expr.isMethodCall) {
    return false;
  }
  const Definition *callee = resolveDefinitionCall(expr);
  ReturnInfo calleeReturn;
  if (callee == nullptr || !getReturnInfo || !getReturnInfo(callee->fullPath, calleeReturn) ||
      calleeReturn.returnsVoid || calleeReturn.returnsArray ||
      !inferStructExprPath(expr, locals).empty()) {
    return false;
  }
  return calleeReturn.kind == LocalInfo::ValueKind::Int32 ||
         calleeReturn.kind == LocalInfo::ValueKind::Bool ||
         calleeReturn.kind == LocalInfo::ValueKind::Float32 ||
         calleeReturn.kind == LocalInfo::ValueKind::Float64;
}

bool mayReturnOwnedArray(const Definition &callee) {
  for (const Transform &transform : callee.transforms) {
    std::string base = transform.name;
    if (base == "return" && transform.templateArgs.size() == 1) {
      std::string arg;
      if (!splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, arg)) {
        continue;
      }
    }
    if (base == "array") {
      return true;
    }
  }
  return false;
}

bool declaresScalarArrayResult(const Definition &callee,
                               const ValueKindFromTypeNameFn &valueKindFromTypeName) {
  for (const Transform &transform : callee.transforms) {
    std::string elementText;
    if (transform.name == "array" && transform.templateArgs.size() == 1) {
      elementText = trimTemplateTypeText(transform.templateArgs.front());
    } else if (transform.name == "return" && transform.templateArgs.size() == 1) {
      std::string base;
      std::string arg;
      if (!splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, arg) ||
          base != "array") {
        continue;
      }
      elementText = trimTemplateTypeText(arg);
    } else {
      continue;
    }
    const LocalInfo::ValueKind kind = valueKindFromTypeName(elementText);
    return kind != LocalInfo::ValueKind::Unknown && kind != LocalInfo::ValueKind::String;
  }
  return false;
}

} // namespace primec::ir_lowerer
