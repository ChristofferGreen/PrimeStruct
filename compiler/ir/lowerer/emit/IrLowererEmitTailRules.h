#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <unordered_map>

#include "emit/IrLowererLowerEmitExprTailDispatchHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "primec/ir/Ir.h"
#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// The plain-data inputs of the rules that run before the inline and native call dispatch of `emitExpr`. Each rule
// looks at one call shape and emits it, or says it does not apply.
struct EmitTailRuleContext {
  TailDispatchContext &helpers;
  IrFunction &function;
  std::string &error;
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  std::function<bool(const HirExprView &, const LocalMap &)> emitExpr;
  std::function<LocalInfo::ValueKind(const HirExprView &, const LocalMap &)> inferExprKind;
  std::function<int32_t()> allocTempLocal;
  std::function<void()> emitArrayIndexOutOfBounds;
  std::function<std::string(const HirExprView &)> resolveExprPath;
  std::function<bool(const std::string &, const std::string &, std::string &)>
      resolveStructTypeName;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
};

// Each rule returns no value when its call shape is not the one it handles, true when it emitted the call and
// false when emitting failed (with the context's `error` set).

// `count` of a `soa<T>` local, spelled as the canonical helper or as a method call. `rawPath` is the call's direct
// helper path without a generated suffix.
std::optional<bool> tryEmitSoaCountRule(const HirExprView &callExpr,
                                        const std::string &rawPath,
                                        const LocalMap &localsIn,
                                        const EmitTailRuleContext &ctx);

// `get` and `ref` of a `soa<T>` local: the element of the column storage, read with the stride of T.
std::optional<bool> tryEmitSoaElementRule(const HirExprView &callExpr,
                                          const std::string &rawPath,
                                          const LocalMap &localsIn,
                                          const EmitTailRuleContext &ctx);

// `field_count` and `field_capacity` of the internal soa storage types.
std::optional<bool> tryEmitInternalSoaMetadataRule(const HirExprView &callExpr,
                                                   const LocalMap &localsIn,
                                                   const EmitTailRuleContext &ctx);

// `at` and `at_unsafe` of a builtin vector, unless a user definition overrides the helper.
std::optional<bool> tryEmitVectorIndexedAccessRule(const HirExprView &callExpr,
                                                   const LocalMap &localsIn,
                                                   const EmitTailRuleContext &ctx);

} // namespace primec::ir_lowerer
