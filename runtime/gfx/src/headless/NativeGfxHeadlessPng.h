#pragma once

#include <cstdint>
#include <vector>

namespace primec::gfx::headless {

bool decodeRgbaPngFile(const char *path, int32_t &outW, int32_t &outH, std::vector<uint8_t> &outRgba);

} // namespace primec::gfx::headless
