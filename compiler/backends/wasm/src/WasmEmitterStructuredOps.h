#pragma once

#include "WasmEmitterInternal.h"

#include "primec/ir/ssa/SsaModule.h"

#include <functional>
#include <string>
#include <vector>

namespace primec {

bool isStructuredPureConstant(IrOpcode op);
bool isStructuredPureOp(IrOpcode op);

bool getStructuredOpWantedTypes(const SsaInstruction &inst,
                                const WasmLocalLayout &layout,
                                const std::vector<WasmFunctionType> &functionTypes,
                                const WasmRuntimeContext &runtime,
                                const std::string &functionName,
                                std::vector<uint8_t> &wanted,
                                uint8_t &result,
                                std::string &error);

bool emitStructuredInstructionOp(const SsaInstruction &inst,
                                 const WasmLocalLayout &layout,
                                 const std::vector<WasmFunctionType> &functionTypes,
                                 const WasmRuntimeContext &runtime,
                                 const std::string &functionName,
                                 const std::function<uint32_t(uint8_t)> &acquireScratch,
                                 const std::function<void()> &releaseAllScratch,
                                 const std::function<void()> &resetPeephole,
                                 const std::function<void(uint32_t)> &emitLocalGet,
                                 const std::function<void(uint32_t)> &emitLocalSet,
                                 std::vector<uint8_t> &out,
                                 std::string &error);

} // namespace primec
