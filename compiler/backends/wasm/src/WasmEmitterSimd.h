#pragma once

#include "primec/ir/ssa/SsaModule.h"

#include <cstdint>
#include <string>
#include <vector>

namespace primec {

bool validateWasmSimdAbi(const SsaModule &ssaModule, std::string &error);

bool emitWasmSimdSsaModule(const SsaModule &ssaModule,
                           bool browserProfile,
                           std::vector<uint8_t> &out,
                           std::string &error);

} // namespace primec
