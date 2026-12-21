#pragma once

#include "WasmEmitterInternal.h"
#include "WasmEmitterStructured.h"

#include <string>
#include <vector>

namespace primec {

// The inference pass of one structured function, read from its SsaFunction instead of by emitting the function: what
// a dry run of the emitter does to `layout` (the types of the IR locals widen to what is stored in them, the parameter
// types a call passes are recorded in `layout.typeState.observedParams`, `layout.typeState.changed` says whether
// anything widened) is done by walking the values of the function and the wasm type each one has where it is read.
//
// `supported` is false, and nothing is changed, when the function has an instruction whose type effect the pass does
// not know (a host call, the opcodes of a function with a frame); the caller emits the function to infer instead.
bool inferStructuredLocalTypes(const WasmStructuredFunction &structured,
                               WasmLocalLayout &layout,
                               const std::vector<WasmFunctionType> &functionTypes,
                               const WasmRuntimeContext &runtime,
                               const std::string &functionName,
                               std::string &error,
                               bool &supported);

} // namespace primec
