#include "primec/ir_lowerer/IrLowererReturnedArray.h"

#include <algorithm>
#include <set>

#include "primec/ir_lowerer/IrLowererHelpers.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayField.h"
#include "primec/ir_lowerer/IrLowererOwnedArrayLocal.h"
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
  if (resultFlagLocal < 0 || ownedArrayElementSlots(returned) <= 0 || returned.dropFlagLocal < 0) {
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

int32_t returnedArrayOwnedFlagOfCall(
    const ReturnedArrayResult &published,
    const Expr &arg,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall) {
  if (published.ownedFlagLocal < 0 || arg.kind() != Expr::Kind::Call || arg.isBinding ||
      arg.isMethodCall || arg.isFieldAccess || arg.isBraceConstructor || !resolveDefinitionCall) {
    return -1;
  }
  return returnedArrayOwnedFlag(published, resolveDefinitionCall(arg));
}

bool emitReturnedArrayFieldInit(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const ReturnedArrayResult &published,
    const Expr &arg,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    int32_t destFieldPtrLocal,
    int32_t srcArrayLocal,
    int32_t elementSlots) {
  const int32_t flagLocal = returnedArrayOwnedFlagOfCall(published, arg, resolveDefinitionCall);
  if (flagLocal < 0) {
    return false;
  }
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  instructions.push_back({IrOpcode::LoadLocal, local(flagLocal)});
  const size_t jumpToClone = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});
  // An owned heap buffer: the field takes it over and the flag no longer frees it.
  instructions.push_back({IrOpcode::LoadLocal, local(destFieldPtrLocal)});
  instructions.push_back({IrOpcode::LoadLocal, local(srcArrayLocal)});
  instructions.push_back({IrOpcode::StoreIndirect, 0});
  instructions.push_back({IrOpcode::Pop, 0});
  instructions.push_back({IrOpcode::PushI32, 0});
  instructions.push_back({IrOpcode::StoreLocal, local(flagLocal)});
  const size_t jumpToEnd = instructions.size();
  instructions.push_back({IrOpcode::Jump, 0});
  instructions[jumpToClone].imm = static_cast<uint64_t>(instructions.size());
  emitOwnedArrayClone(instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
  instructions[jumpToEnd].imm = static_cast<uint64_t>(instructions.size());
  return true;
}

bool emitOwnedArrayFieldAssign(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const ReturnedArrayResult &published,
    const Expr &rhs,
    const std::function<const Definition *(const Expr &)> &resolveDefinitionCall,
    int32_t destFieldPtrLocal,
    int32_t srcArrayLocal,
    int32_t elementSlots,
    const OwnedArrayElementHelpers *elementHelpers) {
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  const int32_t oldBufferLocal = allocTempLocal();
  instructions.push_back({IrOpcode::LoadLocal, local(destFieldPtrLocal)});
  instructions.push_back({IrOpcode::LoadIndirect, 0});
  instructions.push_back({IrOpcode::StoreLocal, local(oldBufferLocal)});
  if (!emitReturnedArrayFieldInit(instructions,
                                  allocTempLocal,
                                  published,
                                  rhs,
                                  resolveDefinitionCall,
                                  destFieldPtrLocal,
                                  srcArrayLocal,
                                  elementSlots)) {
    emitOwnedArrayClone(
        instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
    // The elements of a place are copied; those of a literal are temporaries the field takes over.
    if (elementHelpers != nullptr && !isArrayLiteralExpr(rhs)) {
      const int32_t srcSlotPtrLocal = allocTempLocal();
      instructions.push_back({IrOpcode::AddressOfLocal, local(srcArrayLocal)});
      instructions.push_back({IrOpcode::StoreLocal, local(srcSlotPtrLocal)});
      if (!emitOwnedArrayElementLoop(instructions,
                                     allocTempLocal,
                                     destFieldPtrLocal,
                                     srcSlotPtrLocal,
                                     elementSlots,
                                     elementHelpers->copyElement)) {
        return false;
      }
    }
  }
  if (elementHelpers != nullptr) {
    const int32_t oldSlotPtrLocal = allocTempLocal();
    instructions.push_back({IrOpcode::AddressOfLocal, local(oldBufferLocal)});
    instructions.push_back({IrOpcode::StoreLocal, local(oldSlotPtrLocal)});
    if (!emitOwnedArrayElementLoop(instructions,
                                   allocTempLocal,
                                   oldSlotPtrLocal,
                                   -1,
                                   elementSlots,
                                   [&](int32_t elementPtrLocal, int32_t) {
                                     return elementHelpers->destroyElement(elementPtrLocal);
                                   })) {
      return false;
    }
  }
  // A null slot is an empty, disowned field: nothing to free.
  instructions.push_back({IrOpcode::LoadLocal, local(oldBufferLocal)});
  instructions.push_back({IrOpcode::PushI64, 0});
  instructions.push_back({IrOpcode::CmpNeI64, 0});
  const size_t skipFree = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});
  instructions.push_back({IrOpcode::LoadLocal, local(oldBufferLocal)});
  instructions.push_back({IrOpcode::HeapFree, 0});
  instructions[skipFree].imm = static_cast<uint64_t>(instructions.size());
  return true;
}

void emitReturnedArrayMutCopy(std::vector<IrInstruction> &instructions,
                              const Int32ProviderFn &allocTempLocal,
                              int32_t localIndex,
                              int32_t ownedFlagLocal,
                              int32_t elementSlots) {
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  instructions.push_back({IrOpcode::LoadLocal, local(ownedFlagLocal)});
  const size_t jumpToCopy = instructions.size();
  instructions.push_back({IrOpcode::JumpIfZero, 0});
  const size_t jumpToEnd = instructions.size();
  instructions.push_back({IrOpcode::Jump, 0});
  instructions[jumpToCopy].imm = static_cast<uint64_t>(instructions.size());
  const int32_t srcArrayLocal = allocTempLocal();
  instructions.push_back({IrOpcode::LoadLocal, local(localIndex)});
  instructions.push_back({IrOpcode::StoreLocal, local(srcArrayLocal)});
  const int32_t destAddressLocal = allocTempLocal();
  instructions.push_back({IrOpcode::AddressOfLocal, local(localIndex)});
  instructions.push_back({IrOpcode::StoreLocal, local(destAddressLocal)});
  emitOwnedArrayClone(instructions, allocTempLocal, destAddressLocal, srcArrayLocal, elementSlots);
  instructions.push_back({IrOpcode::PushI32, 1});
  instructions.push_back({IrOpcode::StoreLocal, local(ownedFlagLocal)});
  instructions[jumpToEnd].imm = static_cast<uint64_t>(instructions.size());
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
    return targetIt != locals.end() && ownedArrayElementSlots(targetIt->second) > 0 &&
           targetIt->second.dropFlagLocal >= 0;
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

std::string returnedArrayLifecycleElement(
    const Definition &callee,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition) {
  for (const Transform &transform : callee.transforms) {
    std::string elementType;
    if (transform.name == "return" && transform.templateArgs.size() == 1) {
      std::string base;
      if (!splitTemplateTypeName(
              trimTemplateTypeText(transform.templateArgs.front()), base, elementType) ||
          base != "array") {
        return {};
      }
    } else if (isArrayTypeTransform(transform)) {
      elementType = transform.templateArgs.front();
    } else {
      continue;
    }
    std::string structPath;
    if (!resolveStructTypeName(
            trimTemplateTypeText(elementType), callee.namespacePrefix, structPath) ||
        !arrayElementNeedsLifecycleCode(structPath, resolveLayout, hasDefinition)) {
      return {};
    }
    return structPath;
  }
  return {};
}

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
