#pragma once

#include <string>
#include "core/IrLowererHirExprView.h"

#include "pipeline/IrLowererLowerSetupStage.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "operators/IrLowererSetupMathHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

// What the lowering of a literal or of a name needs: the function being built, the string table, the entry
// arguments and the math constants. Built once per lowering; `allocTempLocal` is a reference because the expression
// lowerer assigns it after the services exist.
struct NameLiteralServices {
  LowerSetupStageState &setupStage;
  std::string &error;
  const Int32ProviderFn &allocTempLocal;
  InternRuntimeErrorStringFn internString;
  const bool &hasEntryArgs;
  const std::string &entryArgsName;
  GetSetupMathConstantNameFn getMathConstantName;
};

// An integer literal: `i64` and `u64` push a 64-bit constant, every other width must fit `i32`.
bool emitIntegerLiteral(const NameLiteralServices &services, const HirExprView &expr);

// A string literal: the decoded text is interned in the string table and its index pushed.
bool emitStringLiteral(const NameLiteralServices &services, const HirExprView &expr);

// A bool literal: pushes 0 or 1.
bool emitBoolLiteral(const NameLiteralServices &services, const HirExprView &expr);

// A name: the local it names (a task handle is waited, a task result struct taken over from its heap block, a
// reference to a scalar loaded through its pointer), or a math constant (`pi`, `tau`, `e`).
bool emitNameExpr(const NameLiteralServices &services,
                  const HirExprView &expr,
                  const LocalMap &localsIn);

} // namespace primec::ir_lowerer
