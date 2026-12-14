/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gpu_render.cpp — implementation (see sf_gpu_render.h).
 *
 * The seam the shipping builds use to render through the Vulkan renderer. It
 * is deliberately thin: expand the filter loop's interleaved f32 RGB tile to
 * the RGBA float32 the renderer requires, project the persisted parameter
 * block onto RenderParams, render the full frame, and collapse the result back
 * to RGB. All the colour and parameter logic lives in sf_gpu_params and the
 * renderer itself; nothing here re-implements any of it.
 *
 * This is the only render path: the CPU engine is retired, so there is no
 * byte-parity harness and no CPU fallback. */
#include "sf_gpu_render.h"

#include "sf_gpu_params.h"
#include "SpektraVulkanRenderer.h"
#include "sf_vulkan.h"

#include <cstring>
#include <memory>
#include <vector>

namespace {

char g_error[256];

void set_error(const char *msg)
{
  size_t n;
  if(!msg) msg = "";
  n = std::strlen(msg);
  if(n >= sizeof g_error) n = sizeof g_error - 1;
  std::memcpy(g_error, msg, n);
  g_error[n] = 0;
}

} // namespace

extern "C" int sf_gpu_render_frame(float *rgb, int w, int h,
                                   const sf_params_block *pb)
{
  /* The whole frame is the window; same code path as the preview's crop. */
  return sf_gpu_render_window(rgb, w, h, rgb, w, h, 0, 0, w, h, pb);
}

extern "C" int sf_gpu_render_window(const float *src, int sw, int sh,
                                    float *dst, int dw, int dh,
                                    int win_x1, int win_y1,
                                    int win_x2, int win_y2,
                                    const sf_params_block *pb)
{
  if(!src || !dst || sw <= 0 || sh <= 0 || dw <= 0 || dh <= 0 || !pb ||
     win_x2 - win_x1 != dw || win_y2 - win_y1 != dh ||
     win_x1 < 0 || win_y1 < 0 || win_x2 > sw || win_y2 > sh)
  {
    set_error("invalid render arguments");
    return 1;
  }

  /* The dynamic loader must be up before the renderer attaches to the shared
   * Vulkan backend. sf_vulkan_load() is idempotent, so this is cheap on every
   * call after the first. */
  if(!sf_vulkan_load())
  {
    set_error("the Vulkan loader failed to start");
    return 1;
  }

  /* One renderer for the life of the plug-in. The shared Vulkan backend is a
   * process-wide singleton, so this only pays for device setup once; a device
   * loss is handled inside the renderer, which recreates its backend and keeps
   * this object valid. The unique_ptr is destroyed at DLL unload, while the
   * loader is still mapped. */
  static std::unique_ptr<spektrafilm::Renderer> renderer =
      spektrafilm::createNativeRenderer();
  if(!renderer->isAvailable())
  {
    set_error(renderer->lastError().c_str());
    return 1;
  }

  const size_t src_npix = static_cast<size_t>(sw) * static_cast<size_t>(sh);
  const size_t dst_npix = static_cast<size_t>(dw) * static_cast<size_t>(dh);

  /* The renderer works on RGBA float32; the filter loop hands over interleaved
   * RGB float32 in 0..1 (the input transfer is applied inside the renderer, as
   * it is inside the CPU chain). Expand with alpha = 1 and render into a
   * second buffer. */
  std::vector<float> source(src_npix * 4);
  for(size_t i = 0; i < src_npix; ++i)
  {
    source[i * 4 + 0] = src[i * 3 + 0];
    source[i * 4 + 1] = src[i * 3 + 1];
    source[i * 4 + 2] = src[i * 3 + 2];
    source[i * 4 + 3] = 1.0f;
  }
  std::vector<float> destination(dst_npix * 4, 0.0f);

  spektrafilm::RenderParams params;
  sf_gpu_params_from_block(pb, &params);

  spektrafilm::ImageView src_view{};
  src_view.data = source.data();
  src_view.width = sw;
  src_view.height = sh;
  src_view.rowBytes = static_cast<int32_t>(sw) * 4 * static_cast<int32_t>(sizeof(float));
  src_view.components = 4;
  src_view.bytesPerComponent = 4;

  /* The destination view is anchored at the window's origin, so the renderer
   * writes the crop at the buffer's top-left while the window coordinates stay
   * full-frame absolute. */
  spektrafilm::MutableImageView dst_view{};
  dst_view.data = destination.data();
  dst_view.x1 = win_x1;
  dst_view.y1 = win_y1;
  dst_view.width = dw;
  dst_view.height = dh;
  dst_view.rowBytes = static_cast<int32_t>(dw) * 4 * static_cast<int32_t>(sizeof(float));
  dst_view.components = 4;
  dst_view.bytesPerComponent = 4;

  spektrafilm::RenderWindow window{};
  window.x1 = win_x1;
  window.y1 = win_y1;
  window.x2 = win_x2;
  window.y2 = win_y2;

  if(!renderer->render(src_view, dst_view, window, params, 0.0))
  {
    set_error(renderer->lastError().c_str());
    return 1;
  }

  /* Collapse the RGBA result back into the destination's RGB tile. The host
   * clamps to 0..1 when it encodes, so an out-of-gamut value here is not a
   * failure. */
  for(size_t i = 0; i < dst_npix; ++i)
  {
    dst[i * 3 + 0] = destination[i * 4 + 0];
    dst[i * 3 + 1] = destination[i * 4 + 1];
    dst[i * 3 + 2] = destination[i * 4 + 2];
  }

  return 0;
}

extern "C" const char *sf_gpu_render_error(void)
{
  return g_error;
}
