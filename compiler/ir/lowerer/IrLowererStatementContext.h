#pragma once

#include "IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// A builtin vector local owns its record only when the initializer makes a fresh vector (the vector constructor or
// a user definition returning one, a `take` of uninitialized storage, a task wait), never when it aliases a name,
// field, element or stdlib accessor result.
bool initializerMakesFreshBuiltinVector(const StatementServices &s,
                                        const LocalInfo &vectorInfo,
                                        const Expr &initExpr,
                                        const LocalMap &localsIn);

// A `soa<T>` local owns its record when the initializer makes a fresh soa.
bool initializerMakesFreshSoa(const StatementServices &s,
                              const LocalInfo &soaInfo,
                              const Expr &initExpr,
                              const LocalMap &localsIn);

} // namespace primec::ir_lowerer
