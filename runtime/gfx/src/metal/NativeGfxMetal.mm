#include "primec/gfx/NativeGfx.h"

#include "NativeGfxMetalBuiltinSource.h"
#include "NativeGfxMetalShaders.h"
#include "primec/ui/NativeUi.h"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <ImageIO/ImageIO.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <map>
#include <vector>

@interface PSGfxMetalView : NSView
@property(nonatomic, assign) CAMetalLayer *metalLayer;
@end

@implementation PSGfxMetalView
- (NSView *)hitTest:(NSPoint)point {
  (void)point;
  return nil; // Forward pointer events to the transparent canvas overlay.
}
@end

@interface PSGfxContainerView : NSView
@end

@implementation PSGfxContainerView
@end

namespace {

const char *const kMetalShaderSource = primec::gfx::metal::kBuiltinMetalShaderSource;

struct RowMat4 {
  float r0[4], r1[4], r2[4], r3[4];
};

struct FrameUniforms {
  RowMat4 viewProj;
  RowMat4 model;
  float eyePos[4];
  float lightDir[4];
  float viewport[4];
  float flags[4];
};

RowMat4 toRowMat4(const PsGfxMat4 &m) {
  RowMat4 r{};
  r.r0[0] = m.m00;
  r.r0[1] = m.m01;
  r.r0[2] = m.m02;
  r.r0[3] = m.m03;
  r.r1[0] = m.m10;
  r.r1[1] = m.m11;
  r.r1[2] = m.m12;
  r.r1[3] = m.m13;
  r.r2[0] = m.m20;
  r.r2[1] = m.m21;
  r.r2[2] = m.m22;
  r.r2[3] = m.m23;
  r.r3[0] = m.m30;
  r.r3[1] = m.m31;
  r.r3[2] = m.m32;
  r.r3[3] = m.m33;
  return r;
}

RowMat4 identityRowMat4() {
  RowMat4 r{};
  r.r0[0] = 1.0f;
  r.r1[1] = 1.0f;
  r.r2[2] = 1.0f;
  r.r3[3] = 1.0f;
  return r;
}

RowMat4 cameraViewProj(const PsGfxCamera &c) {
  RowMat4 r{};
  r.r0[0] = c.vp00;
  r.r0[1] = c.vp01;
  r.r0[2] = c.vp02;
  r.r0[3] = c.vp03;
  r.r1[0] = c.vp10;
  r.r1[1] = c.vp11;
  r.r1[2] = c.vp12;
  r.r1[3] = c.vp13;
  r.r2[0] = c.vp20;
  r.r2[1] = c.vp21;
  r.r2[2] = c.vp22;
  r.r2[3] = c.vp23;
  r.r3[0] = c.vp30;
  r.r3[1] = c.vp31;
  r.r3[2] = c.vp32;
  r.r3[3] = c.vp33;
  return r;
}

struct GpuMesh {
  int32_t vp = 0;
  std::vector<PsGfxMeshVertex> tris;
  std::vector<uint8_t> customVerts;
  size_t customStride = 0;
  std::vector<PsGfxLineSegment> lines;
  std::vector<PsGfxPointSprite> points;
  id<MTLBuffer> triBuf = nil;
  id<MTLBuffer> customBuf = nil;
  id<MTLBuffer> lineBuf = nil;
  id<MTLBuffer> pointBuf = nil;
};

struct GpuTexture {
  int32_t vp = 0;
  id<MTLTexture> tex = nil;
};

struct GpuPipeline {
  int32_t vp = 0;
  int32_t preset = PS_GFX_PRESET_SHADED;
  NSUInteger sampleCount = 1;
  bool depthTest = true;
  bool depthWrite = true;
  int32_t blendMode = PS_GFX_BLEND_ALPHA;
  id<MTLRenderPipelineState> triState = nil;
  id<MTLRenderPipelineState> lineState = nil;
  id<MTLRenderPipelineState> pointState = nil;
  id<MTLDepthStencilState> depthState = nil;
  primec::gfx::metal::CustomMetalPipeline custom;
};

struct MacVp {
  int32_t vpId = 0;
  uint64_t windowHandle = 0;
  uint64_t canvasHandle = 0;
  NSWindow *hostWindow = nil;
  NSView *canvasView = nil;
  PSGfxMetalView *metalView = nil;
  id<MTLDevice> device = nil;
  id<MTLCommandQueue> queue = nil;
  id<MTLLibrary> shaderLib = nil;
  id<MTLSamplerState> sampler = nil;
  id<MTLTexture> whiteTex = nil;
  id<MTLTexture> depthTex = nil;
  id<MTLTexture> msaaColorTex = nil;
  id<MTLTexture> lastDrawableTex = nil;
  NSUInteger maxSampleCount = 1;
  NSUInteger targetSampleCount = 1;
  uint32_t texW = 0;
  uint32_t texH = 0;
  uint32_t initW = 800;
  uint32_t initH = 600;

  PsGfxRect rect = {0.0f, 0.0f, 800.0f, 600.0f};
  float clearR = 0.14f, clearG = 0.16f, clearB = 0.19f, clearA = 1.0f;
  bool gridEnabled = true;
  int32_t gridPlane = 0;
  float gridExtent = 6.0f;
  float gridSpacing = 0.5f;
  bool gridDrawnThisFrame = false;

  PsGfxCamera activeCam{};
  id<CAMetalDrawable> activeDrawable = nil;
  id<MTLCommandBuffer> activeCmdBuf = nil;
  bool inFrame = false;
  uint32_t presentedFrames = 0;
};

struct GpuPass {
  int32_t vp = 0;
  int32_t activePipeline = 0;
  int32_t boundTex[8] = {};
  std::vector<uint8_t> uniforms;
  id<MTLRenderCommandEncoder> encoder = nil;
  NSUInteger sampleCount = 1;
};

struct MetalGfxState {
  int32_t nextVp = 1;
  int32_t nextMesh = 1;
  int32_t nextTex = 1;
  int32_t nextPipeline = 1;
  int32_t nextPass = 1;
  std::map<int32_t, MacVp *> vps;
  std::map<int32_t, GpuMesh> meshes;
  std::map<int32_t, GpuTexture> textures;
  std::map<int32_t, GpuPipeline> pipelines;
  std::map<int32_t, GpuPass> passes;
};

MetalGfxState &state() {
  static MetalGfxState s;
  return s;
}

MacVp *getVp(int32_t id) {
  auto it = state().vps.find(id);
  return it != state().vps.end() ? it->second : nullptr;
}

void ensureCanvasTransparency(MacVp *vp) {
  if (vp == nullptr || vp->canvasView == nil) {
    return;
  }
  vp->canvasView.wantsLayer = YES;
  if (vp->canvasView.layer != nil) {
    vp->canvasView.layer.opaque = NO;
    vp->canvasView.layer.backgroundColor = CGColorGetConstantColor(kCGColorClear);
  }
}

void applyMetalViewFrame(MacVp *vp) {
  if (vp == nullptr || vp->metalView == nil || vp->hostWindow == nil) {
    return;
  }
  NSView *parent = vp->metalView.superview;
  const CGFloat parentH = parent != nil ? parent.bounds.size.height : vp->rect.height;
  const CGFloat w = std::max(1.0f, vp->rect.width);
  const CGFloat h = std::max(1.0f, vp->rect.height);
  const CGFloat y = parentH - vp->rect.y - h;
  const NSRect frame = NSMakeRect(vp->rect.x, y, w, h);
  if (!NSEqualRects(vp->metalView.frame, frame)) {
    vp->metalView.frame = frame;
  }
  CGFloat scale = vp->hostWindow.backingScaleFactor;
  if (scale <= 0.0) {
    scale = 1.0;
  }
  CAMetalLayer *layer = vp->metalView.metalLayer;
  if (layer != nil) {
    if (layer.device == nil && vp->device != nil) {
      layer.device = vp->device;
    }
    const CGSize want = CGSizeMake(std::round(w * scale), std::round(h * scale));
    if (std::abs(layer.contentsScale - scale) > 1e-3 ||
        std::abs(layer.drawableSize.width - want.width) > 0.5 ||
        std::abs(layer.drawableSize.height - want.height) > 0.5) {
      layer.contentsScale = scale;
      layer.frame = vp->metalView.bounds;
      layer.drawableSize = want;
    }
  }
  ensureCanvasTransparency(vp);
}

bool ensureDeviceResources(MacVp *vp) {
  if (vp == nullptr || vp->device == nil) {
    return false;
  }
  if (vp->shaderLib != nil) {
    return true;
  }
  NSError *err = nil;
  NSString *src = [NSString stringWithUTF8String:kMetalShaderSource];
  vp->shaderLib = [vp->device newLibraryWithSource:src options:nil error:&err];
  if (vp->shaderLib == nil) {
    NSLog(@"[PrimeStruct gfx] Metal shader compile failed: %@", err);
    return false;
  }
  vp->maxSampleCount = [vp->device supportsTextureSampleCount:4] ? 4 : 1;

  MTLSamplerDescriptor *sd = [[MTLSamplerDescriptor alloc] init];
  sd.minFilter = MTLSamplerMinMagFilterLinear;
  sd.magFilter = MTLSamplerMinMagFilterLinear;
  sd.sAddressMode = MTLSamplerAddressModeRepeat;
  sd.tAddressMode = MTLSamplerAddressModeRepeat;
  vp->sampler = [vp->device newSamplerStateWithDescriptor:sd];

  MTLTextureDescriptor *wt =
      [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                         width:1
                                                        height:1
                                                     mipmapped:NO];
  vp->whiteTex = [vp->device newTextureWithDescriptor:wt];
  const uint8_t white[4] = {255, 255, 255, 255};
  [vp->whiteTex replaceRegion:MTLRegionMake2D(0, 0, 1, 1)
                  mipmapLevel:0
                    withBytes:white
                  bytesPerRow:4];
  return true;
}

void ensureRenderTargets(MacVp *vp, uint32_t w, uint32_t h, NSUInteger samples) {
  if (vp == nullptr || vp->device == nil || w == 0 || h == 0) {
    return;
  }
  if (vp->depthTex != nil && vp->texW == w && vp->texH == h && vp->targetSampleCount == samples) {
    return;
  }
  vp->depthTex = nil;
  vp->msaaColorTex = nil;

  MTLTextureDescriptor *dd =
      [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                         width:w
                                                        height:h
                                                     mipmapped:NO];
  dd.usage = MTLTextureUsageRenderTarget;
  dd.storageMode = MTLStorageModePrivate;
  if (samples > 1) {
    dd.textureType = MTLTextureType2DMultisample;
    dd.sampleCount = samples;
  }
  vp->depthTex = [vp->device newTextureWithDescriptor:dd];

  if (samples > 1) {
    MTLTextureDescriptor *cd =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                           width:w
                                                          height:h
                                                       mipmapped:NO];
    cd.textureType = MTLTextureType2DMultisample;
    cd.usage = MTLTextureUsageRenderTarget;
    cd.storageMode = MTLStorageModePrivate;
    cd.sampleCount = samples;
    vp->msaaColorTex = [vp->device newTextureWithDescriptor:cd];
  }
  vp->texW = w;
  vp->texH = h;
  vp->targetSampleCount = samples;
}

bool attachToWindowIfNeeded(MacVp *vp) {
  if (vp == nullptr) {
    return false;
  }
  if (vp->metalView != nil && vp->metalView.window != nil) {
    return true;
  }
  void *rawView = ps_ui_window_native_content_view(vp->windowHandle);
  if (rawView == nullptr) {
    return false;
  }
  NSView *content = (__bridge NSView *)rawView;
  NSWindow *win = content.window;
  if (win == nil) {
    return false;
  }
  NSView *canvas = content;
  NSView *container = content;
  if (![content isKindOfClass:[PSGfxContainerView class]]) {
    container = [[PSGfxContainerView alloc] initWithFrame:content.frame];
    container.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    container.wantsLayer = YES;
    win.contentView = container;
    content.frame = container.bounds;
    content.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    [container addSubview:content];
  } else if (content.subviews.count > 0) {
    for (NSView *sub in content.subviews) {
      if (![sub isKindOfClass:[PSGfxMetalView class]]) {
        canvas = sub;
        break;
      }
    }
  }

  CAMetalLayer *layer = [CAMetalLayer layer];
  layer.device = vp->device;
  layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
  layer.framebufferOnly = NO;
  layer.opaque = YES;
  layer.autoresizingMask = kCALayerWidthSizable | kCALayerHeightSizable;
  if ([layer respondsToSelector:@selector(setMaximumDrawableCount:)]) {
    layer.maximumDrawableCount = 3;
  }
  if ([layer respondsToSelector:@selector(setDisplaySyncEnabled:)]) {
    layer.displaySyncEnabled = NO;
  }

  PSGfxMetalView *mv = [[PSGfxMetalView alloc]
      initWithFrame:NSMakeRect(
                        0, 0, std::max(1.0f, vp->rect.width), std::max(1.0f, vp->rect.height))];
  mv.layer = layer;
  mv.wantsLayer = YES;
  mv.metalLayer = layer;
  [container addSubview:mv positioned:NSWindowBelow relativeTo:canvas];
  [win setOpaque:YES];
  [win makeFirstResponder:canvas];

  vp->hostWindow = win;
  vp->canvasView = canvas;
  vp->metalView = mv;
  ensureCanvasTransparency(vp);
  applyMetalViewFrame(vp);
  return true;
}

id<MTLRenderPipelineState> buildPipelineState(
    MacVp *vp, NSString *vertName, NSString *fragName, NSUInteger samples, int32_t blendMode) {
  MTLRenderPipelineDescriptor *desc = [[MTLRenderPipelineDescriptor alloc] init];
  desc.vertexFunction = [vp->shaderLib newFunctionWithName:vertName];
  desc.fragmentFunction = [vp->shaderLib newFunctionWithName:fragName];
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
  desc.rasterSampleCount = samples;
  NSError *err = nil;
  id<MTLRenderPipelineState> pso = [vp->device newRenderPipelineStateWithDescriptor:desc
                                                                              error:&err];
  if (pso == nil) {
    NSLog(@"[PrimeStruct gfx] Pipeline (%@, %@) failed: %@", vertName, fragName, err);
  }
  return pso;
}

FrameUniforms
makeFrameUniforms(const MacVp *vp, const RowMat4 &model, bool useTex, float debugAlpha) {
  FrameUniforms u{};
  u.viewProj = cameraViewProj(vp->activeCam);
  u.model = model;
  u.eyePos[0] = vp->activeCam.eyeX;
  u.eyePos[1] = vp->activeCam.eyeY;
  u.eyePos[2] = vp->activeCam.eyeZ;
  u.eyePos[3] = 1.0f;
  u.lightDir[0] = vp->activeCam.lightDirX;
  u.lightDir[1] = vp->activeCam.lightDirY;
  u.lightDir[2] = vp->activeCam.lightDirZ;
  u.lightDir[3] = 0.0f;
  CGFloat scale = (vp->hostWindow != nil && vp->hostWindow.backingScaleFactor > 0.0)
                      ? vp->hostWindow.backingScaleFactor
                      : 1.0;
  u.viewport[0] = static_cast<float>(vp->texW);
  u.viewport[1] = static_cast<float>(vp->texH);
  u.viewport[2] = static_cast<float>(scale);
  u.viewport[3] = 0.0f;
  u.flags[0] = useTex ? 1.0f : 0.0f;
  u.flags[1] = debugAlpha;
  return u;
}

void drawGridLines(MacVp *vp,
                   id<MTLRenderCommandEncoder> enc,
                   id<MTLRenderPipelineState> lineState,
                   id<MTLDepthStencilState> depthState) {
  if (!vp->gridEnabled || vp->gridSpacing <= 1e-4f || vp->gridExtent <= 0.0f || lineState == nil) {
    return;
  }
  std::vector<PsGfxLineSegment> segs;
  const int steps = static_cast<int>(std::floor(vp->gridExtent / vp->gridSpacing));
  const float ext = static_cast<float>(steps) * vp->gridSpacing;
  auto pt = [&](float a, float b, float &x, float &y, float &z) {
    if (vp->gridPlane == 1) {
      x = a;
      y = b;
      z = 0.0f;
    } else if (vp->gridPlane == 2) {
      x = 0.0f;
      y = a;
      z = b;
    } else {
      x = a;
      y = 0.0f;
      z = b;
    }
  };
  for (int i = -steps; i <= steps; ++i) {
    const float p = static_cast<float>(i) * vp->gridSpacing;
    PsGfxLineSegment s1{}, s2{};
    pt(p, -ext, s1.ax, s1.ay, s1.az);
    pt(p, ext, s1.bx, s1.by, s1.bz);
    pt(-ext, p, s2.ax, s2.ay, s2.az);
    pt(ext, p, s2.bx, s2.by, s2.bz);
    if (i == 0) {
      s1.r = 0.55f;
      s1.g = 0.28f;
      s1.b = 0.28f;
      s1.a = 0.9f;
      s1.width = 1.5f;
      s2.r = 0.28f;
      s2.g = 0.42f;
      s2.b = 0.62f;
      s2.a = 0.9f;
      s2.width = 1.5f;
    } else if (i % 4 == 0) {
      s1.r = s2.r = 0.30f;
      s1.g = s2.g = 0.33f;
      s1.b = s2.b = 0.38f;
      s1.a = s2.a = 0.75f;
      s1.width = 1.0f;
    } else {
      s1.r = s2.r = 0.22f;
      s1.g = s2.g = 0.24f;
      s1.b = s2.b = 0.28f;
      s1.a = s2.a = 0.55f;
      s1.width = 0.75f;
    }
    segs.push_back(s1);
    segs.push_back(s2);
  }
  if (segs.empty()) {
    return;
  }
  FrameUniforms u = makeFrameUniforms(vp, identityRowMat4(), false, 1.0f);
  [enc setRenderPipelineState:lineState];
  if (depthState != nil) {
    [enc setDepthStencilState:depthState];
  }
  [enc setVertexBytes:segs.data() length:segs.size() * sizeof(PsGfxLineSegment) atIndex:0];
  [enc setVertexBytes:&u length:sizeof(FrameUniforms) atIndex:1];
  [enc drawPrimitives:MTLPrimitiveTypeTriangle
          vertexStart:0
          vertexCount:6
        instanceCount:segs.size()];
}

NSUInteger clampSampleCount(const MacVp *vp, int32_t requested) {
  if (vp == nullptr) {
    return 1;
  }
  return (requested >= 4 && vp->maxSampleCount >= 4) ? 4 : 1;
}

} // namespace

extern "C" {

int32_t ps_gfx_viewport_create(uint64_t windowHandle, int32_t initWidth, int32_t initHeight) {
  id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
  if (dev == nil) {
    return 0;
  }
  auto *vp = new MacVp();
  vp->vpId = state().nextVp++;
  vp->windowHandle = windowHandle;
  vp->device = dev;
  vp->queue = [dev newCommandQueue];
  vp->initW = initWidth > 0 ? static_cast<uint32_t>(initWidth) : 800;
  vp->initH = initHeight > 0 ? static_cast<uint32_t>(initHeight) : 600;
  vp->rect = {0.0f, 0.0f, static_cast<float>(vp->initW), static_cast<float>(vp->initH)};
  ensureDeviceResources(vp);
  attachToWindowIfNeeded(vp);
  state().vps[vp->vpId] = vp;
  return vp->vpId;
}

void ps_gfx_viewport_destroy(int32_t vp) {
  auto &st = state();
  auto it = st.vps.find(vp);
  if (it == st.vps.end()) {
    return;
  }
  for (auto mit = st.meshes.begin(); mit != st.meshes.end();) {
    mit = (mit->second.vp == vp) ? st.meshes.erase(mit) : std::next(mit);
  }
  for (auto tit = st.textures.begin(); tit != st.textures.end();) {
    tit = (tit->second.vp == vp) ? st.textures.erase(tit) : std::next(tit);
  }
  for (auto pit = st.pipelines.begin(); pit != st.pipelines.end();) {
    pit = (pit->second.vp == vp) ? st.pipelines.erase(pit) : std::next(pit);
  }
  for (auto psit = st.passes.begin(); psit != st.passes.end();) {
    psit = (psit->second.vp == vp) ? st.passes.erase(psit) : std::next(psit);
  }
  MacVp *m = it->second;
  if (m->metalView != nil) {
    [m->metalView removeFromSuperview];
  }
  delete m;
  st.vps.erase(it);
}

void ps_gfx_viewport_place_on_canvas(
    int32_t vp, uint64_t canvasHandle, float x, float y, float width, float height) {
  MacVp *m = getVp(vp);
  if (m == nullptr) {
    return;
  }
  m->canvasHandle = canvasHandle;
  m->rect = {x, y, width, height};
  if (attachToWindowIfNeeded(m)) {
    applyMetalViewFrame(m);
  }
}

void ps_gfx_viewport_set_clear_color(int32_t vp, float r, float g, float b, float a) {
  if (MacVp *m = getVp(vp)) {
    m->clearR = r;
    m->clearG = g;
    m->clearB = b;
    m->clearA = a;
  }
}

void ps_gfx_viewport_set_grid(
    int32_t vp, bool enabled, int32_t plane, float halfExtent, float spacing) {
  if (MacVp *m = getVp(vp)) {
    m->gridEnabled = enabled;
    m->gridPlane = plane;
    m->gridExtent = halfExtent;
    m->gridSpacing = spacing;
  }
}

int32_t ps_gfx_mesh_create(int32_t vp) {
  if (getVp(vp) == nullptr) {
    return 0;
  }
  const int32_t token = state().nextMesh++;
  GpuMesh mesh;
  mesh.vp = vp;
  state().meshes[token] = std::move(mesh);
  return token;
}

void ps_gfx_mesh_destroy(int32_t meshToken) {
  state().meshes.erase(meshToken);
}

void ps_gfx_mesh_clear(int32_t meshToken) {
  auto it = state().meshes.find(meshToken);
  if (it != state().meshes.end()) {
    it->second.tris.clear();
    it->second.customVerts.clear();
    it->second.customStride = 0;
    it->second.lines.clear();
    it->second.points.clear();
    it->second.triBuf = nil;
    it->second.customBuf = nil;
    it->second.lineBuf = nil;
    it->second.pointBuf = nil;
  }
}

void ps_gfx_mesh_set_triangles(int32_t meshToken, const void *bytes, size_t byteLen) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end()) {
    return;
  }
  MacVp *m = getVp(it->second.vp);
  const size_t count = (bytes != nullptr) ? (byteLen / sizeof(PsGfxMeshVertex)) : 0u;
  it->second.tris.resize(count);
  it->second.triBuf = nil;
  it->second.customVerts.clear();
  it->second.customStride = 0;
  it->second.customBuf = nil;
  if (count > 0 && m != nullptr && m->device != nil) {
    const size_t total = count * sizeof(PsGfxMeshVertex);
    std::memcpy(it->second.tris.data(), bytes, total);
    it->second.triBuf = [m->device newBufferWithBytes:bytes
                                               length:total
                                              options:MTLResourceStorageModeShared];
  }
}

void ps_gfx_mesh_set_vertices(int32_t meshToken,
                              const void *bytes,
                              size_t byteLen,
                              int32_t vertexStride) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end() || vertexStride <= 0) {
    return;
  }
  MacVp *m = getVp(it->second.vp);
  it->second.customStride = static_cast<size_t>(vertexStride);
  it->second.customBuf = nil;
  if (bytes == nullptr || byteLen == 0) {
    it->second.customVerts.clear();
    return;
  }
  const auto *src = static_cast<const uint8_t *>(bytes);
  it->second.customVerts.assign(src, src + byteLen);
  if (m != nullptr && m->device != nil) {
    it->second.customBuf = [m->device newBufferWithBytes:bytes
                                                  length:byteLen
                                                 options:MTLResourceStorageModeShared];
  }
}

void ps_gfx_mesh_set_lines(int32_t meshToken, const void *bytes, size_t byteLen) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end()) {
    return;
  }
  MacVp *m = getVp(it->second.vp);
  const size_t count = (bytes != nullptr) ? (byteLen / sizeof(PsGfxLineSegment)) : 0u;
  it->second.lines.resize(count);
  it->second.lineBuf = nil;
  if (count > 0 && m != nullptr && m->device != nil) {
    const size_t total = count * sizeof(PsGfxLineSegment);
    std::memcpy(it->second.lines.data(), bytes, total);
    it->second.lineBuf = [m->device newBufferWithBytes:bytes
                                                length:total
                                               options:MTLResourceStorageModeShared];
  }
}

void ps_gfx_mesh_set_points(int32_t meshToken, const void *bytes, size_t byteLen) {
  auto it = state().meshes.find(meshToken);
  if (it == state().meshes.end()) {
    return;
  }
  MacVp *m = getVp(it->second.vp);
  const size_t count = (bytes != nullptr) ? (byteLen / sizeof(PsGfxPointSprite)) : 0u;
  it->second.points.resize(count);
  it->second.pointBuf = nil;
  if (count > 0 && m != nullptr && m->device != nil) {
    const size_t total = count * sizeof(PsGfxPointSprite);
    std::memcpy(it->second.points.data(), bytes, total);
    it->second.pointBuf = [m->device newBufferWithBytes:bytes
                                                 length:total
                                                options:MTLResourceStorageModeShared];
  }
}

int32_t ps_gfx_texture_from_rgba8(
    int32_t vp, int32_t width, int32_t height, const void *bytes, size_t byteLen) {
  MacVp *m = getVp(vp);
  if (m == nullptr || m->device == nil || width <= 0 || height <= 0 || bytes == nullptr) {
    return 0;
  }
  const size_t expected = static_cast<size_t>(width) * static_cast<size_t>(height) * 4u;
  if (byteLen < expected) {
    return 0;
  }
  MTLTextureDescriptor *desc =
      [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatRGBA8Unorm
                                                         width:static_cast<NSUInteger>(width)
                                                        height:static_cast<NSUInteger>(height)
                                                     mipmapped:NO];
  id<MTLTexture> tex = [m->device newTextureWithDescriptor:desc];
  if (tex == nil) {
    return 0;
  }
  [tex replaceRegion:MTLRegionMake2D(
                         0, 0, static_cast<NSUInteger>(width), static_cast<NSUInteger>(height))
         mipmapLevel:0
           withBytes:bytes
         bytesPerRow:static_cast<NSUInteger>(width) * 4u];
  const int32_t token = state().nextTex++;
  state().textures[token] = GpuTexture{vp, tex};
  return token;
}

int32_t ps_gfx_texture_from_file(int32_t vp, const char *path) {
  if (getVp(vp) == nullptr || path == nullptr || path[0] == '\0') {
    return 0;
  }
  NSString *nsPath = [NSString stringWithUTF8String:path];
  NSURL *url = [NSURL fileURLWithPath:nsPath];
  CGImageSourceRef src = CGImageSourceCreateWithURL((__bridge CFURLRef)url, nullptr);
  if (src == nullptr) {
    return 0;
  }
  CGImageRef img = CGImageSourceCreateImageAtIndex(src, 0, nullptr);
  CFRelease(src);
  if (img == nullptr) {
    return 0;
  }
  const int32_t w = static_cast<int32_t>(CGImageGetWidth(img));
  const int32_t h = static_cast<int32_t>(CGImageGetHeight(img));
  if (w <= 0 || h <= 0) {
    CGImageRelease(img);
    return 0;
  }
  std::vector<uint8_t> rgba(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0);
  CGColorSpaceRef cs = CGColorSpaceCreateDeviceRGB();
  CGContextRef ctx = CGBitmapContextCreate(rgba.data(),
                                           static_cast<size_t>(w),
                                           static_cast<size_t>(h),
                                           8,
                                           static_cast<size_t>(w) * 4u,
                                           cs,
                                           static_cast<uint32_t>(kCGImageAlphaPremultipliedLast) |
                                               static_cast<uint32_t>(kCGBitmapByteOrder32Big));
  CGColorSpaceRelease(cs);
  if (ctx != nullptr) {
    CGContextDrawImage(ctx, CGRectMake(0, 0, w, h), img);
    CGContextRelease(ctx);
  }
  CGImageRelease(img);
  return ps_gfx_texture_from_rgba8(vp, w, h, rgba.data(), rgba.size());
}

void ps_gfx_texture_destroy(int32_t texToken) {
  state().textures.erase(texToken);
}

int32_t ps_gfx_pipeline_builtin(int32_t vp,
                                int32_t preset,
                                int32_t sampleCount,
                                bool depthTest,
                                bool depthWrite,
                                int32_t blendMode) {
  MacVp *m = getVp(vp);
  if (m == nullptr || !ensureDeviceResources(m)) {
    return 0;
  }
  const NSUInteger samples = clampSampleCount(m, sampleCount);
  GpuPipeline pipe;
  pipe.vp = vp;
  pipe.preset = preset;
  pipe.sampleCount = samples;
  pipe.depthTest = depthTest;
  pipe.depthWrite = depthWrite;
  pipe.blendMode = blendMode;
  pipe.triState = buildPipelineState(m, @"tri_vert", @"tri_frag", samples, blendMode);
  pipe.lineState = buildPipelineState(m, @"line_vert", @"color_frag", samples, blendMode);
  pipe.pointState = buildPipelineState(m, @"point_vert", @"color_frag", samples, blendMode);
  MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
  dsd.depthCompareFunction = depthTest ? MTLCompareFunctionLessEqual : MTLCompareFunctionAlways;
  dsd.depthWriteEnabled = depthWrite ? YES : NO;
  pipe.depthState = [m->device newDepthStencilStateWithDescriptor:dsd];

  const int32_t token = state().nextPipeline++;
  state().pipelines[token] = std::move(pipe);
  return token;
}

int32_t ps_gfx_pipeline_create(int32_t vp,
                               uint64_t vertexShaderDesc,
                               uint64_t fragmentShaderDesc,
                               int32_t primitiveKind,
                               int32_t sampleCount,
                               bool depthTest,
                               bool depthWrite,
                               int32_t blendMode) {
  MacVp *m = getVp(vp);
  if (m == nullptr || !ensureDeviceResources(m) || vertexShaderDesc == 0 ||
      fragmentShaderDesc == 0) {
    return 0;
  }
  const auto *vert =
      reinterpret_cast<const PsGfxShaderDesc *>(static_cast<uintptr_t>(vertexShaderDesc));
  const auto *frag =
      reinterpret_cast<const PsGfxShaderDesc *>(static_cast<uintptr_t>(fragmentShaderDesc));
  const NSUInteger samples = clampSampleCount(m, sampleCount);
  primec::gfx::metal::CustomMetalPipeline custom = primec::gfx::metal::compileCustomMetalPipeline(
      m->device, vert, frag, primitiveKind, samples, depthTest, depthWrite, blendMode);
  if (!custom.valid) {
    return 0;
  }
  GpuPipeline pipe;
  pipe.vp = vp;
  pipe.sampleCount = samples;
  pipe.depthTest = depthTest;
  pipe.depthWrite = depthWrite;
  pipe.blendMode = blendMode;
  pipe.custom = std::move(custom);
  const int32_t token = state().nextPipeline++;
  state().pipelines[token] = std::move(pipe);
  return token;
}

void ps_gfx_viewport_begin_frame(int32_t vp, PsGfxCamera camera) {
  MacVp *m = getVp(vp);
  if (m == nullptr) {
    return;
  }
  if (!attachToWindowIfNeeded(m) || !ensureDeviceResources(m)) {
    return;
  }
  applyMetalViewFrame(m);
  CAMetalLayer *layer = m->metalView.metalLayer;
  if (layer == nil) {
    return;
  }
  id<CAMetalDrawable> drawable = [layer nextDrawable];
  if (drawable == nil) {
    return;
  }
  m->activeCam = camera;
  m->activeDrawable = drawable;
  m->activeCmdBuf = [m->queue commandBuffer];
  m->gridDrawnThisFrame = false;
  m->inFrame = true;
}

int32_t
ps_gfx_viewport_begin_pass(int32_t vp, bool clearColor, bool clearDepth, int32_t sampleCount) {
  MacVp *m = getVp(vp);
  if (m == nullptr || !m->inFrame || m->activeCmdBuf == nil || m->activeDrawable == nil) {
    return 0;
  }
  const NSUInteger samples = clampSampleCount(m, sampleCount);
  const uint32_t dw = static_cast<uint32_t>(m->activeDrawable.texture.width);
  const uint32_t dh = static_cast<uint32_t>(m->activeDrawable.texture.height);
  ensureRenderTargets(m, dw, dh, samples);

  MTLRenderPassDescriptor *rpd = [MTLRenderPassDescriptor renderPassDescriptor];
  if (samples > 1 && m->msaaColorTex != nil) {
    rpd.colorAttachments[0].texture = m->msaaColorTex;
    rpd.colorAttachments[0].resolveTexture = m->activeDrawable.texture;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStoreAndMultisampleResolve;
  } else {
    rpd.colorAttachments[0].texture = m->activeDrawable.texture;
    rpd.colorAttachments[0].storeAction = MTLStoreActionStore;
  }
  rpd.colorAttachments[0].loadAction = clearColor ? MTLLoadActionClear : MTLLoadActionLoad;
  rpd.colorAttachments[0].clearColor =
      MTLClearColorMake(m->clearR, m->clearG, m->clearB, m->clearA);

  rpd.depthAttachment.texture = m->depthTex;
  rpd.depthAttachment.loadAction = clearDepth ? MTLLoadActionClear : MTLLoadActionLoad;
  rpd.depthAttachment.storeAction = MTLStoreActionStore;
  rpd.depthAttachment.clearDepth = 1.0;

  id<MTLRenderCommandEncoder> enc = [m->activeCmdBuf renderCommandEncoderWithDescriptor:rpd];
  if (enc == nil) {
    return 0;
  }
  if (clearColor && !m->gridDrawnThisFrame && m->gridEnabled) {
    id<MTLRenderPipelineState> gLine =
        buildPipelineState(m, @"line_vert", @"color_frag", samples, PS_GFX_BLEND_ALPHA);
    MTLDepthStencilDescriptor *dsd = [[MTLDepthStencilDescriptor alloc] init];
    dsd.depthCompareFunction = MTLCompareFunctionLessEqual;
    dsd.depthWriteEnabled = YES;
    id<MTLDepthStencilState> ds = [m->device newDepthStencilStateWithDescriptor:dsd];
    drawGridLines(m, enc, gLine, ds);
    m->gridDrawnThisFrame = true;
  }
  const int32_t token = state().nextPass++;
  GpuPass pass;
  pass.vp = vp;
  pass.encoder = enc;
  pass.sampleCount = samples;
  state().passes[token] = std::move(pass);
  return token;
}

void ps_gfx_pass_set_pipeline(int32_t passToken, int32_t pipelineToken) {
  auto it = state().passes.find(passToken);
  if (it != state().passes.end()) {
    it->second.activePipeline = pipelineToken;
  }
}

void ps_gfx_pass_set_texture(int32_t passToken, int32_t slot, int32_t texToken) {
  auto it = state().passes.find(passToken);
  if (it != state().passes.end() && slot >= 0 && slot < 8) {
    it->second.boundTex[slot] = texToken;
  }
}

void ps_gfx_pass_set_uniforms(int32_t passToken, const void *bytes, size_t byteLen) {
  auto it = state().passes.find(passToken);
  if (it == state().passes.end()) {
    return;
  }
  if (bytes == nullptr || byteLen == 0) {
    it->second.uniforms.clear();
    return;
  }
  const auto *src = static_cast<const uint8_t *>(bytes);
  it->second.uniforms.assign(src, src + byteLen);
}

void ps_gfx_pass_set_uniforms_addr(int32_t passToken, uint64_t bytesAddr, size_t byteLen) {
  ps_gfx_pass_set_uniforms(
      passToken, reinterpret_cast<const void *>(static_cast<uintptr_t>(bytesAddr)), byteLen);
}

void ps_gfx_pass_draw_mesh(int32_t passToken, int32_t meshToken, PsGfxMat4 model) {
  auto &st = state();
  auto psit = st.passes.find(passToken);
  if (psit == st.passes.end() || psit->second.encoder == nil) {
    return;
  }
  MacVp *m = getVp(psit->second.vp);
  auto mit = st.meshes.find(meshToken);
  auto pit = st.pipelines.find(psit->second.activePipeline);
  if (m == nullptr || mit == st.meshes.end() || pit == st.pipelines.end()) {
    return;
  }
  const GpuPipeline &pipe = pit->second;
  const GpuMesh &mesh = mit->second;
  id<MTLRenderCommandEncoder> enc = psit->second.encoder;
  if (pipe.custom.valid) {
    id<MTLBuffer> vbuf = mesh.customBuf != nil ? mesh.customBuf : mesh.triBuf;
    const size_t byteLen = mesh.customBuf != nil ? mesh.customVerts.size()
                                                 : (mesh.tris.size() * sizeof(PsGfxMeshVertex));
    const size_t stride = pipe.custom.vertexBytes;
    const size_t vertCount = stride > 0 ? (byteLen / stride) : 0u;
    if (vbuf == nil || vertCount == 0 || pipe.custom.state == nil) {
      return;
    }
    const size_t uLen = std::max<size_t>(pipe.custom.uniformBytes, psit->second.uniforms.size());
    std::vector<uint8_t> uBuf(std::max<size_t>(uLen, 16u), 0);
    if (!psit->second.uniforms.empty()) {
      std::copy_n(psit->second.uniforms.data(),
                  std::min(uBuf.size(), psit->second.uniforms.size()),
                  uBuf.begin());
    }
    id<MTLTexture> tex = m->whiteTex;
    if (psit->second.boundTex[0] != 0) {
      auto tit = st.textures.find(psit->second.boundTex[0]);
      if (tit != st.textures.end() && tit->second.tex != nil) {
        tex = tit->second.tex;
      }
    }
    [enc setRenderPipelineState:pipe.custom.state];
    if (pipe.custom.depthState != nil) {
      [enc setDepthStencilState:pipe.custom.depthState];
    }
    [enc setCullMode:MTLCullModeNone];
    [enc setVertexBuffer:vbuf offset:0 atIndex:0];
    [enc setVertexBytes:uBuf.data() length:uBuf.size() atIndex:1];
    [enc setFragmentBytes:uBuf.data() length:uBuf.size() atIndex:1];
    [enc setFragmentTexture:tex atIndex:0];
    [enc setFragmentSamplerState:m->sampler atIndex:0];
    MTLPrimitiveType prim = MTLPrimitiveTypeTriangle;
    if (pipe.custom.primitiveKind == PS_GFX_PRIMITIVE_LINES) {
      prim = MTLPrimitiveTypeLine;
    } else if (pipe.custom.primitiveKind == PS_GFX_PRIMITIVE_POINTS) {
      prim = MTLPrimitiveTypePoint;
    }
    [enc drawPrimitives:prim vertexStart:0 vertexCount:vertCount];
    return;
  }
  if (pipe.depthState != nil) {
    [enc setDepthStencilState:pipe.depthState];
  }
  const bool useTex = (pipe.preset == PS_GFX_PRESET_TEXTURED && psit->second.boundTex[0] != 0);
  const float debugAlpha = (pipe.preset == PS_GFX_PRESET_DEBUG) ? 0.55f : 1.0f;
  FrameUniforms u = makeFrameUniforms(m, toRowMat4(model), useTex, debugAlpha);

  if (pipe.preset == PS_GFX_PRESET_WIREFRAME) {
    if (!mesh.tris.empty() && pipe.lineState != nil) {
      std::vector<PsGfxLineSegment> edges;
      edges.reserve(mesh.tris.size());
      for (size_t i = 0; i + 2 < mesh.tris.size(); i += 3) {
        const auto &a = mesh.tris[i];
        const auto &b = mesh.tris[i + 1];
        const auto &c = mesh.tris[i + 2];
        edges.push_back({a.px, a.py, a.pz, b.px, b.py, b.pz, a.r, a.g, a.b, a.a, 1.0f});
        edges.push_back({b.px, b.py, b.pz, c.px, c.py, c.pz, b.r, b.g, b.b, b.a, 1.0f});
        edges.push_back({c.px, c.py, c.pz, a.px, a.py, a.pz, c.r, c.g, c.b, c.a, 1.0f});
      }
      [enc setRenderPipelineState:pipe.lineState];
      [enc setVertexBytes:edges.data() length:edges.size() * sizeof(PsGfxLineSegment) atIndex:0];
      [enc setVertexBytes:&u length:sizeof(FrameUniforms) atIndex:1];
      [enc drawPrimitives:MTLPrimitiveTypeTriangle
              vertexStart:0
              vertexCount:6
            instanceCount:edges.size()];
    }
  } else if (mesh.triBuf != nil && !mesh.tris.empty() && pipe.triState != nil) {
    id<MTLTexture> tex = m->whiteTex;
    if (useTex) {
      auto tit = st.textures.find(psit->second.boundTex[0]);
      if (tit != st.textures.end() && tit->second.tex != nil) {
        tex = tit->second.tex;
      }
    }
    [enc setRenderPipelineState:pipe.triState];
    [enc setVertexBuffer:mesh.triBuf offset:0 atIndex:0];
    [enc setVertexBytes:&u length:sizeof(FrameUniforms) atIndex:1];
    [enc setFragmentBytes:&u length:sizeof(FrameUniforms) atIndex:1];
    [enc setFragmentTexture:tex atIndex:0];
    [enc setFragmentSamplerState:m->sampler atIndex:0];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:mesh.tris.size()];
  }

  if (mesh.lineBuf != nil && !mesh.lines.empty() && pipe.lineState != nil) {
    [enc setRenderPipelineState:pipe.lineState];
    [enc setVertexBuffer:mesh.lineBuf offset:0 atIndex:0];
    [enc setVertexBytes:&u length:sizeof(FrameUniforms) atIndex:1];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle
            vertexStart:0
            vertexCount:6
          instanceCount:mesh.lines.size()];
  }

  if (mesh.pointBuf != nil && !mesh.points.empty() && pipe.pointState != nil) {
    [enc setRenderPipelineState:pipe.pointState];
    [enc setVertexBuffer:mesh.pointBuf offset:0 atIndex:0];
    [enc setVertexBytes:&u length:sizeof(FrameUniforms) atIndex:1];
    [enc drawPrimitives:MTLPrimitiveTypeTriangle
            vertexStart:0
            vertexCount:6
          instanceCount:mesh.points.size()];
  }
}

void ps_gfx_pass_end(int32_t passToken) {
  auto it = state().passes.find(passToken);
  if (it != state().passes.end()) {
    if (it->second.encoder != nil) {
      [it->second.encoder endEncoding];
    }
    state().passes.erase(it);
  }
}

void ps_gfx_viewport_end_frame(int32_t vp) {
  MacVp *m = getVp(vp);
  if (m == nullptr || !m->inFrame) {
    return;
  }
  if (m->activeCmdBuf != nil && m->activeDrawable != nil) {
    m->lastDrawableTex = m->activeDrawable.texture;
    [m->activeCmdBuf presentDrawable:m->activeDrawable];
    [m->activeCmdBuf commit];
    [m->activeCmdBuf waitUntilCompleted];
    ++m->presentedFrames;
  }
  m->activeCmdBuf = nil;
  m->activeDrawable = nil;
  m->inFrame = false;
}

uint32_t ps_gfx_viewport_presented_frames(int32_t vp) {
  const MacVp *m = getVp(vp);
  return m != nullptr ? m->presentedFrames : 0u;
}

uint32_t ps_gfx_viewport_nonzero_pixels(int32_t vp) {
  const MacVp *m = getVp(vp);
  if (m == nullptr || m->lastDrawableTex == nil) {
    return 0u;
  }
  const NSUInteger w = m->lastDrawableTex.width;
  const NSUInteger h = m->lastDrawableTex.height;
  if (w == 0 || h == 0) {
    return 0u;
  }
  std::vector<uint8_t> buf(w * h * 4u, 0);
  [m->lastDrawableTex getBytes:buf.data()
                   bytesPerRow:w * 4u
                    fromRegion:MTLRegionMake2D(0, 0, w, h)
                   mipmapLevel:0];
  const int cr = static_cast<int>(std::lround(std::clamp(m->clearR, 0.0f, 1.0f) * 255.0f));
  const int cg = static_cast<int>(std::lround(std::clamp(m->clearG, 0.0f, 1.0f) * 255.0f));
  const int cb = static_cast<int>(std::lround(std::clamp(m->clearB, 0.0f, 1.0f) * 255.0f));
  uint32_t changed = 0;
  for (NSUInteger i = 0; i < w * h; ++i) {
    const size_t p = i * 4u;
    if (std::abs(static_cast<int>(buf[p + 2]) - cr) > 2 ||
        std::abs(static_cast<int>(buf[p + 1]) - cg) > 2 ||
        std::abs(static_cast<int>(buf[p + 0]) - cb) > 2) {
      ++changed;
    }
  }
  return changed;
}

uint32_t ps_gfx_viewport_read_pixel(int32_t vp, int32_t x, int32_t y) {
  const MacVp *m = getVp(vp);
  if (m == nullptr || m->lastDrawableTex == nil) {
    return 0u;
  }
  if (x < 0 || y < 0 || static_cast<NSUInteger>(x) >= m->lastDrawableTex.width ||
      static_cast<NSUInteger>(y) >= m->lastDrawableTex.height) {
    return 0u;
  }
  uint8_t bgra[4] = {0, 0, 0, 0};
  [m->lastDrawableTex
         getBytes:bgra
      bytesPerRow:4
       fromRegion:MTLRegionMake2D(static_cast<NSUInteger>(x), static_cast<NSUInteger>(y), 1, 1)
      mipmapLevel:0];
  return (static_cast<uint32_t>(bgra[2]) << 24) | (static_cast<uint32_t>(bgra[1]) << 16) |
         (static_cast<uint32_t>(bgra[0]) << 8) | static_cast<uint32_t>(bgra[3]);
}

} // extern "C"
