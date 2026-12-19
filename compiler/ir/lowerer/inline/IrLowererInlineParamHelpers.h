#pragma once

#include <cstdint>
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "structs/IrLowererStructTypeHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

using InferInlineParameterLocalInfoFn =
    std::function<bool(const HirExprView &, LocalInfo &, std::string &)>;
using EmitInlineParameterStringValueFn = std::function<bool(
    const HirExprView &, const LocalMap &, LocalInfo::StringSource &, int32_t &, bool &)>;
using InferInlineParameterStructExprPathFn =
    std::function<std::string(const HirExprView &, const LocalMap &)>;
using InferInlineParameterExprKindFn =
    ExprLocalsValueKindFn;
using InferInlineParameterExprLocalInfoFn =
    std::function<bool(const HirExprView &, const LocalMap &, LocalInfo &, std::string &)>;
using ResolveInlineParameterDefinitionCallFn = std::function<HirDefinitionPtr(const HirExprView &)>;
using ResolveInlineParameterStructSlotLayoutFn = std::function<bool(const std::string &, StructSlotLayoutInfo &)>;
using EmitInlineParameterStructCopySlotsFn = std::function<bool(int32_t, int32_t, int32_t)>;
using TrackInlineParameterFileHandleFn = std::function<void(int32_t)>;
// Runs the `Copy` lifecycle helper of `structPath` (when it has one) to fill the copy at
// `destPtrLocal` from the value at `srcPtrLocal`; sets `ranHelper` to whether there was one.
using EmitInlineParameterStructCopyHelperFn = std::function<bool(
    int32_t destPtrLocal, int32_t srcPtrLocal, const std::string &structPath, bool &ranHelper)>;

// Builds a legacy `Result.ok(x)` argument as the stdlib Result sum of the parameter (`structPath`) and
// pushes the address of that sum. Returns nullopt when the argument is not one, or the parameter is
// not a stdlib Result sum.
using EmitInlineParameterResultOkArgumentFn = std::function<std::optional<bool>(
    const HirExprView &arg, const std::string &structPath, const LocalMap &callerLocals)>;

// Whether `callee` is declared `return<Reference<T>>`; `referentTypeOut` is the text of T.
bool definitionReturnsReference(const HirDefinitionView &callee, std::string &referentTypeOut);

// Whether `call` (a plain call or a method call) calls a definition declared `return<Reference<T>>`, so that it
// yields the address of its referent. A failed resolution leaves `error` as it was.
bool callReturnsReference(const HirExprView &call,
                          const ResolveInlineParameterDefinitionCallFn &resolveDefinitionCall,
                          const ResolveInlineParameterDefinitionCallFn &resolveMethodCall,
                          std::string &error);

// The inputs of emitInlineDefinitionCallParameters. The members are in call order, so a designated
// initializer lists them the way the callee consumes them; the ones with a default may be left out.
struct InlineDefinitionCallParameters {
  const std::vector<Expr> &callParams;
  const std::vector<HirExprPtr> &orderedArgs;
  const std::vector<HirExprPtr> &packedArgs;
  size_t packedParamIndex;
  // The inlined callee's path; empty when the caller has none.
  std::string calleePath = {};
  const LocalMap &callerLocals;
  int32_t &nextLocal;
  LocalMap &calleeLocals;
  InferInlineParameterLocalInfoFn inferCallParameterLocalInfo;
  ExprPredicateFn isStringBinding;
  EmitInlineParameterStringValueFn emitStringValueForCall;
  InferInlineParameterStructExprPathFn inferStructExprPath;
  InferInlineParameterExprKindFn inferExprKind;
  ResolveInlineParameterDefinitionCallFn resolveDefinitionCall = {};
  // Resolves a method call through the type of its receiver in the caller's locals (see makeCallOrMethodResolver).
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition = {};
  // Whether an argument reads an element of a builtin vector in place: a place, not a temporary to take over.
  ExprPredicateFn isBuiltinVectorElementPlace = {};
  // Whether an argument is a temporary the parameter takes over, not a place it copies (resolved); an argument
  // shaped like a call is one when unset.
  ExprPredicateFn isTemporaryCopySource = {};
  ResolveInlineParameterStructSlotLayoutFn resolveStructSlotLayout;
  ExprLocalsPredicateFn emitExpr;
  EmitInlineParameterStructCopySlotsFn emitStructCopySlots;
  Int32ProviderFn allocTempLocal;
  EmitInstructionFn emitInstruction;
  TrackInlineParameterFileHandleFn trackFileHandleLocal;
  std::string &error;
  InferInlineParameterExprLocalInfoFn inferExprLocalInfo = {};
  // TODO-5300 round 6: a struct args-pack element (e.g. args<Entry<K,V>>)
  // passed directly as a struct-typed call argument re-emits its bounds
  // check via emitArrayVectorIndexedAccess, which needs a real
  // instructionCount/patchInstructionImm pair to backpatch its
  // JumpIfZero placeholders to the correct forward target. Callers that
  // have direct access to the target IrFunction's instructions (the
  // production ir_lowerer pipeline) must bind these to it; a caller that
  // leaves them unbound keeps the previous (pre-fix) no-op behavior.
  SizeProviderFn instructionCount = {};
  PatchInstructionImmFn patchInstructionImm = {};
  ActionFn emitArrayIndexOutOfBounds = {};
  // `[T copy]` parameters of a type with a `Copy` helper are filled through it.
  EmitInlineParameterStructCopyHelperFn emitStructCopyHelper = {};
  // Whether a value of the struct path holds something to destroy (a `Destroy` helper somewhere in it). An
  // `args<T>` pack of such a struct owns its elements: a place is copied into it and a forwarded pack is copied.
  std::function<bool(const std::string &)> structOwnsResources = {};
  // A `Result.ok(x)` argument of a stdlib Result parameter is constructed as that sum.
  EmitInlineParameterResultOkArgumentFn emitResultOkArgument = {};
  // The C layout of a struct under --c-layout-structs, or null (see structs/IrLowererCLayoutStruct.h).
  std::function<std::shared_ptr<const CLayoutStructInfo>(const std::string &)> cLayoutOf = {};
  // The instruction vector the bindings append to, and the struct names, for building a C-layout constructor argument.
  std::vector<IrInstruction> *instructions = nullptr;
  const std::unordered_set<std::string> *structNames = nullptr;
};

bool emitInlineDefinitionCallParameters(const InlineDefinitionCallParameters &parameters);

} // namespace primec::ir_lowerer
