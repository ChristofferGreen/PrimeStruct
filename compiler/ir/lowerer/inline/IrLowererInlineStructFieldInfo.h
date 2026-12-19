#pragma once

#include <string>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

#include "statements/IrLowererStatementBindingHelpers.h"

namespace primec::ir_lowerer {

// The adapters that describe one field of a struct constructor when its definition is inlined. They are named so a
// call site cannot hand one predicate to the slot of another.
struct InlineStructFieldAdapters {
  ExprPredicateFn isBindingMutable;
  BindingKindFn bindingKind;
  BindingValueKindFn bindingValueKind;
  ExprLocalsValueKindFn inferExprKind;
  ExprPredicateFn isFileErrorBinding;
  ExprLocalInfoVisitorFn setReferenceArrayInfo;
  ExprLocalInfoVisitorFn applyStructArrayInfo;
  ExprLocalInfoVisitorFn applyStructValueInfo;
  ExprPredicateFn isStringBinding;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
};

// What the local of the constructor field `fieldParam` holds (its kind, mutability and struct layout).
bool inferInlineStructFieldLocalInfo(const InlineStructFieldAdapters &adapters,
                                     const HirExprView &fieldParam,
                                     const LocalMap &fieldLocals,
                                     LocalInfo &infoOut,
                                     std::string &errorOut);

} // namespace primec::ir_lowerer
