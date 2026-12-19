#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>
#include <unordered_map>

#include "calls/IrLowererCallHelpers.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "statements/IrLowererStatementBindingHelpers.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// The binding statement whose local is being described.
struct BindingLocalInfoInput {
  const HirExprView stmt;
  // The statement itself, or a copy that spells the type the semantic product recorded for a local declared `auto`.
  const HirExprView bindingTypeExpr;
  const HirExprView init;
  const LocalMap &localsIn;
  bool semanticLocalAutoBinding;
};

// The queries the description of a binding's local needs. Built once per lowering.
struct BindingLocalInfoServices {
  const CallResolutionAdapters &callResolutionAdapters;
  std::string &error;
  const std::unordered_map<std::string, HirDefinitionPtr> &defMap;
  ExprPredicateFn isBindingMutable;
  ResolveMethodCallDefinitionFn resolveMethodCallDefinition;
  ResolveDefinitionCallFn resolveDefinitionCall;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
  ExprLocalsValueKindFn inferExprKind;
  std::function<std::string(const HirExprView &, const LocalMap &)> inferStructExprPath;
  ResolveStructTypeNameFn resolveStructTypeName;
  ResolveStructSlotLayoutFn resolveStructSlotLayout;
  ExprLocalInfoVisitorFn setReferenceArrayInfo;
  ExprLocalInfoVisitorFn applyStructArrayInfo;
  ExprLocalInfoVisitorFn applyStructValueInfo;
  ExprPredicateFn isFileErrorBinding;
  ValueKindFromTypeNameFn valueKindFromTypeName;
};

// Describes the local a binding declares (`info`): its kind, value kind, struct type, result and file-handle shape
// and element layout, from the binding's declared type, the semantic product and the initializer. `bindingTypeInfo`
// is the declared-type inference the caller already made. Returns false when a result lookup fails (`error` set).
bool buildBindingLocalInfo(const BindingLocalInfoInput &in,
                           const StatementBindingTypeInfo &bindingTypeInfo,
                           const BindingLocalInfoServices &services,
                           LocalInfo &info);

} // namespace primec::ir_lowerer
