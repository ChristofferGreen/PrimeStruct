#pragma once

// Assignment to a local that holds the address of a struct record: a struct value local, a struct `Reference`
// local and a `soa<T>` local (whose record is the stdlib soa record). The new value is copied (a place) or taken
// over (a temporary) into the record; with an owning local the value it held is destroyed first
// (docs/spec/value-lifecycle.md, Copies).

#include <cstdint>
#include "core/IrLowererHirExprView.h"
#include <string>

#include "operators/IrLowererOperatorConversionsAndCallsInternal.h"

namespace primec::ir_lowerer {

// Emits `assign(local, rhsExpr)` for a local whose slot `recordAddressLocal` holds the address of a `structPath`
// record and leaves that address on the stack. `destDropFlagLocal` is the local's drop flag (-1 when it does not own
// the record). With `requireMatchingStruct` a right-hand side of another struct type is an error.
bool emitAssignToRecordLocal(ConversionsAndCallsOperatorContext &context,
                             int32_t recordAddressLocal,
                             const std::string &structPath,
                             const HirExprView &rhsExpr,
                             int32_t destDropFlagLocal,
                             bool requireMatchingStruct);

} // namespace primec::ir_lowerer
