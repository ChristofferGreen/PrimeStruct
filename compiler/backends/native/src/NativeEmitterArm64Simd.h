#pragma once

#include "primec/ir/ssa/SsaModule.h"

#include <cstddef>
#include <string>
#include <vector>

namespace primec::native_emitter {

class Arm64Emitter;

bool arm64FunctionUsesSimd(const SsaFunction &function);

bool validateArm64SimdAbi(const SsaModule &ssa, std::string &error);

bool emitArm64SimdFunction(Arm64Emitter &emitter,
                           const SsaFunction &function,
                           bool isEntryFunction,
                           std::string &error);

bool tryEmitArm64SimdFunction(Arm64Emitter &emitter,
                              const SsaModule *ssa,
                              size_t functionIndex,
                              size_t psirInstCount,
                              bool isEntryFunction,
                              std::vector<size_t> &instOffsetsOut,
                              bool &handled,
                              std::string &error);

} // namespace primec::native_emitter
