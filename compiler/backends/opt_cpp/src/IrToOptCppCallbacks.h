#pragma once

#include <sstream>
#include <string>
#include <vector>

#include "primec/ir/ForeignCallCode.h"
#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

using primec::callbackSignatures;

// The C++ function that turns a function address (an `IrOpcode::FunctionAddress` value) into the C function pointer of
// signature number `id` in `callbackSignatures`.
std::string callbackPointerSymbol(size_t id);

// The extern declarations needed by sharded function units that call `callbackPointerSymbol`.
void emitCallbackDeclarations(std::ostringstream &source, const SsaModule &module);

// The trampolines of every callback signature: for each function of the module with as many parameters as the
// signature, a C function that calls it with the C arguments widened to slots, and the switch behind
// `callbackPointerSymbol`. A module without callbacks gets nothing.
void emitCallbackRuntime(std::ostringstream &source, const SsaModule &module);

} // namespace primec::optcpp
