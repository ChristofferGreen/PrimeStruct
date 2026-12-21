#pragma once

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <optional>
#include <string>
#include <vector>

#include "inline/IrLowererInlineCallContext.h"
#include "inline/IrLowererInlineCallContextHelpers.h"
#include "primec/support/Diagnostics.h"

namespace primec::ir_lowerer {

// One expansion of a definition into the caller: the callee's parameters are bound to the arguments, the
// parameters it owns are registered for destruction, and its body is lowered in its own context (or, for a real
// call under the address ABI, the bound parameters are the call's arguments). The steps are in
// IrLowererInlineExpansion.cpp (the call and its arguments), IrLowererInlineParameterBinding.cpp (the parameters)
// and IrLowererInlineExpansionEmit.cpp (the call and the body).
class InlineExpansion : public InlineCallContext {
public:
  InlineExpansion(const InlineCallContext &context,
                  DiagnosticSinkReport *diagnosticInfo,
                  const std::optional<uint64_t> &addressAbiCallImmIn);

  bool run();

private:
  using InlineContext = LowerReturnEmitInlineContext;
  enum class ParameterOwnership { Pass, Handled, Failed };

  DiagnosticSink diagnosticSink;
  const std::optional<uint64_t> addressAbiCallImm;
  // A real call of a definition that is also being expanded around this call (a lifecycle helper reached from its
  // own expansion) binds its parameters here without expanding the body, so the outer expansion's stack entry
  // steps aside for the call and returns after it.
  const bool realCallReentry;
  ir_lowerer::InlineDefinitionCallContextSetup callSetup;
  bool structDef = false;
  std::optional<OnErrorHandler> callerOnError;
  std::optional<ResultReturnInfo> callerReturnResult;
  HirParameterList callParams;
  std::vector<HirExprPtr> orderedArgs;
  std::vector<HirExprPtr> packedArgs;
  size_t packedParamIndex = 0;
  bool argumentsFromCallSite = false;
  LocalMap calleeLocals;

  // The return facts of the callee and the inline stack entry of this call; false with `error`
  // set when the callee cannot be inlined.
  bool prepareCallSetup();
  // Emits an argument written at the call site: it belongs to the caller, so a `try(...)` among them reports
  // through the caller's `on_error` and return type, not the callee's.
  bool emitArgumentInCaller(const HirExprView &argExpr, const LocalMap &argLocals);
  // Takes this call off the inline stack again (and puts back the entry a real call stepped aside).
  void popInlineStack();
  // The arguments of the call in the parameter order of the callee.
  bool orderCallArguments();
  // A call of a struct definition is its constructor: the arguments fill the fields of the new
  // value.
  bool emitStructDefinitionArguments();
  // Whether `arg` is one of the arguments written at the call site (or a default of the callee).
  bool writtenAtCallSite(HirExprPtr arg, const std::vector<HirExprView> &written) const;
  // The arguments written at the call site are evaluated in the caller, before the callee starts,
  // so one of them may call this same definition: `twice(twice(x))` is not recursion. A default
  // argument belongs to the callee and stays guarded.
  void claimCallSiteArguments();
  void captureLoweringDiagnosticPrimarySpan(const HirExprView &expr);
  // Binds the parameters of the callee to the arguments in the callee locals (the call site binds
  // the parameters of a real call the same way).
  bool bindParameters();
  // An `array<T>` parameter reads struct elements by their slots; a `copy` one owns a copy of the
  // caller's array.
  ParameterOwnership
  registerArrayParameter(const HirExprView &param, HirExprPtr argExpr, bool temporaryArg);
  // A builtin `vector<T>` `copy` parameter gets a buffer of its own, except from a fresh vector
  // or `move(x)`, which the callee takes over; a fresh vector passed to a read-only parameter
  // belongs to the callee too.
  ParameterOwnership
  registerBuiltinVectorParameter(const HirExprView &param, HirExprPtr argExpr, bool temporaryArg);
  // An `args<T>` pack of a struct with a `Destroy` helper owns its elements: the callee's body
  // destroys them, first element first, when it ends.
  ParameterOwnership
  registerArgsPackParameter(const HirExprView &param, HirExprPtr argExpr, bool temporaryArg);
  // A `copy` or `move` parameter, or a temporary argument, is owned by the callee: its sum
  // payload or struct is destroyed when the callee's body ends.
  ParameterOwnership
  registerOwnedValueParameter(const HirExprView &param, HirExprPtr argExpr, bool temporaryArg);
  // A `copy` or `move` parameter is the callee's own value, and so is a temporary argument (a
  // call result or constructor nobody else owns): the callee body's scope destroys it unless the
  // callee moves it on (docs/spec/value-lifecycle.md, Ownership).
  bool registerOwnedParameters();
  // A real call under the address ABI: the bound parameter locals are the arguments.
  bool emitAddressAbiCall();
  // The gpu locals of the callee and its `requires` contracts.
  bool checkCalleeContracts();
  // The body of the callee in its own context: its statements, its `ensures` contracts and its
  // return value.
  bool emitCalleeBody();
};

} // namespace primec::ir_lowerer
