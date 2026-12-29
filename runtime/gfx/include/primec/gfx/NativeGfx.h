#pragma once

/* PrimeStruct native 3D Viewport C ABI (ps_gfx_*).
 *
 * Shared by the macOS CAMetalLayer backend (primec_gfx_metal_lib) and the
 * deterministic headless software Z-buffer rasterizer (primec_gfx_headless_lib).
 * Non-3D UI targets (primec_ui_appkit_lib / primec_ui_appkit_dylib) do not link
 * Metal.framework or this library.
 *
 * Matrix convention: row-major, column-vector clip = M * v, NDC z in [0, 1].
 * Matrices are flattened into explicit float fields so PrimeStruct
 * [struct layout(c)] matches the C ABI layout byte-for-byte.
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
  PS_GFX_PRESET_WIREFRAME = 0,
  PS_GFX_PRESET_SHADED = 1,
  PS_GFX_PRESET_TEXTURED = 2,
  PS_GFX_PRESET_DEBUG = 3
};

enum { PS_GFX_BLEND_OPAQUE = 0, PS_GFX_BLEND_ALPHA = 1 };

enum { PS_GFX_PRIMITIVE_TRIANGLES = 0, PS_GFX_PRIMITIVE_LINES = 1, PS_GFX_PRIMITIVE_POINTS = 2 };

enum { PS_GFX_SHADER_VERTEX = 1, PS_GFX_SHADER_FRAGMENT = 2 };

typedef void (*PsGfxSampleTextureFn)(
    const void *ctx, int32_t texToken, float u, float v, float rgbaOut[4]);
typedef void (*PsGfxCpuVertexFn)(const void *vertexIn,
                                 const void *uniformsIn,
                                 float *clipAndVaryingsOut);
typedef void (*PsGfxCpuFragmentFn)(const float *clipAndVaryingsIn,
                                   const void *uniformsIn,
                                   int32_t boundTex0Token,
                                   PsGfxSampleTextureFn sampleFn,
                                   const void *sampleCtx,
                                   float rgbaOut[4]);

typedef struct PsGfxShaderDesc {
  uint32_t stage;         /* PS_GFX_SHADER_VERTEX or PS_GFX_SHADER_FRAGMENT */
  uint32_t vertexBytes;   /* sizeof(VertexStruct) for vertex shader, else 0 */
  uint32_t uniformBytes;  /* sizeof(UniformStruct) */
  uint32_t varyingFloats; /* count of float fields in VaryingStruct (>= 4) */
  uint32_t hasTextureArg; /* 1 if fragment shader takes 3rd Texture param, else 0 */
  PsGfxCpuVertexFn cpuVertex;
  PsGfxCpuFragmentFn cpuFragment;
  const char *mslSource; /* complete self-contained Metal Shading Language source */
  const char *entryName; /* "ps_vertex_main" or "ps_fragment_main" */
} PsGfxShaderDesc;

typedef struct PsGfxRect {
  float x;
  float y;
  float width;
  float height;
} PsGfxRect;

typedef struct PsGfxMat4 {
  float m00, m01, m02, m03;
  float m10, m11, m12, m13;
  float m20, m21, m22, m23;
  float m30, m31, m32, m33;
} PsGfxMat4;

typedef struct PsGfxCamera {
  float vp00, vp01, vp02, vp03;
  float vp10, vp11, vp12, vp13;
  float vp20, vp21, vp22, vp23;
  float vp30, vp31, vp32, vp33;
  float v00, v01, v02, v03;
  float v10, v11, v12, v13;
  float v20, v21, v22, v23;
  float v30, v31, v32, v33;
  float eyeX;
  float eyeY;
  float eyeZ;
  float ortho;
  float lightDirX;
  float lightDirY;
  float lightDirZ;
  float gridPlane;
} PsGfxCamera;

typedef struct PsGfxMeshVertex {
  float px, py, pz;
  float nx, ny, nz;
  float u, v;
  float r, g, b, a;
} PsGfxMeshVertex;

typedef struct PsGfxLineSegment {
  float ax, ay, az;
  float bx, by, bz;
  float r, g, b, a;
  float width;
} PsGfxLineSegment;

typedef struct PsGfxPointSprite {
  float px, py, pz;
  float r, g, b, a;
  float size;
} PsGfxPointSprite;

/* Lifecycle & Canvas placement */
int32_t ps_gfx_viewport_create(uint64_t windowHandle, int32_t initWidth, int32_t initHeight);
void ps_gfx_viewport_destroy(int32_t vp);
void ps_gfx_viewport_place_on_canvas(
    int32_t vp, uint64_t canvasHandle, float x, float y, float width, float height);
void ps_gfx_viewport_set_clear_color(int32_t vp, float r, float g, float b, float a);
void ps_gfx_viewport_set_grid(
    int32_t vp, bool enabled, int32_t plane, float halfExtent, float spacing);

/* Zero-copy contiguous slice uploads (const void *bytes, size_t byteLen) */
int32_t ps_gfx_mesh_create(int32_t vp);
void ps_gfx_mesh_destroy(int32_t meshToken);
void ps_gfx_mesh_clear(int32_t meshToken);
void ps_gfx_mesh_set_triangles(int32_t meshToken, const void *bytes, size_t byteLen);
void ps_gfx_mesh_set_vertices(int32_t meshToken,
                              const void *bytes,
                              size_t byteLen,
                              int32_t vertexStride);
void ps_gfx_mesh_set_lines(int32_t meshToken, const void *bytes, size_t byteLen);
void ps_gfx_mesh_set_points(int32_t meshToken, const void *bytes, size_t byteLen);

/* Textures */
int32_t ps_gfx_texture_from_rgba8(
    int32_t vp, int32_t width, int32_t height, const void *bytes, size_t byteLen);
int32_t ps_gfx_texture_from_file(int32_t vp, const char *path);
void ps_gfx_texture_destroy(int32_t texToken);

/* Built-in and custom shader pipelines */
int32_t ps_gfx_pipeline_builtin(int32_t vp,
                                int32_t preset,
                                int32_t sampleCount,
                                bool depthTest,
                                bool depthWrite,
                                int32_t blendMode);
int32_t ps_gfx_pipeline_create(int32_t vp,
                               uint64_t vertexShaderDesc,
                               uint64_t fragmentShaderDesc,
                               int32_t primitiveKind,
                               int32_t sampleCount,
                               bool depthTest,
                               bool depthWrite,
                               int32_t blendMode);

/* Frame & Pass encoding */
void ps_gfx_viewport_begin_frame(int32_t vp, PsGfxCamera camera);
int32_t
ps_gfx_viewport_begin_pass(int32_t vp, bool clearColor, bool clearDepth, int32_t sampleCount);
void ps_gfx_pass_set_pipeline(int32_t passToken, int32_t pipelineToken);
void ps_gfx_pass_set_texture(int32_t passToken, int32_t slot, int32_t texToken);
void ps_gfx_pass_set_uniforms(int32_t passToken, const void *bytes, size_t byteLen);
void ps_gfx_pass_set_uniforms_addr(int32_t passToken, uint64_t bytesAddr, size_t byteLen);
void ps_gfx_pass_draw_mesh(int32_t passToken, int32_t meshToken, PsGfxMat4 model);
void ps_gfx_pass_end(int32_t passToken);
void ps_gfx_viewport_end_frame(int32_t vp);

/* Diagnostics & pixel readback (0xRRGGBBAA) */
uint32_t ps_gfx_viewport_presented_frames(int32_t vp);
uint32_t ps_gfx_viewport_nonzero_pixels(int32_t vp);
uint32_t ps_gfx_viewport_read_pixel(int32_t vp, int32_t x, int32_t y);

#ifdef __cplusplus
}
#endif

/* PrimeStruct [struct layout(c)] type aliases matching optexe-ir emitted casts. */
typedef PsGfxRect GfxRect;
typedef PsGfxMat4 TransformMat4;
typedef PsGfxCamera ViewportCamera;
typedef PsGfxMeshVertex MeshVertex;
typedef PsGfxLineSegment LineSegment;
typedef PsGfxPointSprite PointSprite;
