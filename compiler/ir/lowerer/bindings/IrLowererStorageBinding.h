#pragma once

#include <optional>

#include "statements/IrLowererStatementServices.h"

namespace primec::ir_lowerer {

// A binding of uninitialized storage (`uninitialized<T>` as the declared type or the initializer): the local holds
// the storage a later `init` fills, a zero scalar, a struct's slots or the header of a sum. Returns no value when
// `stmt` binds no uninitialized storage, true when lowered and false with the error set on failure.
std::optional<bool> tryLowerUninitializedBinding(const StatementServices &s,
                                                 const Expr &stmt,
                                                 const Expr &init,
                                                 LocalMap &localsIn);

} // namespace primec::ir_lowerer
