#pragma once

#include <cstdint>
#include <optional>

#include "inline/IrLowererInlineCallContext.h"

namespace primec::ir_lowerer {

// Decides whether the call of a definition with a real-call shape is a real call: the first call of one reserves
// it (its body is lowered once, after the entry), and a library or indirect definition that is not a real call is
// an error. `addressAbiCallImm` is the call immediate of the address ABI (the VM and the optimizing C++
// emitters), whose call site binds the parameters as an inlined call would.
bool prepareRealCall(const InlineCallContext &context, std::optional<uint64_t> &addressAbiCallImm);

// The call of a reserved definition under the scalar ABI (the other targets): every argument is evaluated into a
// temporary, then pushed in parameter order. nullopt when the call is not a scalar-ABI real call.
std::optional<bool> tryEmitScalarAbiRealCall(const InlineCallContext &context,
                                             const std::optional<uint64_t> &addressAbiCallImm);

} // namespace primec::ir_lowerer
