#include "primec/ir_lowerer/IrLowererReturnedArray.h"

#include <algorithm>
#include <set>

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

namespace {

bool isArrayTypeTransform(const Transform &transform) {
  return transform.name == "array" && transform.templateArgs.size() == 1;
}

bool hasArrayTypeTransform(const std::vector<Transform> &transforms) {
  return std::any_of(transforms.begin(), transforms.end(), isArrayTypeTransform);
}

// The type a definition declares for its result: 1 an `array<T>`, -1 another type, 0 none (inferred).
int declaredResultKind(const Definition &callee) {
  for (const Transform &transform : callee.transforms) {
    std::string base = transform.name;
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      std::string arg;
      if (!splitTemplateTypeName(trimTemplateTypeText(transform.templateArgs.front()), base, arg)) {
        return -1;
      }
    } else if (transform.templateArgs.empty() || transform.name == "mut" ||
               transform.name == "public" || transform.name == "private") {
      continue;
    }
    if (base == "array") {
      return 1;
    }
    return -1;
  }
  return 0;
}

// Collects the names bound with an `array<T>` type and the arguments of the `return` statements of a body.
void collectArrayBindingsAndReturns(const Expr &expr,
                                    std::set<std::string> &arrayNames,
                                    std::vector<const Expr *> &returned) {
  if (expr.isBinding && hasArrayTypeTransform(expr.transforms())) {
    arrayNames.insert(expr.name());
  }
  if (isSimpleCallName(expr, "return") && expr.args().size() == 1) {
    returned.push_back(&expr.args().front());
  }
  for (const Expr &arg : expr.args()) {
    collectArrayBindingsAndReturns(arg, arrayNames, returned);
  }
  for (const Expr &arg : expr.bodyArguments()) {
    collectArrayBindingsAndReturns(arg, arrayNames, returned);
  }
}

} // namespace

bool returnsOwnableArray(const ReturnInfo &info) {
  return info.returnsArray && !info.returnsVoid && info.kind != LocalInfo::ValueKind::Unknown &&
         info.kind != LocalInfo::ValueKind::String;
}

bool mayReturnOwnedArray(
    const Definition &callee,
    const ReturnInfo &info,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    ReturnedArrayResult &published) {
  return returnsOwnableArray(info) &&
         definitionResultIsArray(callee, resolveDefinitionCall, published);
}

namespace {

// Whether the result of `callee` is an array, decided from its declaration or, when it declares none, its body.
bool decideResultIsArray(
    const Definition &callee,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    ReturnedArrayResult &published) {
  const int declared = declaredResultKind(callee);
  if (declared != 0) {
    return declared > 0;
  }
  // An inferred result is an array when every `return` hands back an `array<T>` local or parameter, an array
  // literal, or the result of a call to such a definition.
  std::set<std::string> arrayNames;
  std::vector<const Expr *> returned;
  for (const Expr &parameter : callee.parameters) {
    if (hasArrayTypeTransform(parameter.transforms())) {
      arrayNames.insert(parameter.name());
    }
  }
  for (const Expr &statement : callee.statements) {
    collectArrayBindingsAndReturns(statement, arrayNames, returned);
  }
  if (callee.returnExpr.has_value()) {
    returned.push_back(&*callee.returnExpr);
  }
  if (returned.empty()) {
    return false;
  }
  for (const Expr *value : returned) {
    if (value->kind() == Expr::Kind::Name && arrayNames.count(value->name()) > 0) {
      continue;
    }
    if (value->kind() == Expr::Kind::Call && !value->isBinding && !value->isMethodCall &&
        value->name() == "array" && !value->templateArgs().empty()) {
      continue;
    }
    const Definition *inner = value->kind() == Expr::Kind::Call && !value->isBinding &&
                                      !value->isMethodCall && resolveDefinitionCall
                                  ? resolveDefinitionCall(*value)
                                  : nullptr;
    if (inner == nullptr || !definitionResultIsArray(*inner, resolveDefinitionCall, published)) {
      return false;
    }
  }
  return true;
}

} // namespace

bool definitionResultIsArray(
    const Definition &callee,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    ReturnedArrayResult &published) {
  const auto known = published.arrayResultCache.find(&callee);
  if (known != published.arrayResultCache.end()) {
    return known->second;
  }
  // A definition being decided counts as no array while its body is read, which ends a cycle of definitions.
  published.arrayResultCache[&callee] = false;
  const bool isArray = decideResultIsArray(callee, resolveDefinitionCall, published);
  published.arrayResultCache[&callee] = isArray;
  return isArray;
}

} // namespace primec::ir_lowerer
