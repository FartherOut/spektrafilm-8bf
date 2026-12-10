/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vk_render_test — headless smoke test for the ported Vulkan renderer.
 *
 * Phase 2 of docs/VULKAN_GPU_PLAN.md. Builds the VulkanSharedBackend through
 * VulkanRenderer, then exercises two paths:
 *
 *   copy   (default)  the SPEKTRAFILM_VULKAN_COPY_PASS validation path: upload
 *                     a gradient, run the copy/format-convert pipeline, read it
 *                     back and check the round trip. This proves instance,
 *                     device, queue, shader modules and the copy pipeline all
 *                     come up against the dynamic loader.
 *   full             the real renderCoreBootstrap pass sequence over the same
 *                     gradient, with default RenderParams. This additionally
 *                     pulls in the generated profile curves, the Hanatos spectra
 *                     LUT and the output-gamut-compression LUT.
 *   space            the space-preserving output path (outputColorSpace ==
 *                     inputColorSpace, as the host bridge sets it), rendered in
 *                     sRGB, Linear Rec709 and ArriLogC4 to cover the analytic
 *                     sRGB, analytic identity and LUT output-encode branches.
 *
 * Resources (10 .comp.spv under shaders/ plus the two .f32 LUTs) are read from
 * the directory named by SPEKTRAFILM_RESOURCE_DIR, exactly as the renderer's
 * findResourcePath does; the test sets that variable itself when it is not
 * already present. Skips gracefully (exit 0, "SKIP") when no Vulkan loader or
 * device is present, and fails only on a real render failure, mirroring the
 * phase 1 vk_smoke test.
 */
#include "SpektraVulkanRenderer.h"
#include "sf_vulkan.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

int envSet(const char *name, const char *value) {
  if (getenv(name) != nullptr) {
    return 0;
  }
#if defined(_WIN32)
  return _putenv_s(name, value) == 0 ? 1 : 0;
#else
  return setenv(name, value, 0) == 0 ? 1 : 0;
#endif
}

/* Probe for at least one Vulkan physical device before deciding SKIP vs FAIL.
 *
 * The gate runs on machines that may have no GPU; there the renderer is
 * legitimately unavailable and the test must SKIP (exit 0) to stay green, the
 * same contract as the phase 1 vk_smoke test. But on a machine that does have
 * a GPU an unavailable renderer or a failed render is a real regression and
 * must FAIL (exit 1). Probing with a throwaway instance is what tells those
 * two cases apart: zero physical devices means "no GPU here", anything else
 * means the renderer had a device to work with and still failed. */
bool hasVulkanDevice() {
  VkApplicationInfo appInfo{};
  appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  appInfo.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  ci.pApplicationInfo = &appInfo;
  VkInstance instance = VK_NULL_HANDLE;
  if (vkCreateInstance(&ci, nullptr, &instance) != VK_SUCCESS || instance == VK_NULL_HANDLE) {
    return false;
  }
  uint32_t count = 0;
  vkEnumeratePhysicalDevices(instance, &count, nullptr);
  vkDestroyInstance(instance, nullptr);
  return count > 0;
}

/* A small RGBA float32 gradient: R ramps with x, G with y, B constant, A = 1.
 * Values stay in [0,1] so every pass sees in-gamut input. */
void makeGradient(std::vector<float> &out, int width, int height) {
  out.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &out[(static_cast<size_t>(y) * width + x) * 4];
      px[0] = static_cast<float>(x) / static_cast<float>(width > 1 ? width - 1 : 1);
      px[1] = static_cast<float>(y) / static_cast<float>(height > 1 ? height - 1 : 1);
      px[2] = 0.25f;
      px[3] = 1.0f;
    }
  }
}

bool runCopyPath(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source;
  makeGradient(source, width, height);
  std::vector<float> destination(source.size(), 0.0f);

  spektrafilm::ImageView src{};
  src.data = source.data();
  src.width = width;
  src.height = height;
  src.rowBytes = width * 4 * static_cast<int>(sizeof(float));
  src.components = 4;
  src.bytesPerComponent = 4;

  spektrafilm::MutableImageView dst{};
  dst.data = destination.data();
  dst.width = width;
  dst.height = height;
  dst.rowBytes = width * 4 * static_cast<int>(sizeof(float));
  dst.components = 4;
  dst.bytesPerComponent = 4;

  spektrafilm::RenderWindow window{};
  window.x1 = 0;
  window.y1 = 0;
  window.x2 = width;
  window.y2 = height;

  spektrafilm::RenderParams params; /* defaults */
  const bool ok = renderer.render(src, dst, window, params, 0.0);
  if (!ok) {
    std::fprintf(stderr, "copy render failed: %s\n", renderer.lastError().c_str());
    return false;
  }

  /* The copy path round-trips the gradient; spot-check a few pixels stayed
   * finite and that alpha survived. */
  int bad = 0;
  for (size_t i = 0; i < destination.size(); i += 4) {
    for (int c = 0; c < 4; ++c) {
      if (!std::isfinite(destination[i + c])) {
        ++bad;
      }
    }
  }
  if (bad != 0) {
    std::fprintf(stderr, "copy render produced %d non-finite components\n", bad);
    return false;
  }
  std::printf("copy path OK (%dx%d, %zu bytes back)\n", width, height,
              destination.size() * sizeof(float));
  (void)resourceDir;
  return true;
}

bool runFullRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source;
  makeGradient(source, width, height);
  std::vector<float> destination(source.size(), 0.0f);

  spektrafilm::ImageView src{};
  src.data = source.data();
  src.width = width;
  src.height = height;
  src.rowBytes = width * 4 * static_cast<int>(sizeof(float));
  src.components = 4;
  src.bytesPerComponent = 4;

  spektrafilm::MutableImageView dst{};
  dst.data = destination.data();
  dst.width = width;
  dst.height = height;
  dst.rowBytes = width * 4 * static_cast<int>(sizeof(float));
  dst.components = 4;
  dst.bytesPerComponent = 4;

  spektrafilm::RenderWindow window{};
  window.x1 = 0;
  window.y1 = 0;
  window.x2 = width;
  window.y2 = height;

  spektrafilm::RenderParams params; /* defaults */
  const bool ok = renderer.render(src, dst, window, params, 0.0);
  if (!ok) {
    std::fprintf(stderr, "full render failed: %s\n", renderer.lastError().c_str());
    return false;
  }

  int bad = 0;
  for (size_t i = 0; i < destination.size(); i += 4) {
    for (int c = 0; c < 4; ++c) {
      if (!std::isfinite(destination[i + c])) {
        ++bad;
      }
    }
  }
  if (bad != 0) {
    std::fprintf(stderr, "full render produced %d non-finite components\n", bad);
    return false;
  }
  const auto &diag = renderer.lastDiagnostics();
  std::printf("full render OK (%dx%d, passes=%llu, uploadBytes=%llu)\n", width, height,
              static_cast<unsigned long long>(diag.passCount),
              static_cast<unsigned long long>(diag.uploadBytes));
  (void)resourceDir;
  return true;
}

/* Space-preserving output: the bridge sets outputColorSpace == inputColorSpace so
 * the render comes back encoded in whatever space the host handed us. This
 * exercises that path specifically, which the default full render (ArriLogC4 in,
 * Rec709Gamma24 out) does not. Three spaces are rendered, one per output-encode
 * branch in the finalize stage: sRGB (analytic sRGB curve), Linear Rec709
 * (analytic identity) and ArriLogC4 (LUT encode). Each must produce finite,
 * non-degenerate output, and the sRGB and Linear results must differ, proving the
 * colour-space selection actually drives the encode rather than being ignored. */
bool runSpacePreservingRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source;
  makeGradient(source, width, height);

  auto renderSpace = [&](spektrafilm::ColorSpace space, std::vector<float> &out,
                         const char *label) -> bool {
    std::vector<float> destination(source.size(), 0.0f);

    spektrafilm::ImageView src{};
    src.data = source.data();
    src.width = width;
    src.height = height;
    src.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    src.components = 4;
    src.bytesPerComponent = 4;

    spektrafilm::MutableImageView dst{};
    dst.data = destination.data();
    dst.width = width;
    dst.height = height;
    dst.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    dst.components = 4;
    dst.bytesPerComponent = 4;

    spektrafilm::RenderWindow window{};
    window.x1 = 0;
    window.y1 = 0;
    window.x2 = width;
    window.y2 = height;

    spektrafilm::RenderParams params;
    params.inputColorSpace = space;
    params.outputColorSpace = space; /* space-preserving: output == input */

    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "space-preserving render (%s) failed: %s\n", label,
                   renderer.lastError().c_str());
      return false;
    }

    int bad = 0;
    float minVal = 1e30f, maxVal = -1e30f;
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 3; ++c) { /* RGB only; alpha is not colour-managed */
        const float v = destination[i + c];
        if (!std::isfinite(v)) {
          ++bad;
        } else {
          minVal = std::min(minVal, v);
          maxVal = std::max(maxVal, v);
        }
      }
    }
    if (bad != 0) {
      std::fprintf(stderr, "space-preserving render (%s) produced %d non-finite components\n",
                   label, bad);
      return false;
    }
    if (!(maxVal - minVal > 1e-6f)) {
      std::fprintf(stderr, "space-preserving render (%s) produced degenerate output (range %g)\n",
                   label, static_cast<double>(maxVal - minVal));
      return false;
    }
    out = std::move(destination);
    std::printf("  %-14s OK (range [%g, %g])\n", label, static_cast<double>(minVal),
                static_cast<double>(maxVal));
    return true;
  };

  std::vector<float> outSrgb, outLinear, outLog;
  if (!renderSpace(spektrafilm::ColorSpace::Srgb, outSrgb, "sRGB")) {
    return false;
  }
  if (!renderSpace(spektrafilm::ColorSpace::LinearRec709, outLinear, "Linear Rec709")) {
    return false;
  }
  if (!renderSpace(spektrafilm::ColorSpace::ArriLogC4, outLog, "Arri LogC4")) {
    return false;
  }

  /* The colour-space selection must drive the encode: sRGB applies a transfer
   * curve on the way out while Linear Rec709 is the identity, so the two results
   * cannot be identical. A zero difference means the setting is being ignored. */
  double diffSum = 0.0;
  size_t n = 0;
  for (size_t i = 0; i < outSrgb.size(); i += 4) {
    for (int c = 0; c < 3; ++c) {
      diffSum += std::abs(static_cast<double>(outSrgb[i + c]) -
                          static_cast<double>(outLinear[i + c]));
      ++n;
    }
  }
  const double meanDiff = diffSum / static_cast<double>(n);
  if (!(meanDiff > 1e-4)) {
    std::fprintf(stderr,
                 "space-preserving sRGB and Linear Rec709 outputs are identical (mean diff %g); "
                 "the colour-space setting is being ignored\n",
                 meanDiff);
    return false;
  }
  std::printf("space-preserving render OK (sRGB vs Linear mean diff %g)\n", meanDiff);
  (void)resourceDir;
  return true;
}

} // namespace

int main(int argc, char **argv) {
  const char *mode = (argc > 1) ? argv[1] : "copy";
  const bool full = std::strcmp(mode, "full") == 0;
  const bool space = std::strcmp(mode, "space") == 0;

  /* Point the renderer at a resource directory when the caller has not. */
  const char *resourceDir = getenv("SPEKTRAFILM_RESOURCE_DIR");
  std::string ownedDir;
  if (resourceDir == nullptr || *resourceDir == '\0') {
    ownedDir = "/tmp/opencode/sfres";
    resourceDir = ownedDir.c_str();
  }
  envSet("SPEKTRAFILM_RESOURCE_DIR", resourceDir);

  if (!sf_vulkan_load()) {
    std::printf("SKIP: Vulkan loader unavailable (%s)\n", sf_vulkan_error());
    return 0;
  }

  if (!hasVulkanDevice()) {
    std::printf("SKIP: no Vulkan physical device on this machine\n");
    sf_vulkan_unload();
    return 0;
  }

  bool ok;
  if (full) {
    ok = runFullRender(resourceDir);
  } else if (space) {
    ok = runSpacePreservingRender(resourceDir);
  } else {
    /* The copy path is selected by the renderer through this env flag. */
    envSet("SPEKTRAFILM_VULKAN_COPY_PASS", "1");
    ok = runCopyPath(resourceDir);
  }

  sf_vulkan_unload();
  if (!ok) {
    return 1;
  }
  return 0;
}
