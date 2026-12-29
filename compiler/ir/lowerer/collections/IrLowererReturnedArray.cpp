#include "core/IrLowererFunctionEmitter.h"
#include "collections/IrLowererReturnedArray.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include <algorithm>
#include <set>

#include "core/IrLowererHelpers.h"
#include "collections/IrLowererOwnedArrayField.h"
#include "collections/IrLowererOwnedArrayLocal.h"
#include "core/IrLowererTemplateTypeParseHelpers.h"

namespace primec::ir_lowerer {

int32_t emitReturnedArrayFlagInit(std::vector<IrInstruction> &instructions,
                                  const Int32ProviderFn &allocTempLocal) {
  const int32_t flagLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI32, 0);
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(flagLocal));
  return flagLocal;
}

void emitReturnedArrayHandoff(std::vector<IrInstruction> &instructions,
                              const LocalInfo &returned,
                              int32_t resultFlagLocal) {
  if (resultFlagLocal < 0 || ownedArrayElementSlots(returned) <= 0 || returned.dropFlagLocal < 0) {
    return;
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(returned.dropFlagLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(resultFlagLocal));
}

void emitReturnedArrayViewHandoff(std::vector<IrInstruction> &instructions,
                                  const LocalMap &locals,
                                  const LocalInfo &returned,
                                  int32_t resultFlagLocal) {
  if (resultFlagLocal < 0 || returned.dropFlagLocal >= 0 || ownedArrayElementSlots(returned) <= 0) {
    return;
  }
  // The owners in slot order, so the emitted code does not depend on the map's order.
  std::vector<const LocalInfo *> owners;
  for (const auto &[name, info] : locals) {
    if (info.dropFlagLocal >= 0 && info.index != returned.index &&
        ownedArrayElementSlots(info) > 0) {
      owners.push_back(&info);
    }
  }
  std::sort(owners.begin(), owners.end(), [](const LocalInfo *left, const LocalInfo *right) {
    return left->index < right->index;
  });
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  for (const LocalInfo *owner : owners) {
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(returned.index));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(owner->index));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI64, 0);
    const size_t skip = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(owner->dropFlagLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(resultFlagLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(OwnedArrayLocalFlag::None));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(owner->dropFlagLocal));
    patchJumpToHere(instructions, skip);
  }
}

int32_t emitReturnedArrayFieldHandoff(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const HirExprView &returned,
    const LocalMap &locals,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    int32_t resultFlagLocal) {
  if (resultFlagLocal < 0 || returned.kind() != HirExprKind::Call || !returned.isFieldAccess ||
      returned.args().size() != 1 || returned.args().front().kind() != HirExprKind::Name) {
    return -1;
  }
  const auto ownerIt = locals.find(returned.args().front().name());
  if (ownerIt == locals.end() || ownerIt->second.kind != LocalInfo::Kind::Value ||
      ownerIt->second.structTypeName.empty() || ownerIt->second.dropFlagLocal < 0) {
    return -1;
  }
  StructSlotLayoutInfo layout;
  if (!resolveLayout(ownerIt->second.structTypeName, layout)) {
    return -1;
  }
  const auto fieldIt =
      std::find_if(layout.fields.begin(),
                   layout.fields.end(),
                   [&](const StructSlotFieldInfo &field) { return field.name == returned.name(); });
  if (fieldIt == layout.fields.end() || !isOwnedArrayField(*fieldIt)) {
    return -1;
  }
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  const int32_t fieldPtrLocal = allocTempLocal();
  const int32_t arrayLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(ownerIt->second.index));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI64, static_cast<uint64_t>(fieldIt->slotOffset) * IrSlotBytes);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(fieldPtrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(fieldPtrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(arrayLocal));
  // An empty field is skipped by the struct's destroy (emitOwnedArrayFieldDestroy).
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(fieldPtrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(arrayLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpNeI64, 0);
  static_assert(static_cast<int32_t>(OwnedArrayLocalFlag::Buffer) == 1);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(resultFlagLocal));
  return arrayLocal;
}

void publishReturnedArrayResult(std::vector<IrInstruction> &instructions,
                                ReturnedArrayResult &published,
                                const LowerReturnEmitInlineContext &context,
                                const LowerReturnEmitInlineContext *parent) {
  published.defPath = context.defPath;
  published.ownedFlagLocal = context.ownedResultFlagLocal;
  if (parent != nullptr && parent->ownedResultFlagLocal >= 0 && context.ownedResultFlagLocal >= 0 &&
      parent->forwardDefPath == context.defPath) {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::LoadLocal, static_cast<uint64_t>(context.ownedResultFlagLocal));
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::StoreLocal, static_cast<uint64_t>(parent->ownedResultFlagLocal));
  }
}

int32_t returnedArrayOwnedFlag(const ReturnedArrayResult &published, HirDefinitionPtr callee) {
  if (callee == nullptr || published.defPath != callee->fullPath) {
    return -1;
  }
  return published.ownedFlagLocal;
}

int32_t returnedArrayOwnedFlagOfCall(
    const ReturnedArrayResult &published,
    const HirExprView &arg,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall) {
  if (published.ownedFlagLocal < 0 || arg.kind() != HirExprKind::Call || arg.isBinding ||
      arg.isMethodCall || arg.isFieldAccess || arg.isBraceConstructor || !resolveDefinitionCall) {
    return -1;
  }
  return returnedArrayOwnedFlag(published, resolveDefinitionCall(arg));
}

bool emitReturnedArrayFieldInit(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const ReturnedArrayResult &published,
    const HirExprView &arg,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    int32_t destFieldPtrLocal,
    int32_t srcArrayLocal,
    int32_t elementSlots,
    const std::function<bool()> &emitViewCopy) {
  const int32_t flagLocal = returnedArrayOwnedFlagOfCall(published, arg, resolveDefinitionCall);
  if (flagLocal < 0) {
    return false;
  }
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  const auto clearFlag = [&]() {
    IrLowererFunctionEmitter(instructions)
        .emit(IrOpcode::PushI32, static_cast<uint64_t>(OwnedArrayLocalFlag::None));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(flagLocal));
  };
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(flagLocal));
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI32, static_cast<uint64_t>(OwnedArrayLocalFlag::Buffer));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpEqI32, 0);
  const size_t jumpToClone = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  // An owned heap buffer: the field takes it over and the flag no longer frees it.
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(destFieldPtrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(srcArrayLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Pop, 0);
  clearFlag();
  std::vector<size_t> jumpsToEnd{IrLowererFunctionEmitter(instructions).currentPosition()};
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  patchJumpToHere(instructions, jumpToClone);
  if (emitViewCopy) {
    // The elements of a returned frame array are the result's own: the field takes them over into a buffer of its
    // own. A view of a place copies the elements with their copy code.
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(flagLocal));
    const size_t jumpToView = IrLowererFunctionEmitter(instructions).currentPosition();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
    emitOwnedArrayClone(
        instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
    clearFlag();
    jumpsToEnd.push_back(IrLowererFunctionEmitter(instructions).currentPosition());
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
    patchJumpToHere(instructions, jumpToView);
    if (!emitViewCopy()) {
      return false;
    }
  } else {
    emitOwnedArrayClone(
        instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
  }
  for (const size_t jump : jumpsToEnd) {
    patchJumpToHere(instructions, jump);
  }
  return true;
}

ReturnedArrayFieldInitFn makeReturnedArrayFieldInit(
    std::vector<IrInstruction> &instructions,
    Int32ProviderFn allocTempLocal,
    const ReturnedArrayResult &published,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall) {
  return [&instructions,
          allocTempLocal = std::move(allocTempLocal),
          &published,
          &resolveDefinitionCall](const HirExprView &arg,
                                  int32_t srcArrayLocal,
                                  int32_t destPtrLocal,
                                  const StructSlotFieldInfo &field,
                                  const std::function<bool()> &emitViewCopy) {
    return emitReturnedArrayFieldInit(instructions,
                                      allocTempLocal,
                                      published,
                                      arg,
                                      resolveDefinitionCall,
                                      destPtrLocal,
                                      srcArrayLocal,
                                      field.arrayElementSlotCount,
                                      emitViewCopy);
  };
}

bool emitOwnedArrayFieldAssign(
    std::vector<IrInstruction> &instructions,
    const Int32ProviderFn &allocTempLocal,
    const ReturnedArrayResult &published,
    const HirExprView &rhs,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    int32_t destFieldPtrLocal,
    int32_t srcArrayLocal,
    int32_t elementSlots,
    const OwnedArrayElementHelpers *elementHelpers) {
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  const int32_t oldBufferLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(destFieldPtrLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadIndirect, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(oldBufferLocal));
  // A clone of a place whose elements are copied with their copy code.
  const auto emitPlaceCopy = [&]() {
    emitOwnedArrayClone(
        instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
    const int32_t srcSlotPtrLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddressOfLocal, local(srcArrayLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(srcSlotPtrLocal));
    return emitOwnedArrayElementLoop(instructions,
                                     allocTempLocal,
                                     destFieldPtrLocal,
                                     srcSlotPtrLocal,
                                     elementSlots,
                                     elementHelpers->copyElement);
  };
  const std::function<bool()> emitViewCopy =
      elementHelpers != nullptr ? std::function<bool()>(emitPlaceCopy) : std::function<bool()>{};
  if (!emitReturnedArrayFieldInit(instructions,
                                  allocTempLocal,
                                  published,
                                  rhs,
                                  resolveDefinitionCall,
                                  destFieldPtrLocal,
                                  srcArrayLocal,
                                  elementSlots,
                                  emitViewCopy)) {
    // The elements of a place are copied; those of a literal are temporaries the field takes over.
    if (elementHelpers != nullptr && !isArrayLiteralExpr(rhs)) {
      if (!emitPlaceCopy()) {
        return false;
      }
    } else {
      emitOwnedArrayClone(
          instructions, allocTempLocal, destFieldPtrLocal, srcArrayLocal, elementSlots);
    }
  }
  if (elementHelpers != nullptr) {
    const int32_t oldSlotPtrLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddressOfLocal, local(oldBufferLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(oldSlotPtrLocal));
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
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(oldBufferLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::PushI64, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::CmpNeI64, 0);
  const size_t skipFree = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(oldBufferLocal));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::HeapFree, 0);
  patchJumpToHere(instructions, skipFree);
  return true;
}

bool emitReturnedArrayMutCopy(std::vector<IrInstruction> &instructions,
                              const Int32ProviderFn &allocTempLocal,
                              int32_t localIndex,
                              int32_t ownedFlagLocal,
                              int32_t elementSlots,
                              const OwnedArrayElementHelpers *elementHelpers) {
  const auto local = [](int32_t index) { return static_cast<uint64_t>(index); };
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(ownedFlagLocal));
  const size_t jumpToCopy = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::JumpIfZero, 0);
  const size_t jumpToEnd = IrLowererFunctionEmitter(instructions).currentPosition();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::Jump, 0);
  patchJumpToHere(instructions, jumpToCopy);
  const int32_t srcArrayLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::LoadLocal, local(localIndex));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(srcArrayLocal));
  const int32_t destAddressLocal = allocTempLocal();
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddressOfLocal, local(localIndex));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(destAddressLocal));
  emitOwnedArrayClone(instructions, allocTempLocal, destAddressLocal, srcArrayLocal, elementSlots);
  if (elementHelpers != nullptr) {
    // The viewed elements stay the place's own: the copy runs each element's copy code.
    const int32_t srcAddressLocal = allocTempLocal();
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::AddressOfLocal, local(srcArrayLocal));
    IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(srcAddressLocal));
    if (!emitOwnedArrayElementLoop(instructions,
                                   allocTempLocal,
                                   destAddressLocal,
                                   srcAddressLocal,
                                   elementSlots,
                                   elementHelpers->copyElement)) {
      return false;
    }
  }
  IrLowererFunctionEmitter(instructions)
      .emit(IrOpcode::PushI32, static_cast<uint64_t>(OwnedArrayLocalFlag::Buffer));
  IrLowererFunctionEmitter(instructions).emit(IrOpcode::StoreLocal, local(ownedFlagLocal));
  patchJumpToHere(instructions, jumpToEnd);
  return true;
}

bool callReadsReturnedArrays(
    const HirExprView &expr,
    const LocalMap &locals,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    const std::function<bool(const std::string &, ReturnInfo &)> &getReturnInfo,
    const std::function<std::string(const HirExprView &, const LocalMap &)> &inferStructExprPath) {
  if (isSimpleCallName(expr, "assign") && expr.args().size() == 2 &&
      expr.args().front().kind() == HirExprKind::Name) {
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
  HirDefinitionPtr callee = resolveDefinitionCall(expr);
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

bool isArrayTypeTransform(const HirExprTransformView &transform) {
  return transform.name == "array" && transform.templateArgs.size() == 1;
}

bool hasArrayTypeTransform(const HirExprTransforms &transforms) {
  for (const HirExprTransformView transform : transforms) {
    if (transform.name == "array" && transform.templateArgs.size() == 1) {
      return true;
    }
  }
  return false;
}

// The type a definition declares for its result: 1 an `array<T>`, -1 another type, 0 none (inferred).
int declaredResultKind(const HirDefinitionView &callee) {
  for (const HirExprTransformView transform : callee.transforms) {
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
void collectArrayBindingsAndReturns(const HirExprView &expr,
                                    std::set<std::string> &arrayNames,
                                    std::vector<HirExprPtr> &returned) {
  if (expr.isBinding && hasArrayTypeTransform(expr.transforms())) {
    arrayNames.insert(expr.name());
  }
  if (isSimpleCallName(expr, "return") && expr.args().size() == 1) {
    returned.push_back(HirExprPtr(expr.args().front()));
  }
  for (const HirExprView arg : expr.args()) {
    collectArrayBindingsAndReturns(arg, arrayNames, returned);
  }
  for (const HirExprView arg : expr.bodyArguments()) {
    collectArrayBindingsAndReturns(arg, arrayNames, returned);
  }
}

} // namespace

std::string returnedArrayLifecycleElement(
    const HirDefinitionView &callee,
    const std::function<bool(const std::string &, const std::string &, std::string &)>
        &resolveStructTypeName,
    const std::function<bool(const std::string &, StructSlotLayoutInfo &)> &resolveLayout,
    const std::function<bool(const std::string &)> &hasDefinition) {
  for (const HirExprTransformView transform : callee.transforms) {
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
    const HirDefinitionView &callee,
    const ReturnInfo &info,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    ReturnedArrayResult &published) {
  return returnsOwnableArray(info) &&
         definitionResultIsArray(callee, resolveDefinitionCall, published);
}

namespace {

// Whether the result of `callee` is an array, decided from its declaration or, when it declares none, its body.
bool decideResultIsArray(
    const HirDefinitionView &callee,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    ReturnedArrayResult &published) {
  const int declared = declaredResultKind(callee);
  if (declared != 0) {
    return declared > 0;
  }
  // An inferred result is an array when every `return` hands back an `array<T>` local or parameter, an array
  // literal, or the result of a call to such a definition.
  std::set<std::string> arrayNames;
  std::vector<HirExprPtr> returned;
  for (const HirExprView parameter : callee.parameters) {
    if (hasArrayTypeTransform(parameter.transforms())) {
      arrayNames.insert(parameter.name());
    }
  }
  for (const HirExprView statement : callee.statements) {
    collectArrayBindingsAndReturns(statement, arrayNames, returned);
  }
  if (callee.returnExpr.has_value()) {
    returned.push_back(callee.returnExpr);
  }
  if (returned.empty()) {
    return false;
  }
  for (HirExprPtr value : returned) {
    if (value->kind() == HirExprKind::Name && arrayNames.count(value->name()) > 0) {
      continue;
    }
    if (value->kind() == HirExprKind::Call && !value->isBinding && !value->isMethodCall &&
        value->name() == "array" && !value->templateArgs().empty()) {
      continue;
    }
    HirDefinitionPtr inner = value->kind() == HirExprKind::Call && !value->isBinding &&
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
    const HirDefinitionView &callee,
    const std::function<HirDefinitionPtr(const HirExprView &)> &resolveDefinitionCall,
    ReturnedArrayResult &published) {
  const auto known = published.arrayResultCache.find(HirDefinitionPtr(callee));
  if (known != published.arrayResultCache.end()) {
    return known->second;
  }
  // A definition being decided counts as no array while its body is read, which ends a cycle of definitions.
  published.arrayResultCache[HirDefinitionPtr(callee)] = false;
  const bool isArray = decideResultIsArray(callee, resolveDefinitionCall, published);
  published.arrayResultCache[HirDefinitionPtr(callee)] = isArray;
  return isArray;
}

} // namespace primec::ir_lowerer
