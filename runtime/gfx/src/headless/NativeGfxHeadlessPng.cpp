#include "NativeGfxHeadlessPng.h"

#ifdef PRIMESTRUCT_GFX_HAS_ZLIB
#include <zlib.h>
#endif

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace primec::gfx::headless {

bool decodeRgbaPngFile(const char *path, int32_t &outW, int32_t &outH, std::vector<uint8_t> &outRgba) {
#ifndef PRIMESTRUCT_GFX_HAS_ZLIB
  (void)path;
  (void)outW;
  (void)outH;
  (void)outRgba;
  return false;
#else
  if (path == nullptr || path[0] == '\0') {
    return false;
  }
  FILE *f = std::fopen(path, "rb");
  if (f == nullptr) {
    return false;
  }
  std::fseek(f, 0, SEEK_END);
  const long sz = std::ftell(f);
  std::fseek(f, 0, SEEK_SET);
  if (sz < 33 || sz > 64 * 1024 * 1024) {
    std::fclose(f);
    return false;
  }
  std::vector<uint8_t> data(static_cast<size_t>(sz));
  if (std::fread(data.data(), 1, data.size(), f) != data.size()) {
    std::fclose(f);
    return false;
  }
  std::fclose(f);

  static const uint8_t kSig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
  if (std::memcmp(data.data(), kSig, 8) != 0) {
    return false;
  }
  auto be32 = [&](size_t off) -> uint32_t {
    return (static_cast<uint32_t>(data[off]) << 24) |
           (static_cast<uint32_t>(data[off + 1]) << 16) |
           (static_cast<uint32_t>(data[off + 2]) << 8) |
           static_cast<uint32_t>(data[off + 3]);
  };

  uint32_t w = 0;
  uint32_t h = 0;
  uint8_t bd = 0;
  uint8_t ct = 0;
  uint8_t interlace = 0;
  std::vector<uint8_t> idat;
  size_t pos = 8;
  while (pos + 12 <= data.size()) {
    const uint32_t len = be32(pos);
    const uint8_t *t = &data[pos + 4];
    if (pos + 12 + len > data.size()) {
      break;
    }
    if (std::memcmp(t, "IHDR", 4) == 0 && len >= 13) {
      w = be32(pos + 8);
      h = be32(pos + 12);
      bd = data[pos + 16];
      ct = data[pos + 17];
      interlace = data[pos + 20];
    } else if (std::memcmp(t, "IDAT", 4) == 0) {
      idat.insert(idat.end(),
                  data.begin() + static_cast<ptrdiff_t>(pos + 8),
                  data.begin() + static_cast<ptrdiff_t>(pos + 8 + len));
    } else if (std::memcmp(t, "IEND", 4) == 0) {
      break;
    }
    pos += 12 + len;
  }
  if (w == 0 || h == 0 || w > 8192 || h > 8192 || bd != 8 ||
      (ct != 2 && ct != 6) || interlace != 0 || idat.empty()) {
    return false;
  }
  const size_t bpp = (ct == 6) ? 4u : 3u;
  const size_t stride = static_cast<size_t>(w) * bpp;
  const size_t rawLen = static_cast<size_t>(h) * (1u + stride);
  std::vector<uint8_t> raw(rawLen);
  uLongf destLen = static_cast<uLongf>(rawLen);
  if (uncompress(raw.data(), &destLen, idat.data(), static_cast<uLong>(idat.size())) != Z_OK ||
      destLen != rawLen) {
    return false;
  }
  std::vector<uint8_t> prev(stride, 0);
  std::vector<uint8_t> cur(stride, 0);
  outRgba.resize(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u);
  for (uint32_t y = 0; y < h; ++y) {
    const uint8_t *src = &raw[static_cast<size_t>(y) * (1u + stride)];
    const uint8_t ftype = src[0];
    std::memcpy(cur.data(), src + 1, stride);
    if (ftype == 1) {
      for (size_t i = bpp; i < stride; ++i) {
        cur[i] = static_cast<uint8_t>(cur[i] + cur[i - bpp]);
      }
    } else if (ftype == 2) {
      for (size_t i = 0; i < stride; ++i) {
        cur[i] = static_cast<uint8_t>(cur[i] + prev[i]);
      }
    } else if (ftype == 3) {
      for (size_t i = 0; i < stride; ++i) {
        const int a = (i >= bpp) ? cur[i - bpp] : 0;
        cur[i] = static_cast<uint8_t>(cur[i] + ((a + prev[i]) >> 1));
      }
    } else if (ftype == 4) {
      for (size_t i = 0; i < stride; ++i) {
        const int a = (i >= bpp) ? cur[i - bpp] : 0;
        const int b = prev[i];
        const int c = (i >= bpp) ? prev[i - bpp] : 0;
        const int p = a + b - c;
        const int pa = std::abs(p - a);
        const int pb = std::abs(p - b);
        const int pc = std::abs(p - c);
        const int pr = (pa <= pb && pa <= pc) ? a : ((pb <= pc) ? b : c);
        cur[i] = static_cast<uint8_t>(cur[i] + pr);
      }
    } else if (ftype != 0) {
      return false;
    }
    for (uint32_t x = 0; x < w; ++x) {
      const size_t dp = (static_cast<size_t>(y) * static_cast<size_t>(w) + x) * 4u;
      outRgba[dp + 0] = cur[x * bpp + 0];
      outRgba[dp + 1] = cur[x * bpp + 1];
      outRgba[dp + 2] = cur[x * bpp + 2];
      outRgba[dp + 3] = (bpp == 4u) ? cur[x * bpp + 3] : 255;
    }
    prev.swap(cur);
  }
  outW = static_cast<int32_t>(w);
  outH = static_cast<int32_t>(h);
  return true;
#endif
}

} // namespace primec::gfx::headless
