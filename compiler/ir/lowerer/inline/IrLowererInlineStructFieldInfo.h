#pragma once

#include <string>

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
  std::function<const Definition *(const Expr &, const LocalMap &)> resolveMethodCallDefinition;
  std::function<const Definition *(const Expr &)> resolveDefinitionCall;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
  const SemanticProgram *semanticProgram = nullptr;
  const SemanticProductIndex *semanticIndex = nullptr;
};

// What the local of the constructor field `fieldParam` holds (its kind, mutability and struct layout).
bool inferInlineStructFieldLocalInfo(const InlineStructFieldAdapters &adapters,
                                     const Expr &fieldParam,
                                     const LocalMap &fieldLocals,
                                     LocalInfo &infoOut,
                                     std::string &errorOut);

} // namespace primec::ir_lowerer
