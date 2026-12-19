#pragma once

#include "operators/IrLowererOperatorConversionsAndCallsHelpers.h"
#include "core/IrLowererHirExprView.h"
#include "primec/support/CallbackTypes.h"
#include "structs/IrLowererCLayoutSlotConvert.h"

namespace primec::ir_lowerer {

struct ConversionsAndCallsOperatorContext {
  const LocalMap &localsIn;
  int32_t &nextLocal;
  const ExprLocalsPredicateFn &emitExpr;
  const InferConversionsAndCallsExprKindWithLocalsFn &inferExprKind;
  const EmitConversionsAndCallsCompareToZeroFn &emitCompareToZero;
  const Int32ProviderFn &allocTempLocal;
  const ActionFn &emitPointerIndexOutOfBounds;
  const ActionFn &emitArrayIndexOutOfBounds;
  const ResolveConversionsAndCallsStringTableTargetFn &resolveStringTableTarget;
  const ConversionsAndCallsValueKindFromTypeNameFn &valueKindFromTypeName;
  const ConversionsAndCallsGetMathConstantNameFn &getMathConstantName;
  const InferConversionsAndCallsStructExprPathFn &inferStructExprPath;
  const ResolveConversionsAndCallsStructTypeNameFn &resolveStructTypeName;
  const ResolveConversionsAndCallsStructSlotCountFn &resolveStructSlotCount;
  const ResolveConversionsAndCallsStructFieldInfoFn &resolveStructFieldInfo;
  const ResolveConversionsAndCallsStructFieldBindingFn &resolveStructFieldBinding;
  const EmitConversionsAndCallsStructCopyFromPtrsFn &emitStructCopyFromPtrs;
  std::vector<IrInstruction> &instructions;
  std::string &error;
  const ResolveConversionsAndCallsDefinitionCallFn &resolveDefinitionCall;
  std::string currentScopePath = {};
  EmitConversionsAndCallsOwnedStructAssignFn emitOwnedStructAssign = {};
};

// An element `arg` of a struct array literal: stores the slot address on the stack into `destPtrLocal`, then copies the
// element's slots there (a value held in C layout is converted field by field). Defined in
// structs/IrLowererCLayoutSlotConvert.cpp.
bool emitStructLiteralElement(const HirExprView &arg,
                              const std::string &structPath,
                              int32_t slotCount,
                              int32_t destPtrLocal,
                              ConversionsAndCallsOperatorContext &context);

// The slot layout of the structs the operator context resolves, for converting to and from C layout.
CLayoutSlotLayout cLayoutSlotLayoutOfContext(ConversionsAndCallsOperatorContext &context);

// `assign(at(items, i), value)` where the element is a struct stored inline in slots (a vector or an array element): the
// element's address is in `destPtrLocal`; copies `rhsExpr` there (a C-layout value is converted field by field), leaving
// the address. Defined in IrLowererOperatorInlineStructElementAssign.cpp.
bool emitInlineStructElementAssign(ConversionsAndCallsOperatorContext &context,
                                   const HirExprView &rhsExpr,
                                   const HirExprView &collectionTarget,
                                   int32_t slotCount,
                                   int32_t destPtrLocal);

// True when `expr` is a pointer (or reference) to u8 element storage: such pointers address single bytes,
// so their arithmetic steps one byte and their loads and stores are byte accesses.
bool pointerTargetsBytes(const HirExprView &expr, ConversionsAndCallsOperatorContext &context);

bool emitConversionsAndCallsMemoryAndPointerExpr(const HirExprView &expr,
                                                 ConversionsAndCallsOperatorContext &context,
                                                 bool &handled);

bool emitConversionsAndCallsCollectionAndMutationExpr(const HirExprView &expr,
                                                      ConversionsAndCallsOperatorContext &context,
                                                      bool &handled);

// `location(value.field)` of a struct local kept in C layout: pushes the field's machine address and returns true; nothing
// (and no instruction) for any other target. Defined in structs/IrLowererCLayoutStruct.cpp.
std::optional<bool> emitCLayoutPlace(const HirExprView &target,
                                     const LocalMap &locals,
                                     std::vector<IrInstruction> &instructions,
                                     std::string &error);

} // namespace primec::ir_lowerer
