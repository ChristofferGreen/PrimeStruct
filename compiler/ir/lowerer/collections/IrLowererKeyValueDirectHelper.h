#pragma once

#include <functional>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <string>

#include "pipeline/IrLowererLowerStatementsExprHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/frontend/SemanticProduct.h"
#include "core/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// What the key-value paths of a call to a directly resolved definition need from the expression lowerer.
struct KeyValueCallServices {
  StatementsExprContext &helpers;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;
  std::function<bool(const HirExprView &, const LocalMap &)> emitExpr;
  std::function<std::string(const HirExprView &)> resolveExprPath;
};

// Whether `candidate` is a key-value `at`/`at_unsafe` access of a wrapper's result, which a struct parameter cannot
// take (the helper spelling, the direct helper path or the resolved path names the access).
bool isWrapperReturnedKeyValueAccessCall(const HirExprView &candidate,
                                         const KeyValueCallServices &services);

enum class KeyValueCallResult { NotThisKind, Emitted, Failed };

// A call to `directCallee` spelled as a key-value helper or constructor: a key-value entry constructor or a
// helper of the key-value family is inlined, a wrapper-returned access is diagnosed, and an explicit canonical `at`
// of a key-value receiver is lowered as the builtin access. `rawPath` is the direct helper path of the call and
// `resolvedExprPath` its resolved path. NotThisKind when the call has none of these shapes.
KeyValueCallResult tryLowerKeyValueDirectCall(const HirExprView &expr,
                                              const LocalMap &locals,
                                              const HirDefinitionView &directCallee,
                                              const std::string &rawPath,
                                              const std::string &resolvedExprPath,
                                              const KeyValueCallServices &services,
                                              std::string &error);

} // namespace primec::ir_lowerer
