#pragma once

#include <cstdint>
#include "core/IrLowererHirProgramView.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "flow/IrLowererOnErrorHelpers.h"
#include "core/IrLowererRuntimeErrorHelpers.h"
#include "pipeline/IrLowererLowerStatementsSourceMapStep.h"
#include "statements/IrLowererStatementCallHelpers.h"
#include "primec/support/CallbackTypes.h"

namespace primec::ir_lowerer {

struct LowerStatementsCallsStageInput {
  const HirProgramView *program = nullptr;
  HirDefinitionPtr entryDef = nullptr;
  const std::vector<std::string> *defaultEffects = nullptr;
  const std::vector<std::string> *entryDefaultEffects = nullptr;

  std::unordered_map<std::string, HirDefinitionPtr> *defMap = nullptr;
  const std::unordered_set<std::string> *structNames = nullptr;
  OnErrorByDefinition *onErrorByDef = nullptr;
  std::vector<std::string> *stringTable = nullptr;
  std::unordered_map<std::string, std::vector<InstructionSourceRange>> *instructionSourceRangesByFunction =
      nullptr;
  const std::unordered_map<std::string, FunctionSyntaxProvenance> *functionSyntaxProvenanceByName = nullptr;
  std::optional<OnErrorHandler> *currentOnError = nullptr;
  std::optional<ResultReturnInfo> *currentReturnResult = nullptr;
  bool *sawReturn = nullptr;
  int32_t *nextLocal = nullptr;
  int32_t *onErrorTempCounter = nullptr;

  bool returnsVoid = false;
  bool entryHasResultInfo = false;
  const ResultReturnInfo *entryResultInfo = nullptr;

  IrFunction *function = nullptr;
  // Name the parameters of each function in `IrFunction::localDebugSlots` (a debugger compile).
  bool nameLocals = false;
  LocalMap *locals = nullptr;
  IrModule *outModule = nullptr;

  ExprLocalsValueKindFn inferExprKind;
  ExprLocalsPredicateFn emitExpr;
  std::function<bool(const HirExprView &, LocalMap &)> emitStatement;
  Int32ProviderFn allocTempLocal;
  std::function<void(const std::string &, const HirExprView &, size_t, size_t)>
      appendInstructionSourceRange;

  // Interns the text of a failed contract (a real function checks its `require` and `ensure` contracts itself).
  InternRuntimeErrorStringFn internString;
  ActionFn pushFileScope;
  ActionFn emitCurrentFileScopeCleanup;
  // The shared exit path of a body (IrLowererSharedReturnExits.h); empty: bodies keep their inline cleanups.
  SharedReturnExitHooks sharedReturnExits;
  ActionFn popFileScope;

  ExprStringFn resolveExprPath;
  std::function<HirDefinitionPtr(const HirExprView &, const LocalMap &)>
      resolveMethodCallDefinition;
  std::function<HirDefinitionPtr(const HirExprView &)> resolveDefinitionCall;
  std::function<bool(const std::string &, ReturnInfo &)> getReturnInfo;
  std::function<bool(const std::string &, StructSlotLayoutInfo &)> resolveStructSlotLayout;
  std::function<bool(const HirExprView &, const HirDefinitionView &, const LocalMap &, bool)>
      emitInlineDefinitionCall;

  ExprPredicateFn isTailCallCandidate;
  std::function<bool(const HirDefinitionView &)> isStructDefinition;
  ExprLocalsPredicateFn isArrayCountCall;
  ExprLocalsPredicateFn isStringCountCall;
  ExprLocalsPredicateFn isVectorCapacityCall;
  std::function<bool(
      const HirDefinitionView &, int32_t &, LocalMap &, HirBuiltExpr &, std::string &)>
      buildDefinitionCallContext;
  ActionFn resetDefinitionLoweringState;

  // TODO-4747 Phase 1: definitions selected for real (non-inlined)
  // Call/CallVoid emission, in the fixed order they were assigned
  // reservation indices 0..N-1 - see computeRealCallEligibleDefinitionPaths
  // and LowerSetupStageState::realCallEligibleOrder/realCallReservationIndex.
  // Null/empty when nothing is eligible (the common case today).
  const std::vector<std::string> *realCallEligibleOrder = nullptr;
  const std::unordered_map<std::string, uint64_t> *realCallReservationIndex = nullptr;
  // `--emit=lib`: the roots of the library. Unreached functions are dropped from these as well as from the entry
  // (a stub that the lowerer removes afterwards).
  const std::vector<std::string> *libraryRoots = nullptr;
  // The address ABI (LowerSetupStageState::realCallAllowStructs): every parameter, and the receiver, arrives as one
  // slot holding what the inlined call would have bound - a scalar or an address.
  bool realCallAddressAbi = false;
  // The address ABI: gives the `copy` and `move` parameters of a real-call body (`locals`) their drop flags in the
  // body's scope, just pushed, as an inlined call does at its call site; the body destroys them unless it moves them on.
  std::function<bool(const HirDefinitionView &, LocalMap &, std::string &)> registerOwnedParameters;
  // The slots of the payload block of a `Result<V, E>` with a struct value that a real call of the definition returns
  // through a block of its caller (realCallPackedResultSlots), or 0; null: none.
  std::function<int32_t(const HirDefinitionView &)> realCallPackedResultSlots;
  // A runtime error in a real-call body ends the program with `Trap 3` (targets that run `Trap`: the VM, the optimizing
  // C++ emitters and native) instead of returning 3 to the caller.
  bool runtimeErrorsTrap = false;
  // GLSL: no trap and no host to report to, so a runtime error in a real-call body is a compile error (the other
  // targets without a trap, serialized IR, keep returning 3 from the callee).
  bool refuseRuntimeErrorsInCalls = false;

  // Points at LowerSetupStageState::setupLocalsOrchestration.entryReturnConfig.returnsVoid
  // - the return-statement lowering machinery reached via `emitStatement`
  // above reads this shared field by reference (bound once, when the entry's
  // closures were built) rather than accepting a per-body value, so lowering
  // a real-call-eligible body whose void-ness differs from the entry's must
  // temporarily overwrite it (and restore it afterward) or every top-level
  // `return(...)` in that body gets validated against the entry's void-ness
  // instead of its own.
  bool *entryReturnsVoidStorage = nullptr;
  // Points at entryReturnConfig.realCallStructReturnLocal (see EntryReturnConfig).
  int32_t *realCallStructReturnStorage = nullptr;
  // The C layout of a struct under --c-layout-structs, or null: a flat layout(c) struct parameter of a real call arrives
  // as the machine address of the caller's C-layout copy.
  std::function<std::shared_ptr<const CLayoutStructInfo>(const std::string &)> cLayoutOf = {};
};

bool runLowerStatementsCallsStage(const LowerStatementsCallsStageInput &input,
                                  std::string &errorOut);

} // namespace primec::ir_lowerer
