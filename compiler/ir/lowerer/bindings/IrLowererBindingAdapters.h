#pragma once

#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using BindingKindFromTransformsFn = std::function<LocalInfo::Kind(const Expr &)>;
using BindingValueKindFromTransformsFn =
    std::function<LocalInfo::ValueKind(const Expr &, LocalInfo::Kind)>;

struct BindingTypeAdapters {
  BindingKindFromTransformsFn bindingKind{};
  ExprPredicateFn isBindingMutable{};
  ExprPredicateFn isStringBinding{};
  ExprPredicateFn isFileErrorBinding{};
  BindingValueKindFromTransformsFn bindingValueKind{};
  ExprLocalInfoVisitorFn setReferenceArrayInfo{};
};

// How many times a binding adapter answered from the semantic product or the transforms because the HIR had no type for the
// binding. A lowering that reads every binding from the HIR leaves it unchanged.
uint64_t bindingFallbackReadCount();
BindingTypeAdapters makeBindingTypeAdapters(const SemanticProgram *semanticProgram = nullptr);
// The `this` parameter the lowerer builds for a struct helper (`makeStructHelperThisParam`): a reference to the struct.
bool isStructHelperThisParam(const Expr &expr);

// Whether the binding or parameter spells its type, read from the HIR in scope (`HirLocalDecl::hasExplicitType`).
// A binding the HIR knows nothing of answers false and is counted as a fallback read.
bool bindingSpellsTypeInHir(const Expr &expr);

} // namespace primec::ir_lowerer
