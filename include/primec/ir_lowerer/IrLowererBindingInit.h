#pragma once

#include <functional>
#include <string>
#include <vector>

#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// What the lowering of a struct-typed binding's initializer needs, as plain data and two callbacks: one function per
// initializer kind takes this instead of reaching into the statement lowerer's locals.
struct BindingInitContext {
  // The binding statement and its initializer expression.
  const Expr &stmt;
  const Expr &init;
  // The definition the initializer calls, or null when it names none.
  const Definition *initCallee = nullptr;
  // The binding's local; `index` is set here, the drop flag by `registerOwned`.
  LocalInfo &info;
  // The locals in scope; the binding is added here once it is lowered.
  LocalMap &locals;
  // The next free local slot of the function being lowered.
  int32_t &nextLocal;
  // The instruction list of the function being lowered.
  std::vector<IrInstruction> &instructions;
  // Lowers an expression to its value.
  const std::function<bool(const Expr &, const LocalMap &)> &emitExpr;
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

} // namespace primec::ir_lowerer
