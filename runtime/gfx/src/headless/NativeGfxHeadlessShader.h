#pragma once

#include "primec/gfx/NativeGfx.h"

#include <cstdint>
#include <vector>

namespace primec::gfx::headless {

struct CustomTextureView {
  int32_t width = 0;
  int32_t height = 0;
  const uint8_t *rgba = nullptr;
};

using TextureLookupFn = bool (*)(const void *lookupCtx, int32_t texToken, CustomTextureView &out);

struct CustomDrawTarget {
  int32_t width = 0;
  int32_t height = 0;
  uint8_t *color = nullptr;
  float *depth = nullptr;
  bool depthTest = true;
  bool depthWrite = true;
  int32_t blendMode = PS_GFX_BLEND_ALPHA;
  int32_t primitiveKind = PS_GFX_PRIMITIVE_TRIANGLES;
  int32_t boundTex0 = 0;
  const PsGfxShaderDesc *vertDesc = nullptr;
  const PsGfxShaderDesc *fragDesc = nullptr;
  const uint8_t *vertexBytes = nullptr;
  size_t vertexByteLen = 0;
  size_t vertexStride = 0;
  const uint8_t *uniformBytes = nullptr;
  size_t uniformByteLen = 0;
  TextureLookupFn lookupTex = nullptr;
  const void *lookupCtx = nullptr;
};

void drawCustomShaderMesh(const CustomDrawTarget &target);

} // namespace primec::gfx::headless
