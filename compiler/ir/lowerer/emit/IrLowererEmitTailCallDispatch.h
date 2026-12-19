#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <vector>

#include "emit/IrLowererEmitTailRules.h"
#include "pipeline/IrLowererLowerReturnEmitStage.h"
#include "emit/IrLowererNativeTailArrayVectorTarget.h"
#include "inference/IrLowererSetupTypeHelpers.h"
#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"

namespace primec::ir_lowerer {

// What the call dispatch at the end of `emitExpr` needs beyond the rule context: the inline-call emitter, the entry
// arguments, the string table and the runtime error emitters. Built once per lowering; the members that change while
// lowering (the string table, the dynamic-string flag) are references.
struct TailCallServices {
  const EmitTailRuleContext &rules;
  const NativeTailArrayVectorServices &arrayVector;
  const LowerReturnEmitInlineDefinitionCallFn &emitInlineDefinitionCall;
  const ResolveMethodCallDefinitionFn &resolveMethodCallDefinition;
  const bool &hasEntryArgs;
  const std::string &entryArgsName;
  const ExprLocalsPredicateFn &isEntryArgsName;
  const std::function<bool(const HirExprView &, const LocalMap &, int32_t &, size_t &)>
      &resolveStringTableTarget;
  const std::vector<std::string> &stringTable;
  const bool &allowDynamicStrings;
  const ActionFn &emitStringIndexOutOfBounds;
  const ActionFn &emitMapKeyNotFound;
};

// Emits a call that no earlier rule of `emitExpr` handled, by running the rules in order: soa `count` and `get`, the
// key-value helper rewrites, the soa storage metadata, builtin vector indexing, vector metadata helpers, inline
// definition calls and the native builtin calls. Returns no value when none applies (the call falls through to the
// operator and statement paths), true when it emitted the call and false when emitting failed (`error` set).
std::optional<bool> emitCallTailDispatch(const HirExprView &expr,
                                         const LocalMap &localsIn,
                                         const TailCallServices &services);

} // namespace primec::ir_lowerer
