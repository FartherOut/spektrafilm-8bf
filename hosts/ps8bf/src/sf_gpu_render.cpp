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
 * Compiled only by the shipping builds (SPEKTRAFILM_GPU_RENDER); the Linux
 * byte-parity harness never sees this translation unit. */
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
  if(!rgb || w <= 0 || h <= 0 || !pb)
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

  const size_t npix = static_cast<size_t>(w) * static_cast<size_t>(h);

  /* The renderer works on RGBA float32; the filter loop hands over interleaved
   * RGB float32 in 0..1 (the input transfer is applied inside the renderer, as
   * it is inside the CPU chain). Expand with alpha = 1 and render into a
   * second buffer. */
  std::vector<float> source(npix * 4);
  for(size_t i = 0; i < npix; ++i)
  {
    source[i * 4 + 0] = rgb[i * 3 + 0];
    source[i * 4 + 1] = rgb[i * 3 + 1];
    source[i * 4 + 2] = rgb[i * 3 + 2];
    source[i * 4 + 3] = 1.0f;
  }
  std::vector<float> destination(npix * 4, 0.0f);

  spektrafilm::RenderParams params;
  sf_gpu_params_from_block(pb, &params);

  spektrafilm::ImageView src{};
  src.data = source.data();
  src.width = w;
  src.height = h;
  src.rowBytes = static_cast<int32_t>(w) * 4 * static_cast<int32_t>(sizeof(float));
  src.components = 4;
  src.bytesPerComponent = 4;

  spektrafilm::MutableImageView dst{};
  dst.data = destination.data();
  dst.width = w;
  dst.height = h;
  dst.rowBytes = static_cast<int32_t>(w) * 4 * static_cast<int32_t>(sizeof(float));
  dst.components = 4;
  dst.bytesPerComponent = 4;

  spektrafilm::RenderWindow window{};
  window.x1 = 0;
  window.y1 = 0;
  window.x2 = w;
  window.y2 = h;

  if(!renderer->render(src, dst, window, params, 0.0))
  {
    set_error(renderer->lastError().c_str());
    return 1;
  }

  /* Collapse the RGBA result back into the filter loop's RGB tile. The host
   * clamps to 0..1 when it encodes, so an out-of-gamut value here is not a
   * failure. */
  for(size_t i = 0; i < npix; ++i)
  {
    rgb[i * 3 + 0] = destination[i * 4 + 0];
    rgb[i * 3 + 1] = destination[i * 4 + 1];
    rgb[i * 3 + 2] = destination[i * 4 + 2];
  }

  return 0;
}

extern "C" const char *sf_gpu_render_error(void)
{
  return g_error;
}
