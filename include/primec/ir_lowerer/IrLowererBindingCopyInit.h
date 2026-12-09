#pragma once

#include <functional>
#include <string>

#include "primec/ir_lowerer/IrLowererBindingInit.h"
#include "primec/ir_lowerer/IrLowererCallHelpers.h"
#include "primec/ir_lowerer/IrLowererResultHelpers.h"

namespace primec::ir_lowerer {

// What lowering a struct binding that copies its value from an expression needs besides the context: the layout and
// type queries, the call and result lookups, and the copy emitters of the function being lowered.
struct StructCopyServices {
  ResolveInlineStructSlotLayoutFn resolveStructSlotLayout;
  ExprLocalsValueKindFn inferExprKind;
  Int32ProviderFn allocTempLocal;
  EmitInlineStructCopySlotsFn emitStructCopySlots;
  // Emits the array index out of bounds exit of an indexed access.
  ActionFn emitArrayIndexOutOfBounds;
  // The `Copy` helper definition of a struct path, or null.
  std::function<const Definition *(const std::string &)> findCopyHelper;
  std::function<bool(const Expr &, const Definition &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  // Whether an expression is a temporary struct the copy takes over rather than a place it copies.
  std::function<bool(const Expr &, const LocalMap &)> isTemporaryCopySource;
  ResolveMethodCallWithLocalsFn resolveMethodCall;
  ResolveCallDefinitionFn resolveDefinitionCall;
  LookupReturnInfoFn lookupReturnInfo;
  const SemanticProgram *semanticProgram = nullptr;
  const SemanticProductIndex *semanticIndex = nullptr;
};

// Lowers a struct binding initialized by copying a value (a call result, a place, an element of an `args<T>` pack)
// into the storage at `baseLocal`: the value is evaluated (an `args<T>` element of a struct is read in place, a packed
// `try` of a scalar payload is materialized as its struct block), its slots are copied, a temporary is disarmed
// or a place is copied with its `Copy` helpers, and the binding is registered as owned (a read-only view of a place
// owns nothing) and added to the locals. Returns false with `error` set on failure.
bool lowerStructCopyBindingInit(const BindingInitContext &context,
                                const StructCopyServices &services,
                                int32_t totalSlots,
                                int32_t baseLocal,
                                std::string &error);

} // namespace primec::ir_lowerer
