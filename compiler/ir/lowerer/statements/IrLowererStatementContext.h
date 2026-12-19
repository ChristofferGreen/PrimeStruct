#pragma once

#include "statements/IrLowererStatementServices.h"
#include "core/IrLowererHirDefinitionView.h"
#include "core/IrLowererHirExprView.h"

namespace primec::ir_lowerer {

// A builtin vector local owns its record only when the initializer makes a fresh vector (the vector constructor or
// a user definition returning one, a `take` of uninitialized storage, a task wait), never when it aliases a name,
// field, element or stdlib accessor result.
bool initializerMakesFreshBuiltinVector(const StatementServices &s,
                                        const LocalInfo &vectorInfo,
                                        const HirExprView &initExpr,
                                        const LocalMap &localsIn);

// A `soa<T>` local owns its record when the initializer makes a fresh soa.
bool initializerMakesFreshSoa(const StatementServices &s,
                              const LocalInfo &soaInfo,
                              const HirExprView &initExpr,
                              const LocalMap &localsIn);

// The definition whose result a `return` statement here returns: the inlined callee, or the function being lowered.
HirDefinitionPtr declaredReturnDefinition(const StatementServices &s);

// Whether the function being lowered is a real call that returns its result in a block of its caller.
bool returnsStructInRealCallBlock(const StatementServices &s);

// The struct a `return` statement returns by value (a real call returns a builtin `map` as its storage struct);
// empty when the declared result is no struct.
std::string declaredStructReturnPath(const StatementServices &s);

// The sum definition the declared result names, from the `return` transform or the semantic product; null when the
// result is no sum.
HirDefinitionPtr declaredSumReturnDefinition(const StatementServices &s);

} // namespace primec::ir_lowerer
