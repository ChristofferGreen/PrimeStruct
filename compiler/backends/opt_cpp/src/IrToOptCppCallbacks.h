#pragma once

#include <sstream>
#include <string>
#include <vector>

#include "primec/ir/Ir.h"
#include "primec/ir/ssa/SsaModule.h"

namespace primec::optcpp {

// The distinct C callback signatures the foreign imports of `module` name: a parameter pointee `^r,p0,p1` is a function
// pointer whose C return kind is `r` and whose parameter kinds are `p0`, `p1` (each an `IrForeignValueKind` number).
std::vector<std::string> callbackSignatures(const std::vector<IrForeignImport> &imports);

// The C++ function that turns a function address (an `IrOpcode::FunctionAddress` value) into the C function pointer of
// signature number `id` in `callbackSignatures`.
std::string callbackPointerSymbol(size_t id);

// The trampolines of every callback signature: for each function of the module with as many parameters as the
// signature, a C function that calls it with the C arguments widened to slots, and the switch behind
// `callbackPointerSymbol`. A module without callbacks gets nothing.
void emitCallbackRuntime(std::ostringstream &source, const SsaModule &module);

} // namespace primec::optcpp
