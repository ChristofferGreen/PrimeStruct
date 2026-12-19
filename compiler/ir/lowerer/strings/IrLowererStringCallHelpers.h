#pragma once

#include <cstddef>
#include "core/IrLowererHirExprView.h"
#include <cstdint>
#include <functional>
#include <string>

#include "core/IrLowererSharedTypes.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

enum class StringCallSource { None, TableIndex, ArgvIndex, RuntimeIndex };

struct StringBindingInfo {
  bool found = false;
  bool isString = false;
  LocalInfo::ValueKind inferredKind = LocalInfo::ValueKind::Unknown;
  int32_t localIndex = 0;
  StringCallSource source = StringCallSource::None;
  int32_t stringIndex = -1;
  bool argvChecked = true;
};

enum class StringCallEmitResult { Handled, NotHandled, Error };

struct StringIndexOps {
  IrOpcode pushZero = IrOpcode::PushI64;
  IrOpcode cmpLt = IrOpcode::CmpLtI64;
  IrOpcode cmpGe = IrOpcode::CmpGeI64;
  bool skipNegativeCheck = false;
};

using InternStringFn = std::function<int32_t(const std::string &)>;
using LookupStringBindingFn = std::function<StringBindingInfo(const std::string &)>;
using ResolveArrayAccessNameFn = std::function<bool(const HirExprView &, std::string &)>;
using ResolveStringIndexOpsFn =
    std::function<bool(const HirExprView &, const std::string &, StringIndexOps &, std::string &)>;
using InferCallValueKindFn = std::function<LocalInfo::ValueKind(const HirExprView &)>;

StringCallEmitResult emitLiteralOrBindingStringCallValue(const HirExprView &arg,
                                                         const InternStringFn &internString,
                                                         const EmitInstructionFn &emitInstruction,
                                                         const LookupStringBindingFn &lookupBinding,
                                                         StringCallSource &sourceOut,
                                                         int32_t &stringIndexOut,
                                                         bool &argvCheckedOut,
                                                         std::string &error);

StringCallEmitResult emitCallStringCallValue(const HirExprView &arg,
                                             const ResolveArrayAccessNameFn &resolveArrayAccessName,
                                             const ExprPredicateFn &isEntryArgsName,
                                             const ResolveStringIndexOpsFn &resolveStringIndexOps,
                                             const ExprPredicateFn &emitExpr,
                                             const ExprPredicateFn &inferCallReturnsString,
                                             const Int32ProviderFn &allocTempLocal,
                                             const EmitInstructionFn &emitInstruction,
                                             const SizeProviderFn &getInstructionCount,
                                             const PatchInstructionImmFn &patchInstructionImm,
                                             const ActionFn &emitArrayIndexOutOfBounds,
                                             StringCallSource &sourceOut,
                                             bool &argvCheckedOut,
                                             std::string &error);
bool emitStringValueForCallFromLocals(const HirExprView &arg,
                                      const LocalMap &callerLocals,
                                      const InternStringFn &internString,
                                      const EmitInstructionFn &emitInstruction,
                                      const ResolveArrayAccessNameFn &resolveArrayAccessName,
                                      const ExprPredicateFn &isEntryArgsName,
                                      const ResolveStringIndexOpsFn &resolveStringIndexOps,
                                      const ExprPredicateFn &emitExpr,
                                      const ExprPredicateFn &inferCallReturnsString,
                                      const InferCallValueKindFn &inferCallValueKind,
                                      const Int32ProviderFn &allocTempLocal,
                                      const SizeProviderFn &getInstructionCount,
                                      const PatchInstructionImmFn &patchInstructionImm,
                                      const ActionFn &emitArrayIndexOutOfBounds,
                                      LocalInfo::StringSource &sourceOut,
                                      int32_t &stringIndexOut,
                                      bool &argvCheckedOut,
                                      std::string &error);
bool emitStringValueForCallFromLocals(const HirExprView &arg,
                                      const LocalMap &callerLocals,
                                      const InternStringFn &internString,
                                      const EmitInstructionFn &emitInstruction,
                                      const ResolveArrayAccessNameFn &resolveArrayAccessName,
                                      const ExprPredicateFn &isEntryArgsName,
                                      const ResolveStringIndexOpsFn &resolveStringIndexOps,
                                      const ExprPredicateFn &emitExpr,
                                      const ExprPredicateFn &inferCallReturnsString,
                                      const Int32ProviderFn &allocTempLocal,
                                      const SizeProviderFn &getInstructionCount,
                                      const PatchInstructionImmFn &patchInstructionImm,
                                      const ActionFn &emitArrayIndexOutOfBounds,
                                      LocalInfo::StringSource &sourceOut,
                                      int32_t &stringIndexOut,
                                      bool &argvCheckedOut,
                                      std::string &error);

} // namespace primec::ir_lowerer
