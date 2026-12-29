#include "NativeGfxHeadlessShader.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace primec::gfx::headless {
namespace {

inline float clampf(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

inline uint8_t toU8(float c) {
  return static_cast<uint8_t>(std::lround(clampf(c, 0.0f, 1.0f) * 255.0f));
}

struct SamplerCtx {
  TextureLookupFn lookup = nullptr;
  const void *lookupCtx = nullptr;
};

void sampleTextureCallback(
    const void *rawCtx, int32_t texToken, float u, float v, float rgbaOut[4]) {
  rgbaOut[0] = 1.0f;
  rgbaOut[1] = 1.0f;
  rgbaOut[2] = 1.0f;
  rgbaOut[3] = 1.0f;
  if (rawCtx == nullptr || texToken <= 0) {
    return;
  }
  const auto *ctx = static_cast<const SamplerCtx *>(rawCtx);
  if (ctx->lookup == nullptr) {
    return;
  }
  CustomTextureView tex{};
  if (!ctx->lookup(ctx->lookupCtx, texToken, tex) || tex.width <= 0 || tex.height <= 0 ||
      tex.rgba == nullptr) {
    return;
  }
  float tu = u - std::floor(u);
  float tv = v - std::floor(v);
  const int32_t tx = std::clamp(static_cast<int32_t>(tu * tex.width), 0, tex.width - 1);
  const int32_t ty = std::clamp(static_cast<int32_t>(tv * tex.height), 0, tex.height - 1);
  const size_t tp =
      (static_cast<size_t>(ty) * static_cast<size_t>(tex.width) + static_cast<size_t>(tx)) * 4u;
  rgbaOut[0] = tex.rgba[tp + 0] / 255.0f;
  rgbaOut[1] = tex.rgba[tp + 1] / 255.0f;
  rgbaOut[2] = tex.rgba[tp + 2] / 255.0f;
  rgbaOut[3] = tex.rgba[tp + 3] / 255.0f;
}

void writePixel(
    const CustomDrawTarget &target, int32_t x, int32_t y, float z, const float rgba[4]) {
  if (x < 0 || y < 0 || x >= target.width || y >= target.height || z < 0.0f || z > 1.0f) {
    return;
  }
  const size_t idx =
      static_cast<size_t>(y) * static_cast<size_t>(target.width) + static_cast<size_t>(x);
  if (target.depthTest && z > target.depth[idx]) {
    return;
  }
  if (target.depthWrite) {
    target.depth[idx] = z;
  }
  const size_t p = idx * 4u;
  if (target.blendMode == PS_GFX_BLEND_OPAQUE) {
    target.color[p + 0] = toU8(rgba[0]);
    target.color[p + 1] = toU8(rgba[1]);
    target.color[p + 2] = toU8(rgba[2]);
    target.color[p + 3] = 255;
    return;
  }
  const float sa = clampf(rgba[3], 0.0f, 1.0f);
  if (sa <= 0.0f) {
    return;
  }
  const float dr = target.color[p + 0] / 255.0f;
  const float dg = target.color[p + 1] / 255.0f;
  const float db = target.color[p + 2] / 255.0f;
  const float da = target.color[p + 3] / 255.0f;
  target.color[p + 0] = toU8(rgba[0] * sa + dr * (1.0f - sa));
  target.color[p + 1] = toU8(rgba[1] * sa + dg * (1.0f - sa));
  target.color[p + 2] = toU8(rgba[2] * sa + db * (1.0f - sa));
  target.color[p + 3] = toU8(sa + da * (1.0f - sa));
}

void rasterTriangle(const CustomDrawTarget &target,
                    const float *v0,
                    const float *v1,
                    const float *v2,
                    uint32_t varyCount,
                    const void *uniformPtr,
                    const SamplerCtx &samplerCtx,
                    std::vector<float> &interp) {
  const float w0 = v0[3];
  const float w1 = v1[3];
  const float w2 = v2[3];
  if (w0 <= 1e-5f || w1 <= 1e-5f || w2 <= 1e-5f) {
    return;
  }
  const float iw0 = 1.0f / w0;
  const float iw1 = 1.0f / w1;
  const float iw2 = 1.0f / w2;
  const float x0 = (v0[0] * iw0 * 0.5f + 0.5f) * static_cast<float>(target.width);
  const float y0 = (0.5f - v0[1] * iw0 * 0.5f) * static_cast<float>(target.height);
  const float z0 = v0[2] * iw0;
  const float x1 = (v1[0] * iw1 * 0.5f + 0.5f) * static_cast<float>(target.width);
  const float y1 = (0.5f - v1[1] * iw1 * 0.5f) * static_cast<float>(target.height);
  const float z1 = v1[2] * iw1;
  const float x2 = (v2[0] * iw2 * 0.5f + 0.5f) * static_cast<float>(target.width);
  const float y2 = (0.5f - v2[1] * iw2 * 0.5f) * static_cast<float>(target.height);
  const float z2 = v2[2] * iw2;

  const float area = (x1 - x0) * (y2 - y0) - (y1 - y0) * (x2 - x0);
  if (std::fabs(area) < 1e-5f) {
    return;
  }
  const float invArea = 1.0f / area;

  const int32_t minX = std::max(0, static_cast<int32_t>(std::floor(std::min({x0, x1, x2}))));
  const int32_t maxX =
      std::min(target.width - 1, static_cast<int32_t>(std::ceil(std::max({x0, x1, x2}))));
  const int32_t minY = std::max(0, static_cast<int32_t>(std::floor(std::min({y0, y1, y2}))));
  const int32_t maxY =
      std::min(target.height - 1, static_cast<int32_t>(std::ceil(std::max({y0, y1, y2}))));

  for (int32_t y = minY; y <= maxY; ++y) {
    const float py = static_cast<float>(y) + 0.5f;
    for (int32_t x = minX; x <= maxX; ++x) {
      const float px = static_cast<float>(x) + 0.5f;
      const float b0 = ((x1 - px) * (y2 - py) - (y1 - py) * (x2 - px)) * invArea;
      const float b1 = ((x2 - px) * (y0 - py) - (y2 - py) * (x0 - px)) * invArea;
      const float b2 = 1.0f - b0 - b1;
      if (b0 < -1e-5f || b1 < -1e-5f || b2 < -1e-5f) {
        continue;
      }
      const float z = b0 * z0 + b1 * z1 + b2 * z2;
      if (z < 0.0f || z > 1.0f) {
        continue;
      }
      const size_t idx =
          static_cast<size_t>(y) * static_cast<size_t>(target.width) + static_cast<size_t>(x);
      if (target.depthTest && z > target.depth[idx]) {
        continue;
      }
      const float pw = b0 * iw0 + b1 * iw1 + b2 * iw2;
      if (pw <= 1e-8f) {
        continue;
      }
      const float invPw = 1.0f / pw;
      const float k0 = b0 * iw0 * invPw;
      const float k1 = b1 * iw1 * invPw;
      const float k2 = b2 * iw2 * invPw;

      interp[0] = px;
      interp[1] = py;
      interp[2] = z;
      interp[3] = pw;
      for (uint32_t k = 4; k < varyCount; ++k) {
        interp[k] = k0 * v0[k] + k1 * v1[k] + k2 * v2[k];
      }
      float rgba[4] = {0.0f, 0.0f, 0.0f, 1.0f};
      target.fragDesc->cpuFragment(
          interp.data(), uniformPtr, target.boundTex0, &sampleTextureCallback, &samplerCtx, rgba);
      writePixel(target, x, y, z, rgba);
    }
  }
}

void rasterLine(const CustomDrawTarget &target,
                const float *v0,
                const float *v1,
                uint32_t varyCount,
                const void *uniformPtr,
                const SamplerCtx &samplerCtx,
                std::vector<float> &interp) {
  if (v0[3] <= 1e-5f || v1[3] <= 1e-5f) {
    return;
  }
  const float iw0 = 1.0f / v0[3];
  const float iw1 = 1.0f / v1[3];
  const float x0 = (v0[0] * iw0 * 0.5f + 0.5f) * static_cast<float>(target.width);
  const float y0 = (0.5f - v0[1] * iw0 * 0.5f) * static_cast<float>(target.height);
  const float z0 = v0[2] * iw0;
  const float x1 = (v1[0] * iw1 * 0.5f + 0.5f) * static_cast<float>(target.width);
  const float y1 = (0.5f - v1[1] * iw1 * 0.5f) * static_cast<float>(target.height);
  const float z1 = v1[2] * iw1;
  const int steps =
      std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)))));
  for (int i = 0; i <= steps; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(steps);
    const float px = x0 + (x1 - x0) * t;
    const float py = y0 + (y1 - y0) * t;
    const float z = z0 + (z1 - z0) * t;
    interp[0] = px;
    interp[1] = py;
    interp[2] = z;
    interp[3] = (1.0f - t) * iw0 + t * iw1;
    for (uint32_t k = 4; k < varyCount; ++k) {
      interp[k] = v0[k] * (1.0f - t) + v1[k] * t;
    }
    float rgba[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    target.fragDesc->cpuFragment(
        interp.data(), uniformPtr, target.boundTex0, &sampleTextureCallback, &samplerCtx, rgba);
    writePixel(target,
               static_cast<int32_t>(std::floor(px)),
               static_cast<int32_t>(std::floor(py)),
               z,
               rgba);
  }
}

void rasterPoint(const CustomDrawTarget &target,
                 const float *v0,
                 uint32_t varyCount,
                 const void *uniformPtr,
                 const SamplerCtx &samplerCtx,
                 std::vector<float> &interp) {
  if (v0[3] <= 1e-5f) {
    return;
  }
  const float iw = 1.0f / v0[3];
  const float px = (v0[0] * iw * 0.5f + 0.5f) * static_cast<float>(target.width);
  const float py = (0.5f - v0[1] * iw * 0.5f) * static_cast<float>(target.height);
  const float z = v0[2] * iw;
  interp[0] = px;
  interp[1] = py;
  interp[2] = z;
  interp[3] = iw;
  for (uint32_t k = 4; k < varyCount; ++k) {
    interp[k] = v0[k];
  }
  float rgba[4] = {0.0f, 0.0f, 0.0f, 1.0f};
  target.fragDesc->cpuFragment(
      interp.data(), uniformPtr, target.boundTex0, &sampleTextureCallback, &samplerCtx, rgba);
  writePixel(
      target, static_cast<int32_t>(std::floor(px)), static_cast<int32_t>(std::floor(py)), z, rgba);
}

} // namespace

void drawCustomShaderMesh(const CustomDrawTarget &target) {
  if (target.vertDesc == nullptr || target.fragDesc == nullptr ||
      target.vertDesc->cpuVertex == nullptr || target.fragDesc->cpuFragment == nullptr ||
      target.vertexBytes == nullptr || target.vertexStride == 0 || target.color == nullptr ||
      target.depth == nullptr || target.width <= 0 || target.height <= 0) {
    return;
  }
  const uint32_t varyCount = target.vertDesc->varyingFloats;
  if (varyCount < 4 || target.fragDesc->varyingFloats != varyCount) {
    return;
  }
  const size_t vertCount = target.vertexByteLen / target.vertexStride;
  if (vertCount == 0) {
    return;
  }
  const size_t minUniforms = std::max(target.vertDesc->uniformBytes, target.fragDesc->uniformBytes);
  std::vector<uint8_t> uniformBuf(minUniforms, 0);
  if (target.uniformBytes != nullptr && target.uniformByteLen > 0) {
    const size_t copyLen = std::min(uniformBuf.size(), target.uniformByteLen);
    std::copy_n(target.uniformBytes, copyLen, uniformBuf.begin());
  }
  const void *uniformPtr = uniformBuf.empty() ? nullptr : uniformBuf.data();

  std::vector<float> clipBuf(vertCount * varyCount, 0.0f);
  for (size_t i = 0; i < vertCount; ++i) {
    target.vertDesc->cpuVertex(
        target.vertexBytes + i * target.vertexStride, uniformPtr, clipBuf.data() + i * varyCount);
  }

  SamplerCtx samplerCtx{target.lookupTex, target.lookupCtx};
  std::vector<float> interp(varyCount, 0.0f);
  if (target.primitiveKind == PS_GFX_PRIMITIVE_LINES) {
    for (size_t i = 0; i + 1 < vertCount; i += 2) {
      rasterLine(target,
                 clipBuf.data() + i * varyCount,
                 clipBuf.data() + (i + 1) * varyCount,
                 varyCount,
                 uniformPtr,
                 samplerCtx,
                 interp);
    }
  } else if (target.primitiveKind == PS_GFX_PRIMITIVE_POINTS) {
    for (size_t i = 0; i < vertCount; ++i) {
      rasterPoint(
          target, clipBuf.data() + i * varyCount, varyCount, uniformPtr, samplerCtx, interp);
    }
  } else {
    for (size_t i = 0; i + 2 < vertCount; i += 3) {
      rasterTriangle(target,
                     clipBuf.data() + i * varyCount,
                     clipBuf.data() + (i + 1) * varyCount,
                     clipBuf.data() + (i + 2) * varyCount,
                     varyCount,
                     uniformPtr,
                     samplerCtx,
                     interp);
    }
  }
}

} // namespace primec::gfx::headless
