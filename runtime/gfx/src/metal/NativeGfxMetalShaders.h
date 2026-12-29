#pragma once

#include "primec/gfx/NativeGfx.h"

#import <Metal/Metal.h>

#include <cstdint>

namespace primec::gfx::metal {

struct CustomMetalPipeline {
  bool valid = false;
  int32_t primitiveKind = PS_GFX_PRIMITIVE_TRIANGLES;
  uint32_t vertexBytes = 0;
  uint32_t uniformBytes = 0;
  id<MTLRenderPipelineState> state = nil;
  id<MTLDepthStencilState> depthState = nil;
};

CustomMetalPipeline compileCustomMetalPipeline(id<MTLDevice> device,
                                               const PsGfxShaderDesc *vertDesc,
                                               const PsGfxShaderDesc *fragDesc,
                                               int32_t primitiveKind,
                                               NSUInteger sampleCount,
                                               bool depthTest,
                                               bool depthWrite,
                                               int32_t blendMode);

} // namespace primec::gfx::metal
