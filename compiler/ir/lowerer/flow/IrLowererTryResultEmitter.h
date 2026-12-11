#pragma once

#include "flow/IrLowererTryContext.h"

namespace primec::ir_lowerer {

// Emits the operand of a `try` and the paths that leave through its error: the stdlib Result sum, and the
// `on_error` handler call with the return that follows it.
class TryResultEmitter {
public:
  TryResultEmitter(const TryContext &context, const ResultExprInfo &resultInfo);
  ~TryResultEmitter();

  // Emits the operand and stores it in a fresh local, `resultLocal()`.
  bool emitOperand();
  int32_t resultLocal() const;
  // Emits the whole `try` when the operand is the stdlib Result sum; `emitted` says whether it did.
  bool tryEmitStdlibResultSumTry(bool &emitted);
  // Calls the `on_error` handler on `errorLocal` and returns it from the function or the inlined callee.
  bool emitOnErrorReturn(int32_t errorLocal);

private:
  struct Impl;
  Impl *impl;
};

} // namespace primec::ir_lowerer
