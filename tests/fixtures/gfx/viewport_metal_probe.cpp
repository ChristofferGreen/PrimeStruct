// Verifies primec_gfx_metal_lib creates a CAMetalLayer underlay beneath PSCanvasView,
// executes a 4x-MSAA shaded pass + depth-cleared overlay pass with store-and-resolve,
// and produces non-zero lit drawable pixels via ps_gfx_viewport_read_pixel.

#include "primec/gfx/NativeGfx.h"
#include "primec/ui/NativeUi.h"

#include <cstdio>
#include <vector>

int main() {
  if (!ps_ui_init("ViewportMetalProbe")) {
    std::fprintf(stderr, "ps_ui_init failed\n");
    return 1;
  }
  const uint64_t win = ps_ui_window_create("ViewportMetalProbe", 160, 120);
  if (win == 0) {
    std::fprintf(stderr, "ps_ui_window_create failed\n");
    return 2;
  }
  const uint64_t canvas = ps_ui_canvas_create(win, false);
  if (canvas == 0) {
    std::fprintf(stderr, "ps_ui_canvas_create failed\n");
    return 3;
  }
  ps_ui_window_show(win);

  const int32_t vp = ps_gfx_viewport_create(win, 160, 120);
  if (vp <= 0) {
    std::fprintf(stderr, "ps_gfx_viewport_create failed\n");
    return 4;
  }
  ps_gfx_viewport_place_on_canvas(vp, canvas, 0.0f, 0.0f, 160.0f, 120.0f);
  ps_gfx_viewport_set_clear_color(vp, 0.1f, 0.12f, 0.15f, 1.0f);
  ps_gfx_viewport_set_grid(vp, false, 0, 4.0f, 1.0f);

  const std::vector<PsGfxMeshVertex> tris = {
      {-0.7f, -0.7f, 0.5f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.95f, 0.25f, 0.2f, 1.0f},
      { 0.7f, -0.7f, 0.5f, 0.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.95f, 0.25f, 0.2f, 1.0f},
      { 0.0f,  0.7f, 0.5f, 0.0f, 0.0f, 1.0f, 0.5f, 1.0f, 0.95f, 0.25f, 0.2f, 1.0f},
  };
  const std::vector<PsGfxLineSegment> lines = {
      {-0.8f, 0.0f, 0.5f, 0.8f, 0.0f, 0.5f, 0.1f, 0.95f, 0.2f, 1.0f, 4.0f},
  };

  const int32_t mesh = ps_gfx_mesh_create(vp);
  ps_gfx_mesh_set_triangles(mesh, tris.data(), tris.size() * sizeof(PsGfxMeshVertex));

  const int32_t gizmo = ps_gfx_mesh_create(vp);
  ps_gfx_mesh_set_lines(gizmo, lines.data(), lines.size() * sizeof(PsGfxLineSegment));

  const int32_t shaded = ps_gfx_pipeline_builtin(vp, PS_GFX_PRESET_SHADED, 4, true, true, PS_GFX_BLEND_OPAQUE);
  const int32_t overlay = ps_gfx_pipeline_builtin(vp, PS_GFX_PRESET_DEBUG, 4, true, true, PS_GFX_BLEND_ALPHA);

  PsGfxCamera cam{};
  cam.vp00 = cam.vp11 = cam.vp22 = cam.vp33 = 1.0f;
  cam.v00 = cam.v11 = cam.v22 = cam.v33 = 1.0f;
  cam.eyeZ = 3.0f;
  cam.lightDirX = 0.3f;
  cam.lightDirY = 0.5f;
  cam.lightDirZ = 0.8f;

  PsGfxMat4 id{};
  id.m00 = id.m11 = id.m22 = id.m33 = 1.0f;

  ps_gfx_viewport_begin_frame(vp, cam);
  const int32_t mainPass = ps_gfx_viewport_begin_pass(vp, true, true, 4);
  if (mainPass <= 0) {
    std::fprintf(stderr, "main pass failed\n");
    return 5;
  }
  ps_gfx_pass_set_pipeline(mainPass, shaded);
  ps_gfx_pass_draw_mesh(mainPass, mesh, id);
  ps_gfx_pass_end(mainPass);

  const int32_t overlayPass = ps_gfx_viewport_begin_pass(vp, false, true, 4);
  if (overlayPass <= 0) {
    std::fprintf(stderr, "overlay pass failed\n");
    return 6;
  }
  ps_gfx_pass_set_pipeline(overlayPass, overlay);
  ps_gfx_pass_draw_mesh(overlayPass, gizmo, id);
  ps_gfx_pass_end(overlayPass);
  ps_gfx_viewport_end_frame(vp);

  const uint32_t frames = ps_gfx_viewport_presented_frames(vp);
  const uint32_t nonzero = ps_gfx_viewport_nonzero_pixels(vp);
  const uint32_t bg = ps_gfx_viewport_read_pixel(vp, 2, 2);
  // Read the center in Retina drawable coordinates (2x backing scale -> 160,120) or 1x (80,60).
  uint32_t center = ps_gfx_viewport_read_pixel(vp, 160, 120);
  if (center == bg) {
    center = ps_gfx_viewport_read_pixel(vp, 80, 60);
  }

  ps_gfx_mesh_destroy(gizmo);
  ps_gfx_mesh_destroy(mesh);
  ps_gfx_viewport_destroy(vp);
  ps_ui_window_close(win);
  ps_ui_quit();

  if (frames != 1u || nonzero == 0u || center == bg) {
    std::fprintf(stderr,
                 "Metal probe assertion failed: frames=%u nonzero=%u center=0x%08x bg=0x%08x\n",
                 frames, nonzero, center, bg);
    return 7;
  }
  std::printf("OK frames=%u nonzero=%u center=0x%08x bg=0x%08x\n", frames, nonzero, center, bg);
  return 0;
}
