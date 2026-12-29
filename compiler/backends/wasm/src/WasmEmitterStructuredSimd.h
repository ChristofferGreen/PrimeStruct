#pragma once

#include "WasmEmitterInternal.h"

#include "primec/ir/ssa/SsaModule.h"

#include <functional>
#include <string>
#include <vector>

namespace primec {

bool isWasmSimdOpcode(IrOpcode op);

bool getStructuredSimdWantedTypes(const SsaInstruction &inst,
                                  std::vector<uint8_t> &wanted,
                                  uint8_t &result,
                                  std::string &error);

bool emitStructuredSimdOp(const SsaInstruction &inst,
                            const WasmRuntimeContext &runtime,
                            const std::string &functionName,
                            const std::function<uint32_t(uint8_t)> &acquireScratch,
                            const std::function<void()> &resetPeephole,
                            std::vector<uint8_t> &out,
                            std::string &error);

} // namespace primec
