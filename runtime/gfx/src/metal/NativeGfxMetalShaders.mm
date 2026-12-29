#include "NativeGfxMetalShaders.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <string>

namespace primec::gfx::metal {
namespace {

id<MTLLibrary> compileOrGetLibrary(id<MTLDevice> device, const char *mslSource) {
  static std::map<std::string, id<MTLLibrary>> cache;
  const std::string key(mslSource != nullptr ? mslSource : "");
  auto it = cache.find(key);
  if (it != cache.end()) {
    return it->second;
  }
  NSError *err = nil;
  NSString *src = [NSString stringWithUTF8String:key.c_str()];
  id<MTLLibrary> lib = [device newLibraryWithSource:src options:nil error:&err];
  if (lib == nil) {
    std::fprintf(stderr,
                 "[PrimeStruct gfx] Custom MSL compile failed: %s\n",
                 err != nil ? err.localizedDescription.UTF8String : "unknown error");
    return nil;
  }
  cache.emplace(key, lib);
  return lib;
}

} // namespace

CustomMetalPipeline compileCustomMetalPipeline(id<MTLDevice> device,
                                               const PsGfxShaderDesc *vertDesc,
                                               const PsGfxShaderDesc *fragDesc,
                                               int32_t primitiveKind,
                                               NSUInteger sampleCount,
                                               bool depthTest,
                                               bool depthWrite,
                                               int32_t blendMode) {
  CustomMetalPipeline out;
  if (device == nil || vertDesc == nullptr || fragDesc == nullptr ||
      vertDesc->stage != PS_GFX_SHADER_VERTEX || fragDesc->stage != PS_GFX_SHADER_FRAGMENT ||
      vertDesc->mslSource == nullptr || fragDesc->mslSource == nullptr ||
      vertDesc->varyingFloats < 4 || vertDesc->varyingFloats != fragDesc->varyingFloats ||
      vertDesc->vertexBytes == 0) {
    return out;
  }
  id<MTLLibrary> vLib = compileOrGetLibrary(device, vertDesc->mslSource);
  id<MTLLibrary> fLib = compileOrGetLibrary(device, fragDesc->mslSource);
  if (vLib == nil || fLib == nil) {
    return out;
  }
  NSString *vEntry = [NSString
      stringWithUTF8String:vertDesc->entryName != nullptr ? vertDesc->entryName : "ps_vertex_main"];
  NSString *fEntry =
      [NSString stringWithUTF8String:fragDesc->entryName != nullptr ? fragDesc->entryName
                                                                    : "ps_fragment_main"];
  id<MTLFunction> vFn = [vLib newFunctionWithName:vEntry];
  id<MTLFunction> fFn = [fLib newFunctionWithName:fEntry];
  if (vFn == nil || fFn == nil) {
    std::fprintf(stderr, "[PrimeStruct gfx] Custom MSL entry point missing\n");
    return out;
  }
  MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
  desc.vertexFunction = vFn;
  desc.fragmentFunction = fFn;
  desc.colorAttachments[0].pixelFormat = MTLPixelFormatBGRA8Unorm;
  if (blendMode == PS_GFX_BLEND_ALPHA) {
    desc.colorAttachments[0].blendingEnabled = YES;
    desc.colorAttachments[0].sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
    desc.colorAttachments[0].destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
    desc.colorAttachments[0].sourceAlphaBlendFactor = MTLBlendFactorOne;
    desc.colorAttachments[0].destinationAlphaBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
  } else {
    desc.colorAttachments[0].blendingEnabled = NO;
  }
  desc.depthAttachmentPixelFormat = MTLPixelFormatDepth32Float;
  desc.rasterSampleCount = sampleCount;
  NSError *err = nil;
  id<MTLRenderPipelineState> pso = [device newRenderPipelineStateWithDescriptor:desc error:&err];
  if (pso == nil) {
    std::fprintf(stderr,
                 "[PrimeStruct gfx] Custom pipeline creation failed: %s\n",
                 err != nil ? err.localizedDescription.UTF8String : "unknown error");
    return out;
  }
  MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
  dsd.depthCompareFunction = depthTest ? MTLCompareFunctionLessEqual : MTLCompareFunctionAlways;
  dsd.depthWriteEnabled = depthWrite ? YES : NO;

  out.valid = true;
  out.primitiveKind = primitiveKind;
  out.vertexBytes = vertDesc->vertexBytes;
  out.uniformBytes = std::max(vertDesc->uniformBytes, fragDesc->uniformBytes);
  out.state = pso;
  out.depthState = [device newDepthStencilStateWithDescriptor:dsd];
  return out;
}

} // namespace primec::gfx::metal
