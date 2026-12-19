#pragma once

#include <functional>
#include "core/IrLowererHirExprView.h"
#include <string>
#include <vector>

#include "core/IrLowererSharedTypes.h"
#include "strings/IrLowererStringLiteralHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"

namespace primec::ir_lowerer {

using InternRuntimeErrorStringFn = std::function<int32_t(const std::string &)>;

// A runtime error prints its message and returns 3 from the function being lowered, which ends the program when that
// is the entry. While a scope with `trap` set is open (the lowering emits the body of a function it calls instead of
// inlining), it ends the program with a Trap instead, from whatever frame runs it.
class RuntimeErrorsTrapScope {
public:
  explicit RuntimeErrorsTrapScope(bool trap);
  ~RuntimeErrorsTrapScope();
  // True once, after a runtime error was lowered inside this scope on a target without `Trap`: the error only returns 3
  // from the called function, so the program would carry on. The caller refuses such a program (GLSL has no host to
  // report to and no way to end the program from a callee).
  static bool takeFaultThatDoesNotEndProgram();
  // Ends `function` with exit code 3 as a runtime error does: a `Trap` inside a scope with `trap` set, else a return
  // of 3 from the function. The message is the caller's to print.
  static void emitExitWithCodeThree(IrFunction &function);
  RuntimeErrorsTrapScope(const RuntimeErrorsTrapScope &) = delete;
  RuntimeErrorsTrapScope &operator=(const RuntimeErrorsTrapScope &) = delete;

private:
  bool saved_ = false;
  bool savedInCallScope_ = false;
  bool savedFault_ = false;
};

// A runtime error prints its message to stderr unless the target has no output (the browser Wasm profile, which only
// ends the program). One scope covers a whole lowering.
class RuntimeErrorMessagesScope {
public:
  explicit RuntimeErrorMessagesScope(bool print);
  ~RuntimeErrorMessagesScope();
  RuntimeErrorMessagesScope(const RuntimeErrorMessagesScope &) = delete;
  RuntimeErrorMessagesScope &operator=(const RuntimeErrorMessagesScope &) = delete;

private:
  bool saved_ = true;
};

struct RuntimeErrorEmitters {
  ActionFn emitArrayIndexOutOfBounds{};
  ActionFn emitPointerIndexOutOfBounds{};
  ActionFn emitStringIndexOutOfBounds{};
  ActionFn emitMapKeyNotFound{};
  ActionFn emitVectorIndexOutOfBounds{};
  ActionFn emitVectorPopOnEmpty{};
  ActionFn emitVectorCapacityExceeded{};
  ActionFn emitVectorReserveNegative{};
  ActionFn emitVectorReserveExceeded{};
  ActionFn emitLoopCountNegative{};
  ActionFn emitPowNegativeExponent{};
};

struct RuntimeErrorAndStringLiteralSetup {
  StringLiteralHelperContext stringLiteralHelpers{};
  RuntimeErrorEmitters runtimeErrorEmitters{};
};
enum class FileErrorWhyCallEmitResult {
  NotHandled,
  Emitted,
  Error,
};

RuntimeErrorAndStringLiteralSetup makeRuntimeErrorAndStringLiteralSetup(
    std::vector<std::string> &stringTable, IrFunction &function, std::string &error);
RuntimeErrorEmitters makeRuntimeErrorEmitters(IrFunction &function, const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitArrayIndexOutOfBounds(IrFunction &function,
                                                 const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitPointerIndexOutOfBounds(IrFunction &function,
                                                   const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitStringIndexOutOfBounds(IrFunction &function,
                                                  const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitMapKeyNotFound(IrFunction &function, const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitVectorIndexOutOfBounds(IrFunction &function,
                                                  const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitVectorPopOnEmpty(IrFunction &function, const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitVectorCapacityExceeded(IrFunction &function,
                                                  const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitVectorReserveNegative(IrFunction &function,
                                                 const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitVectorReserveExceeded(IrFunction &function,
                                                 const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitLoopCountNegative(IrFunction &function, const InternRuntimeErrorStringFn &internString);
ActionFn makeEmitPowNegativeExponent(IrFunction &function, const InternRuntimeErrorStringFn &internString);

void emitArrayIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitPointerIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitStringIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitMapKeyNotFound(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitVectorIndexOutOfBounds(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitVectorPopOnEmpty(IrFunction &function, const InternRuntimeErrorStringFn &internString);
// `send` of a /std/sync Channel that was closed.
void emitSendOnClosedChannel(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitVectorCapacityExceeded(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitVectorReserveNegative(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitVectorReserveExceeded(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitLoopCountNegative(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitPowNegativeExponent(IrFunction &function, const InternRuntimeErrorStringFn &internString);
void emitFileErrorWhy(IrFunction &function, int32_t errorLocal, const InternRuntimeErrorStringFn &internString);
FileErrorWhyCallEmitResult
tryEmitFileErrorWhyCall(const HirExprView &expr,
                        const LocalMap &localsIn,
                        const ExprLocalsPredicateFn &emitExpr,
                        const Int32ProviderFn &allocTempLocal,
                        const EmitInstructionFn &emitInstruction,
                        const std::function<void(int32_t)> &emitFileErrorWhy,
                        std::string &error);

} // namespace primec::ir_lowerer
