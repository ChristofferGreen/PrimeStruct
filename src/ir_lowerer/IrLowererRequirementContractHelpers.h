#pragma once

#include <functional>
#include <string>
#include <vector>

#include "primec/ir_lowerer/IrLowererRuntimeErrorHelpers.h"
#include "primec/ast/Ast.h"
#include "primec/ir/Ir.h"
#include "primec/ir_lowerer/IrLowererSharedTypes.h"

namespace primec::ir_lowerer {

// One runtime-checkable require(...) contract on a definition, rebuilt as the
// comparison expression the normal expression emitter can lower.
struct RequirementContractCheck {
  Expr predicate;
  std::string sourceText;
};

// Collects the runtime-checkable require(...) contracts on a definition.
// Compile-time predicates (already discharged by semantic validation) are
// skipped. Returns false when a contract names a runtime operand this
// lowering slice cannot emit, so contracts never silently lose their check.
bool collectRequirementContractChecks(const Definition &definition,
                                      std::vector<RequirementContractCheck> &checksOut,
                                      std::string &error);

// Emits the function-entry precondition checks for the runtime contracts on a
// definition. On contract failure the lowered code prints a deterministic
// message naming the definition and predicate, then fails with exit code 3.
bool emitRequirementContractChecks(
    const Definition &definition,
    IrFunction &function,
    const std::function<bool(const Expr &)> &emitPredicateExpr,
    const InternRuntimeErrorStringFn &internString,
    std::string &error);

// The runtime-checkable ensure(...) postconditions of a definition. A predicate over a name that is neither a
// parameter nor `result`, or one that is not a comparison, is an error: a postcondition has no compile-time discharge.
bool collectEnsureContractChecks(const Definition &definition,
                                 std::vector<RequirementContractCheck> &checksOut,
                                 std::string &error);

// Emits the postcondition checks of a definition after its body, with the returned value in the local named
// `result` of the caller's locals. A failed check prints `ensure contract failed on <definition>: <predicate>` to
// stderr and fails with exit code 3, as a failed require(...) does.
bool emitEnsureContractChecks(const Definition &definition,
                              IrFunction &function,
                              const std::function<bool(const Expr &)> &emitPredicateExpr,
                              const InternRuntimeErrorStringFn &internString,
                              std::string &error);

// The postcondition checks of an inlined call, after its body: the returned value (`returnLocal`, -1 for a void
// result, of kind `returnKind`) is bound to the name `result` in `calleeLocals` while the predicates run. A definition
// without ensure(...) costs nothing. A result that is not an integer or a bool is an error.
bool lowerEnsureContracts(const Definition &callee,
                          LocalMap &calleeLocals,
                          int32_t returnLocal,
                          LocalInfo::ValueKind returnKind,
                          IrFunction &function,
                          const std::function<bool(const Expr &)> &emitPredicateExpr,
                          const InternRuntimeErrorStringFn &internString,
                          std::string &error);

// The postcondition checks of a real function (a library's root, a function a library declares), once its body is
// emitted from `bodyStart` on: every return of the body (a scalar or bool value on the stack) jumps to one epilogue
// that stores the value in `resultLocal`, runs the checks with that value bound to `result`, and returns it. A
// definition without ensure(...) costs nothing; a result that is not an integer or a bool is an error.
bool lowerRealCallEnsureContracts(const Definition &callee,
                                  LocalMap &calleeLocals,
                                  size_t bodyStart,
                                  int32_t resultLocal,
                                  LocalInfo::ValueKind returnKind,
                                  IrFunction &function,
                                  const std::function<bool(const Expr &)> &emitPredicateExpr,
                                  const InternRuntimeErrorStringFn &internString,
                                  std::string &error);

} // namespace primec::ir_lowerer
