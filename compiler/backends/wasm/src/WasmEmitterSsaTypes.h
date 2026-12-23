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
// not know (an address-taken local, which the structurer rejects); the caller emits the function to infer instead.
bool inferStructuredLocalTypes(const WasmStructuredFunction &structured,
                               WasmLocalLayout &layout,
                               const std::vector<WasmFunctionType> &functionTypes,
                               const WasmRuntimeContext &runtime,
                               const std::string &functionName,
                               std::string &error,
                               bool &supported);

// Computes the wasm type of every SSA value in a structured function given the finalized `localTypes` (from
// `inferWasmLocalTypes`), without using `SsaPsirLayout::valueSlot`. Entry parameters take `localTypes[k]`, non-entry
// block parameters take the merged type of all incoming edge arguments, and instruction results take the exact result
// type of their defining instruction.
bool computeStructuredValueTypes(const SsaFunction &function,
                                 const std::vector<uint8_t> &localTypes,
                                 const std::vector<WasmFunctionType> &functionTypes,
                                 const WasmRuntimeContext &runtime,
                                 const std::string &functionName,
                                 std::vector<uint8_t> &valueTypes,
                                 std::string &error);

// Resolves the operand types and result type of a `CallHost` SSA instruction (float text, native text, or
// `__pstext_stat`). When `wanted` is non-null, it is populated with the required wasm operand types.
bool wasmCallHostTypeInfo(const SsaInstruction &instruction,
                          const WasmRuntimeContext &runtime,
                          const std::string &functionName,
                          uint8_t &result,
                          bool &hasResult,
                          std::vector<uint8_t> *wanted,
                          std::string &error);

// Returns a bitmask indexed by block id indicating which blocks are reachable from entry block 0.
std::vector<bool> computeSsaReachableBlocks(const SsaFunction &function);

} // namespace primec
