#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <unordered_set>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "inline/IrLowererInlineStructArgHelpers.h"
#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// What the lowering of a struct-typed binding's initializer needs, as plain data and two callbacks: one function per
// initializer kind takes this instead of reaching into the statement lowerer's locals.
struct BindingInitContext {
  // The binding statement and its initializer expression.
  const HirExprView stmt;
  const HirExprView init;
  // The definition the initializer calls, or null when it names none.
  HirDefinitionPtr initCallee = nullptr;
  // The binding's local; `index` is set here, the drop flag by `registerOwned`.
  LocalInfo &info;
  // The locals in scope; the binding is added here once it is lowered.
  LocalMap &locals;
  // The next free local slot of the function being lowered.
  int32_t &nextLocal;
  // The instruction list of the function being lowered.
  std::vector<IrInstruction> &instructions;
  // Lowers an expression to its value.
  const std::function<bool(const HirExprView &, const LocalMap &)> &emitExpr;
  // Makes `info` owned by the innermost scope when its type needs destroying.
  const std::function<void(LocalInfo &)> &registerOwned;
};

enum class BindingInitOutcome {
  // The initializer is not of this kind; nothing was emitted.
  NotThisKind,
  // The binding is lowered and added to the locals.
  Lowered,
  // Lowering failed; the caller's error text is set.
  Failed,
};

// The map-like initializer: a key/value map built by `map<K, V>(...)` sugar with no stdlib constructor in scope, or
// returned by value from a definition. Such a map is a heap pointer to an inline [count, key, value, ...] region, so
// it is stored in one slot instead of struct-copying the map backing layout, which would read past the smaller
// region. A map a definition returns by value is registered as owned: its two buffers are freed when the scope ends.
BindingInitOutcome lowerMapLikeBindingInit(const BindingInitContext &context);

// What lowering `Type{...}` into a struct binding needs besides the context: the struct names, the layout and
// type queries, and the copy and call emitters of the function being lowered.
struct BraceConstructorServices {
  const std::unordered_set<std::string> &structNames;
  ResolveInlineStructSlotLayoutFn resolveStructSlotLayout;
  ExprLocalsValueKindFn inferExprKind;
  InferInlineStructExprPathFn inferStructExprPath;
  // The local info of a constructor field from its parameter expression.
  InferInlineStructFieldLocalInfoFn inferFieldLocalInfo;
  EmitInlineStructCopySlotsFn emitStructCopySlots;
  Int32ProviderFn allocTempLocal;
  // The `Copy` helper definition of a struct path, or null.
  std::function<HirDefinitionPtr(const std::string &)> findCopyHelper;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  std::function<bool(const HirExprView &, const LocalMap &)> isTemporaryCopySource;
  ReturnedArrayFieldInitFn emitReturnedArrayFieldInit;
};

// Whether the initializer is a brace constructor of the binding's own struct type.
bool isOwnStructBraceConstructorInit(const BindingInitContext &context);

// Lowers `Type{...}` into the binding's storage at `baseLocal`: each field is initialized in place from its argument
// (a temporary is taken over, a place is copied with its `Copy` helpers), then the binding is registered as owned and
// added to the locals. Returns false with `error` set on failure. Call only when
// `isOwnStructBraceConstructorInit(context)`.
bool lowerBraceConstructorBindingInit(const BindingInitContext &context,
                                      const BraceConstructorServices &services,
                                      int32_t baseLocal,
                                      std::string &error);

} // namespace primec::ir_lowerer
