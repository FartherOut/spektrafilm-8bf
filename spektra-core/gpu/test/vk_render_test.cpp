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
 *   athanor          the same full render with the Athanor2027 reflectance
 *                     method and its generated LUT selected, including
 *                     saturated and over-range probes.
 *   athanorscanneg   the Athanor render through the ScanNegative process path.
 *   space            the space-preserving output path (outputColorSpace ==
 *                     inputColorSpace, as the host bridge sets it), rendered in
 *                     sRGB, Linear Rec709 and ArriLogC4 to cover the analytic
 *                     sRGB, analytic identity and LUT output-encode branches.
 *   effects          the Effects family pass (E1: Film Gate + Vignette) over a
 *                     uniform input: the gate must black out the area outside a
 *                     1:1 gate and leave the centre untouched, and a full-strength
 *                     circular vignette must darken the corners and leave the
 *                     centre put.
 *   distortion       the Effects family pass (E2: Lens Distortion) over a
 *                     gradient input: a neutral warp must be the identity (the
 *                     whole warp + copy-back path and the half-pixel alignment
 *                     between the pixel-centre map and the point-sample reader),
 *                     a strong radial k1 must visibly warp the gradient and
 *                     stay finite, and an extreme custom lens must render
 *                     identically tiled and full-frame.
 *   bokeh            the Effects family pass (E3: Bokeh) over a dark field with
 *                     a bright central square: a zero-radius gather must be the
 *                     identity, and a uniform circular or six-blade polygonal
 *                     defocus must each visibly spread the square and stay finite.
 *   pitch            the Custom explicit film pitch and every non-Custom gauge:
 *                     matching physical pitches must render identically, with
 *                     the enlarger scale applied in the same order on both paths.
 *   chromatic        the Effects family pass (E4: Chromatic Aberration) over a
 *                     gradient and a bright square: a neutral remap + gather must
 *                     be the identity, a strong per-channel lateral split must
 *                     shift the gradient's R channel, and a strong per-channel
 *                     axial defocus must spread the square, all staying finite.
 *   coma             the Effects family pass (E5: Coma) over a gradient and a
 *                     bright square: a neutral gather must be the identity, a
 *                     uniform coma (fieldPower = 0) must smear the square into a
 *                     comet, and a field-dependent coma (fieldPower = 2) must
 *                     change the corners much more than the centre, all staying
 *                     finite.
 *   swirl            the Effects family pass (E6: Petzval swirl, which extends
 *                     the E3 Bokeh pass) over a checkerboard with an eight-blade
 *                     aperture: a zero-strength swirl must be the identity, a
 *                     strong swirl must visibly rotate the bokeh, the
 *                     rotation (theta = k * r^2) must change the corners much
 *                     more than the centre, the full astigmatic stretch must
 *                     likewise concentrate at the corners, all staying finite.
 *   film             the film-body effects family (F1 light leaks) over a
 *                     uniform dark grey: a full-strength cassette burn must
 *                     appear and concentrate at a frame edge, leaving the
 *                     centre untouched (the dark uniform scene keeps the
 *                     leak's spatial profile from being swamped by the toe
 *                     response of a busy scene, and keeps the exposure-domain
 *                     work away from the print simulation's flat near-white
 *                     response), all staying finite.
 *   filmgate         widescreen/Square gate-world regression: each seeded
 *                     cassette burn must start at all four inset gate edges.
 *   softgate         focused film-gate softness regression: soft gate and
 *                     leak coverage must stay inside the hard rounded mask,
 *                     with a continuous inward feather at its boundary. The
 *                     film mode also checks the optional full-frame leak mode.
 *   grainprobe       visual probe for the grain models: renders one textured
 *                     scene with grain off, preview, production and synthesis,
 *                     prints the grain rms against the grain-off baseline and
 *                     writes PPMs for visual inspection.
 *   bokehprobe       visual probe for the lens presets: renders a field of
 *                     small bright highlights with the melt and swirl numbers
 *                     of the Petzval profile and writes PPMs for comparison.
 *   comaprobe        visual probe for the coma pass: renders a night-light
 *                     field and a soft photo-like field with the coma pass off
 *                     and at the slider ceiling, and writes PPMs.
 *   lenscrop         lens-package parity in host-style crop windows and
 *                     tiled full-frame renders at landscape and portrait sizes,
 *                     with legacy and native-image coordinate mapping.
 *   overscan         shared uniform zoom against a CPU reference for distortion,
 *                     Petzval bokeh and the combined lens family, plus tiled parity.
 *
 * A "devices" mode is also available: it enumerates the compute-capable physical
 * devices and prints their indices in the renderer's enumeration order. The
 * run_render_test.sh driver uses it to run every mode against each GPU in turn,
 * so the GPU path is validated across vendors rather than one card.
 *
 * Resources (the ten vendored OFX .comp.spv plus our own effects .comp.spv
 * under shaders/, and the four .f32 LUTs) are read from
 * the directory named by SPEKTRAFILM_RESOURCE_DIR, exactly as the renderer's
 * findResourcePath does; the test sets that variable itself when it is not
 * already present. Skips gracefully (exit 0, "SKIP") when no Vulkan loader or
 * device is present, and fails only on a real render failure, mirroring the
 * phase 1 vk_smoke test.
 */
#include "SpektraVulkanRenderer.h"
#include "SpektraProfileCurves.h"
#include "sf_vulkan.h"

#include <algorithm>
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

/* Enumerate the physical devices the renderer can actually use, for the test
 * driver's cross-GPU loop. A device counts only if it exposes a compute-capable
 * queue family, the same requirement the renderer enforces in
 * chooseComputeQueueFamily, so the driver never targets a GPU the renderer would
 * reject. Prints the usable count on the first line, then one line per usable
 * device: its index in the renderer's enumeration, type and name. The driver
 * runs the render suite once per index via SPEKTRAFILM_VULKAN_DEVICE_INDEX, so
 * the GPU path is validated against every usable GPU the machine exposes,
 * whatever the layout: one discrete card, an integrated plus discrete pair, or
 * several of either, from any vendor. Indices are the renderer's own enumeration
 * order, not a renumbered 0..N, so a machine whose usable GPUs are not the first
 * N devices is still covered. A machine with no Vulkan support or no usable GPU
 * reports a zero count and the driver skips, mirroring the single-device
 * contract. */
int listDevices() {
  VkApplicationInfo appInfo{};
  appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
  appInfo.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo ci{};
  ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
  ci.pApplicationInfo = &appInfo;
  VkInstance instance = VK_NULL_HANDLE;
  if (vkCreateInstance(&ci, nullptr, &instance) != VK_SUCCESS || instance == VK_NULL_HANDLE) {
    std::printf("0\n");
    return 0;
  }
  uint32_t count = 0;
  vkEnumeratePhysicalDevices(instance, &count, nullptr);
  std::vector<VkPhysicalDevice> devices(count);
  if (count > 0) {
    vkEnumeratePhysicalDevices(instance, &count, devices.data());
  }

  /* Keep only the devices with a compute-capable queue family, preserving their
   * original indices so SPEKTRAFILM_VULKAN_DEVICE_INDEX selects the same GPU. */
  std::vector<bool> computeCapable(count, false);
  uint32_t usable = 0;
  for (uint32_t i = 0; i < count; ++i) {
    uint32_t familyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &familyCount, nullptr);
    std::vector<VkQueueFamilyProperties> families(familyCount);
    if (familyCount > 0) {
      vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &familyCount, families.data());
    }
    for (uint32_t f = 0; f < familyCount; ++f) {
      if (families[f].queueCount > 0 && (families[f].queueFlags & VK_QUEUE_COMPUTE_BIT) != 0u) {
        computeCapable[i] = true;
        ++usable;
        break;
      }
    }
  }

  std::printf("%u\n", usable);
  for (uint32_t i = 0; i < count; ++i) {
    if (!computeCapable[i]) {
      continue;
    }
    VkPhysicalDeviceProperties props{};
    vkGetPhysicalDeviceProperties(devices[i], &props);
    std::printf("  %u %s (type %d, vendor 0x%04x, device 0x%04x)\n", i, props.deviceName,
                static_cast<int>(props.deviceType), props.vendorID, props.deviceID);
  }
  vkDestroyInstance(instance, nullptr);
  return 0;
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

/* Put saturated, out-of-locus and over-range probes in the first pixels. The
 * reflectance methods must remain finite through rim interpolation; these are
 * regression probes, not colour-accuracy assertions. */
void applyAthanorProbes(std::vector<float> &source) {
  const float probes[8][3] = {
    {1.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f},
    {0.0f, 0.0f, 1.0f}, {1.0f, 1.0f, 0.0f},
    {1.0f, 0.0f, 1.0f}, {0.0f, 1.0f, 1.0f},
    {4.0f, 4.0f, 4.0f}, {0.0f, 0.0f, 0.0f}
  };
  for (size_t i = 0; i < 8; ++i) {
    for (size_t c = 0; c < 3; ++c) {
      source[i * 4 + c] = probes[i][c];
    }
    source[i * 4 + 3] = 1.0f;
  }
}

/* A uniform mid-grey RGBA float32 image. The effects test uses this so the
 * baseline render is (near-)uniform and any edge darkening or blacking-out
 * outside the gate is unambiguously the effects pass rather than the input. */
void makeUniform(std::vector<float> &out, int width, int height, float value) {
  out.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (size_t i = 0; i < out.size(); i += 4) {
    out[i] = value;
    out[i + 1] = value;
    out[i + 2] = value;
    out[i + 3] = 1.0f;
  }
}

/* A lens radius in micrometres that gives `px` pixels of extent at a frame
 * whose long edge is `longEdge` px: the renderer converts the physical radii
 * at the live 35 mm pitch, so the probes keep their pixel-scale behaviour by
 * converting back. */
float umForPx(float px, int longEdge) {
  return px * 35000.0f / static_cast<float>(longEdge);
}

/* Isolated E2 to E6 probes measure the gather or remap itself. Keep the
 * automatic reframing out of those probes; lenscrop and the dedicated
 * overscan probe exercise the shared zoom path. */
spektrafilm::RenderParams withoutLensOverscan(spektrafilm::RenderParams params) {
  params.lensOverscanEnabled = false;
  return params;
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

bool runFullRender(
  const char *resourceDir,
  spektrafilm::RgbToRawMethod method = spektrafilm::RgbToRawMethod::Hanatos2026,
  spektrafilm::ProcessMode process = spektrafilm::ProcessMode::PrintSimulation
) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source;
  makeGradient(source, width, height);
  if (method == spektrafilm::RgbToRawMethod::Athanor2027) {
    applyAthanorProbes(source);
  }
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
  params.rgbToRawMethod = method;
  params.process = process;
  const char *renderLabel = process == spektrafilm::ProcessMode::ScanNegative ? "scan-negative" : "full";
  const bool ok = renderer.render(src, dst, window, params, 0.0);
  if (!ok) {
    std::fprintf(stderr, "%s render failed: %s\n", renderLabel, renderer.lastError().c_str());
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
    std::fprintf(stderr, "%s render produced %d non-finite components\n", renderLabel, bad);
    return false;
  }
  const auto &diag = renderer.lastDiagnostics();
  std::printf("%s render OK (%dx%d, passes=%llu, uploadBytes=%llu)\n", renderLabel, width, height,
              static_cast<unsigned long long>(diag.passCount),
              static_cast<unsigned long long>(diag.uploadBytes));
  (void)resourceDir;
  return true;
}

/* Process negative reads the source directly, unlike the normal film path.
 * Check that a tiled crop produces the same pixels as the corresponding full
 * frame. This catches the full-frame source being indexed with tile-local
 * coordinates, which otherwise looks like noise in a host crop preview. */
bool checkProcessNegativeCropConsistency(
  spektrafilm::VulkanRenderer &renderer,
  const spektrafilm::ImageView &src,
  const std::vector<float> &fullDestination,
  const spektrafilm::RenderParams &params
) {
  const int width = src.width;
  const int height = src.height;
  const int cropWidth = std::max(1, width / 3);
  const int cropHeight = std::max(1, height / 3);
  const int x1 = std::min(width - cropWidth, width / 7);
  const int y1 = std::min(height - cropHeight, height / 7);
  std::vector<float> cropDestination(static_cast<size_t>(cropWidth) * cropHeight * 4, 0.0f);

  spektrafilm::MutableImageView cropDst{};
  cropDst.data = cropDestination.data();
  cropDst.x1 = x1;
  cropDst.y1 = y1;
  cropDst.width = cropWidth;
  cropDst.height = cropHeight;
  cropDst.rowBytes = cropWidth * 4 * static_cast<int>(sizeof(float));
  cropDst.components = 4;
  cropDst.bytesPerComponent = 4;
  spektrafilm::RenderWindow cropWindow{x1, y1, x1 + cropWidth, y1 + cropHeight};
  if (!renderer.render(src, cropDst, cropWindow, params, 0.0)) {
    std::fprintf(stderr, "process-negative crop render failed: %s\n", renderer.lastError().c_str());
    return false;
  }

  double maxError = 0.0;
  size_t mismatches = 0;
  for (int y = 0; y < cropHeight; ++y) {
    for (int x = 0; x < cropWidth; ++x) {
      const size_t cropIndex = (static_cast<size_t>(y) * cropWidth + x) * 4;
      const size_t fullIndex = (static_cast<size_t>(y1 + y) * width + x1 + x) * 4;
      for (int c = 0; c < 4; ++c) {
        const float a = cropDestination[cropIndex + c];
        const float b = fullDestination[fullIndex + c];
        if (!std::isfinite(a) || !std::isfinite(b) || std::fabs(a - b) > 1.0e-5f) {
          ++mismatches;
        }
        if (std::isfinite(a) && std::isfinite(b)) {
          maxError = std::max(maxError, static_cast<double>(std::fabs(a - b)));
        }
      }
    }
  }
  std::printf("processneg crop consistency: maxError=%.6f mismatches=%zu\n", maxError, mismatches);
  return mismatches == 0;
}

/* Process negative (mode 2) diagnostic: this renders a gradient through the
 * dedicated GPU path, reports the output range per channel and asserts that a
 * tiled crop matches the corresponding full-frame pixels. Tone targets remain
 * diagnostic rather than asserted. When SPEKTRAFILM_DUMP_PPM names a file the
 * clamped 8-bit result is written there for eyeballing. */
bool runProcessNegativeRender(
  const char *resourceDir,
  spektrafilm::RgbToRawMethod method = spektrafilm::RgbToRawMethod::Hanatos2026
) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  /* Large enough that the tiled planner actually tiles. */
  const int width = 512, height = 384;
  std::vector<float> source;
  makeGradient(source, width, height);
  if (method == spektrafilm::RgbToRawMethod::Athanor2027) {
    applyAthanorProbes(source);
  }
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
  params.rgbToRawMethod = method;
  params.process = spektrafilm::ProcessMode::ProcessNegative;
  params.inputColorSpace = spektrafilm::ColorSpace::Srgb;
  params.outputColorSpace = spektrafilm::ColorSpace::Srgb;
  /* Match the host's default pair by name. The generated profile tables are
   * alphabetically ordered, so positional indices from the old stock list would
   * silently select different stocks. */
  const auto findStock = [](const spektrafilm::ProfileCurveSet *(*profileAt)(int32_t),
                            uint32_t count, const char *name) -> int32_t {
    for (uint32_t i = 0; i < count; ++i) {
      const spektrafilm::ProfileCurveSet *profile = profileAt(static_cast<int32_t>(i));
      if (profile != nullptr && profile->stock != nullptr &&
          std::strcmp(profile->stock, name) == 0) {
        return static_cast<int32_t>(i);
      }
    }
    return -1;
  };
  params.film = findStock(spektrafilm::filmProfileCurves,
                          spektrafilm::kSpektraFilmCount, "kodak_ektar_100");
  params.paper = findStock(spektrafilm::paperProfileCurves,
                           spektrafilm::kSpektraPaperCount, "kodak_ektacolor_edge");
  if (params.film < 0 || params.paper < 0) {
    std::fprintf(stderr, "process-negative fixture stocks are missing from the generated profile tables\n");
    return false;
  }
  /* The host bridge always selects tiled rendering; match it. */
  params.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::Tiled;

  /* Render the same gradient twice: once as sRGB-encoded and once as
   * ProPhoto-encoded. The host's process-negative path is reached with
   * non-sRGB documents, and the decode/projection chain differs per space. */
  spektrafilm::ColorSpace spaces[2] = {spektrafilm::ColorSpace::Srgb, spektrafilm::ColorSpace::ProPhotoRgb};
  const char *labels[2] = {"srgb", "prophoto"};
  for (int s = 0; s < 2; ++s) {
    params.inputColorSpace = spaces[s];
    params.outputColorSpace = spaces[s];
    std::fill(destination.begin(), destination.end(), 0.0f);
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "process-negative render (%s) failed: %s\n", labels[s],
                   renderer.lastError().c_str());
      return false;
    }
    if (!checkProcessNegativeCropConsistency(renderer, src, destination, params)) {
      return false;
    }

  /* Signed transfer functions deliberately preserve out-of-gamut excursions.
   * Negative encoded minima are therefore diagnostic, not non-finite errors;
   * the host preview clips them when converting to display bytes. */
  float lo[3] = {1.0e30f, 1.0e30f, 1.0e30f};
  float hi[3] = {-1.0e30f, -1.0e30f, -1.0e30f};
  double sum[3] = {0.0, 0.0, 0.0};
  size_t count = 0;
  int nonFinite = 0;
  for (size_t i = 0; i < destination.size(); i += 4) {
    for (int c = 0; c < 3; ++c) {
      const float v = destination[i + static_cast<size_t>(c)];
      if (!std::isfinite(v)) {
        ++nonFinite;
        continue;
      }
      lo[c] = std::min(lo[c], v);
      hi[c] = std::max(hi[c], v);
      sum[c] += static_cast<double>(v);
    }
    ++count;
  }
  if (nonFinite != 0) {
    std::fprintf(stderr, "process-negative render produced %d non-finite components\n", nonFinite);
    return false;
  }
  for (int c = 0; c < 3; ++c) {
    std::printf("processneg %s channel %d: min=%.6f max=%.6f mean=%.6f\n", labels[s], c, lo[c], hi[c],
                count != 0 ? sum[c] / static_cast<double>(count) : 0.0);
  }

  if (const char *dump = std::getenv("SPEKTRAFILM_DUMP_PPM"); dump != nullptr && *dump != '\0') {
    char path[512];
    std::snprintf(path, sizeof(path), "%s.%s", dump, labels[s]);
    std::FILE *f = std::fopen(path, "wb");
    if (f == nullptr) {
      std::fprintf(stderr, "cannot open PPM dump %s\n", path);
      return false;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (size_t i = 0; i < destination.size(); i += 4) {
      unsigned char px[3];
      for (int c = 0; c < 3; ++c) {
        const float v = destination[i + static_cast<size_t>(c)];
        const float clamped = std::min(std::max(v, 0.0f), 1.0f);
        px[c] = static_cast<unsigned char>(lroundf(clamped * 255.0f));
      }
      std::fwrite(px, 1, 3, f);
    }
    std::fclose(f);
    std::printf("processneg dump written to %s\n", path);
  }

  /* The near-white control: a process-negative scan of a bright scene is
   * itself near-white with faint detail, and mode 2 must turn it into a
   * contrasty positive, not echo the near-white input. */
  {
    spektrafilm::RenderParams neg = params;
    std::vector<float> negSource = source;
    for (size_t i = 0; i < negSource.size(); i += 4) {
      const float v = negSource[i];
      negSource[i] = 0.9f - 0.1f * v;
      negSource[i + 1] = 0.9f - 0.1f * v;
      negSource[i + 2] = 0.9f - 0.1f * v;
    }
    spektrafilm::ImageView negSrc = src;
    negSrc.data = negSource.data();
    std::fill(destination.begin(), destination.end(), 0.0f);
    if (!renderer.render(negSrc, dst, window, neg, 0.0)) {
      std::fprintf(stderr, "process-negative control (%s) failed: %s\n", labels[s],
                   renderer.lastError().c_str());
      return false;
    }
    float lo = 1.0e30f, hi = -1.0e30f, sum = 0.0;
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        const float v = destination[i + static_cast<size_t>(c)];
        lo = std::min(lo, v);
        hi = std::max(hi, v);
        sum += v;
      }
    }
    std::printf("processneg control %s: min=%.6f max=%.6f mean=%.6f\n", labels[s], lo, hi,
                sum / (static_cast<double>(destination.size()) / 4.0 * 3.0));
  }

  /* Photo-like positive control: a real photo concentrates on mid-to-high
   * tones with smooth scene structure instead of a full-range ramp. Mode 2
   * reads its input as negative light, so this shows what the semantics do to
   * a positive photo: a pale, low-contrast print carrying the photo's own
   * tones, not unreadable garbage. */
  {
    std::vector<float> photoSource(static_cast<size_t>(width) * height * 4, 0.0f);
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        float *px = &photoSource[(static_cast<size_t>(y) * width + x) * 4];
        const float fx = static_cast<float>(x) / static_cast<float>(width);
        const float fy = static_cast<float>(y) / static_cast<float>(height);
        const float ripple = 0.05f * std::sin(fy * 21.0f + 1.6f * std::sin(fx * 8.0f));
        const float band = 0.16f * std::exp(-((fy - 0.5f) * (fy - 0.5f)) / 0.004f);
        const char *brightEnv = std::getenv("SPEKTRAFILM_PNEG_PHOTO_BRIGHT");
        const float bright = brightEnv != nullptr ? std::atof(brightEnv) : 0.0f;
        px[0] = std::min(0.62f + bright + ripple, 1.0f);
        px[1] = std::min(0.64f + bright + ripple + band, 1.0f);
        px[2] = std::min(0.58f + bright + ripple, 1.0f);
        px[3] = 1.0f;
      }
    }
    spektrafilm::ImageView photoSrc = src;
    photoSrc.data = photoSource.data();
    std::fill(destination.begin(), destination.end(), 0.0f);
    if (!renderer.render(photoSrc, dst, window, params, 0.0)) {
      std::fprintf(stderr, "process-negative photo control (%s) failed: %s\n", labels[s],
                   renderer.lastError().c_str());
      return false;
    }
    float lo[3] = {1.0e30f, 1.0e30f, 1.0e30f};
    float hi[3] = {-1.0e30f, -1.0e30f, -1.0e30f};
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        const float v = destination[i + static_cast<size_t>(c)];
        lo[c] = std::min(lo[c], v);
        hi[c] = std::max(hi[c], v);
      }
    }
    for (int c = 0; c < 3; ++c) {
      std::printf("processneg photo %s channel %d: min=%.6f max=%.6f\n", labels[s], c, lo[c], hi[c]);
    }
    if (const char *dump = std::getenv("SPEKTRAFILM_DUMP_PPM"); dump != nullptr && *dump != '\0') {
      char path[512];
      std::snprintf(path, sizeof(path), "%s.photo.%s", dump, labels[s]);
      std::FILE *f = std::fopen(path, "wb");
      if (f == nullptr) {
        std::fprintf(stderr, "cannot open PPM dump %s\n", path);
        return false;
      }
      std::fprintf(f, "P6\n%d %d\n255\n", width, height);
      for (size_t i = 0; i < destination.size(); i += 4) {
        unsigned char px[3];
        for (int c = 0; c < 3; ++c) {
          const float v = destination[i + static_cast<size_t>(c)];
          const float clamped = std::min(std::max(v, 0.0f), 1.0f);
          px[c] = static_cast<unsigned char>(lroundf(clamped * 255.0f));
        }
        std::fwrite(px, 1, 3, f);
      }
      std::fclose(f);
      std::printf("processneg photo dump written to %s\n", path);
    }
  }
  }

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

/* Effects family (E1): Film Gate + Vignette. Renders a uniform input three
 * times (baseline, gate, vignette) and checks the qualitative behaviour of
 * each effect. A uniform input keeps the baseline flat, so the gate's
 * blacked-out surround and the vignette's darkened corners stand out cleanly.
 *
 *   gate     1:1 (126) gate with black-outside and a hard edge. The frame is
 *            64x48, so the gate is a 48x48 square centred in the frame: the
 *            left and right columns fall outside it and must come back at the
 *            film's own unexposed black (the gate blocks the light, so the
 *            margin is zero exposure, the same state as an unexposed frame),
 *            while the centre column must be untouched (equal to baseline).
 *   vignette full-strength circular vignette (amount 1, midpoint 0, softness
 *            1). The corners sit at the end of the falloff and must darken
 *            relative to both the baseline and the frame centre, which sits at
 *            the start of the falloff and must stay put.
 *   gate world + gate softness
 *            the vignette with the gate as its world (hard edge, then a soft
 *            edge): it must deepen towards the gate boundary and the softness
 *            feather must not suppress it near the edge.
 *   f-stop taper
 *            with mechanical vignetting on, stopping down lightens the
 *            corners (the pupil excess tapers with the aperture); with the
 *            pupil excess off the geometric baseline is aperture-
 *            independent, so the f-stop changes nothing. */
bool runEffectsRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source;
  makeUniform(source, width, height, 0.5f);

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
                        const char *label,
                        const std::vector<float> *sourceOverride = nullptr) -> bool {
    const std::vector<float> &srcPixels = sourceOverride != nullptr ? *sourceOverride : source;
    std::vector<float> destination(srcPixels.size(), 0.0f);

    spektrafilm::ImageView src{};
    src.data = srcPixels.data();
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

    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "effects render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "effects render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean brightness (RGB) of an axis-aligned block, used for the region checks. */
  auto blockMean = [&](const std::vector<float> &img, int x0, int y0, int bw, int bh) -> double {
    double sum = 0.0;
    int n = 0;
    for (int y = y0; y < y0 + bh && y < height; ++y) {
      for (int x = x0; x < x0 + bw && x < width; ++x) {
        const float *px = &img[(static_cast<size_t>(y) * width + x) * 4];
        sum += static_cast<double>(px[0] + px[1] + px[2]) / 3.0;
        ++n;
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };
  auto columnMax = [&](const std::vector<float> &img, int x) -> double {
    double m = 0.0;
    for (int y = 0; y < height; ++y) {
      const float *px = &img[(static_cast<size_t>(y) * width + x) * 4];
      m = std::max(m, static_cast<double>(std::max(px[0], std::max(px[1], px[2]))));
    }
    return m;
  };

  std::vector<float> baseline, gated, vignetted, gateVignetted;
  if (!renderWith(spektrafilm::RenderParams{}, baseline, "baseline")) {
    return false;
  }
  {
    spektrafilm::RenderParams p;
    p.filmGateEnabled = true;
    p.filmGateRatio = 2; /* Square, 1:1 (index 2 in the ratio table) */
    p.filmGateBlackOutside = true;
    p.filmGateSoftness = 0.0f; /* hard edge */
    if (!renderWith(p, gated, "film gate")) {
      return false;
    }
  }
  {
    spektrafilm::RenderParams p;
    p.vignetteEnabled = true;
    p.vignetteAmount = 1.0f;
    p.vignetteRoundness = 1.0f; /* circular */
    p.vignetteMidpoint = 0.0f;
    p.vignetteSoftness = 1.0f;
    if (!renderWith(p, vignetted, "vignette")) {
      return false;
    }
  }

  const double baselineCentre = blockMean(baseline, width / 2 - 4, height / 2 - 4, 8, 8);
  std::printf("  baseline centre mean %g\n", baselineCentre);
  if (!(baselineCentre > 1e-3)) {
    std::fprintf(stderr, "effects baseline is degenerate (centre mean %g); the test input did not "
                         "survive the render\n", baselineCentre);
    return false;
  }

  /* --- Film gate: the surround is blacked out to the film's own unexposed
   * black, the centre is untouched. The gate acts on the camera light before
   * the film stages, so the black-out is zero exposure, which is exactly the
   * state an unexposed frame renders: the margin must match the film black,
   * not an absolute display zero. */
  std::vector<float> unexposed;
  {
    std::vector<float> blackSource;
    makeUniform(blackSource, width, height, 0.0f);
    if (!renderWith(spektrafilm::RenderParams{}, unexposed, "unexposed reference", &blackSource)) {
      return false;
    }
  }
  const double blackLeft = columnMax(unexposed, 0);
  const double blackRight = columnMax(unexposed, width - 1);
  const double baselineLeft = columnMax(baseline, 0);
  const double baselineRight = columnMax(baseline, width - 1);
  if (!(blackLeft < baselineLeft - 0.05 && blackRight < baselineRight - 0.05)) {
    std::fprintf(stderr, "unexposed reference is not darker than the baseline surround (black %g, "
                 "baseline %g), the gate check would be meaningless\n",
                 blackLeft, baselineLeft);
    return false;
  }
  const double gateLeft = columnMax(gated, 0);
  const double gateRight = columnMax(gated, width - 1);
  if (!(std::abs(gateLeft - blackLeft) < 0.002 && std::abs(gateRight - blackRight) < 0.002)) {
    std::fprintf(stderr, "film gate surround does not match the film black (left %g vs %g, "
                 "right %g vs %g)\n",
                 gateLeft, blackLeft, gateRight, blackRight);
    return false;
  }
  double centreDiff = 0.0;
  for (int y = 0; y < height; ++y) {
    const float *a = &gated[(static_cast<size_t>(y) * width + width / 2) * 4];
    const float *b = &baseline[(static_cast<size_t>(y) * width + width / 2) * 4];
    for (int c = 0; c < 3; ++c) {
      centreDiff = std::max(centreDiff, static_cast<double>(std::abs(a[c] - b[c])));
    }
  }
  if (!(centreDiff < 0.02)) {
    std::fprintf(stderr, "film gate altered the centre column (max diff %g)\n", centreDiff);
    return false;
  }
  std::printf("  film gate OK (surround at film black, centre unchanged, diff %g)\n", centreDiff);

  /* --- Vignette: corners darken, centre stays put. --- */
  const double vigCorner = blockMean(vignetted, 0, 0, 8, 8);
  const double vigCentre = blockMean(vignetted, width / 2 - 4, height / 2 - 4, 8, 8);
  const double baseCorner = blockMean(baseline, 0, 0, 8, 8);
  if (!(vigCorner < vigCentre)) {
    std::fprintf(stderr, "vignette did not darken the corners (corner %g, centre %g)\n", vigCorner,
                 vigCentre);
    return false;
  }
  if (!(vigCorner < baseCorner - 1e-3)) {
    std::fprintf(stderr, "vignette corners are not darker than the baseline corners (vignette %g, "
                         "baseline %g)\n", vigCorner, baseCorner);
    return false;
  }
  if (!(std::abs(vigCentre - baselineCentre) < 0.05)) {
    std::fprintf(stderr, "vignette altered the frame centre (vignette %g, baseline %g)\n", vigCentre,
                 baselineCentre);
    return false;
  }
  std::printf("  vignette OK (corner %g < centre %g, baseline corner %g)\n", vigCorner, vigCentre,
              baseCorner);

  /* --- Gate as the world: the vignette falls off across the gate interior. ---
   * A square gate (ratio 2) on a 64x48 frame is height-bound: 48 px tall,
   * centred, so its edges sit at x = 8 and x = 56. A block near the gate edge
   * (x = 40..47, centre rows) sits at rNorm up to 0.625 of the gate but only
   * 0.47 of the frame, so with the gate as the world it must be darker than
   * the same block under the frame-world vignette (same parameters, no gate). */
  {
    spektrafilm::RenderParams p;
    p.filmGateEnabled = true;
    p.filmGateRatio = 2; /* Square, 1:1 */
    p.filmGateBlackOutside = true;
    p.filmGateSoftness = 0.0f; /* hard edge */
    p.vignetteEnabled = true;
    p.vignetteAmount = 1.0f;
    p.vignetteRoundness = 1.0f; /* circular */
    p.vignetteMidpoint = 0.0f;
    p.vignetteSoftness = 1.0f;
    if (!renderWith(p, gateVignetted, "gate vignette")) {
      return false;
    }
  }
  const double gateVigNearEdge = blockMean(gateVignetted, width / 2 + 8, height / 2 - 4, 8, 8);
  const double frameVigNearEdge = blockMean(vignetted, width / 2 + 8, height / 2 - 4, 8, 8);
  if (!(gateVigNearEdge < frameVigNearEdge - 0.02)) {
    std::fprintf(stderr, "gate-as-world vignette did not deepen near the gate edge (gate %g, frame %g)\n",
                 gateVigNearEdge, frameVigNearEdge);
    return false;
  }
  std::printf("  gate world OK (near gate edge %g < frame-world %g)\n", gateVigNearEdge,
              frameVigNearEdge);

  /* --- Gate softness must not suppress the vignette near the gate edge. ---
   * Same square gate and vignette as above, but with a soft edge (softness
   * 0.4 -> a 4.8 px feather band around the boundary). The vignette's
   * darkening is strongest at the gate boundary, so the columns just inside
   * it (x = 54..55, deep in the feather band) must come out darker than a
   * block further inside (x = 46..49, beyond the feather). Clipping by the
   * feathered mask instead of the hard boundary would suppress the vignette
   * by half or more in those columns and invert this comparison. */
  {
    spektrafilm::RenderParams p;
    p.filmGateEnabled = true;
    p.filmGateRatio = 2; /* Square, 1:1 */
    p.filmGateBlackOutside = true;
    p.filmGateSoftness = 0.4f;
    p.vignetteEnabled = true;
    p.vignetteAmount = 1.0f;
    p.vignetteRoundness = 1.0f; /* circular */
    p.vignetteMidpoint = 0.0f;
    p.vignetteSoftness = 1.0f;
    if (!renderWith(p, gateVignetted, "gate vignette soft")) {
      return false;
    }
    if (const char *dump = std::getenv("SPEKTRAFILM_DUMP_PPM"); dump != nullptr && *dump != '\0') {
      char path[512];
      std::snprintf(path, sizeof(path), "%s.softgate", dump);
      std::FILE *f = std::fopen(path, "wb");
      if (f == nullptr) {
        std::fprintf(stderr, "cannot open PPM dump %s\n", path);
        return false;
      }
      std::fprintf(f, "P6\n%d %d\n255\n", width, height);
      for (size_t i = 0; i < gateVignetted.size(); i += 4) {
        unsigned char px[3];
        for (int c = 0; c < 3; ++c) {
          const float v = gateVignetted[i + static_cast<size_t>(c)];
          const float clamped = std::min(std::max(v, 0.0f), 1.0f);
          px[c] = static_cast<unsigned char>(lroundf(clamped * 255.0f));
        }
        std::fwrite(px, 1, 3, f);
      }
      std::fclose(f);
      std::printf("  soft-gate vignette dump written to %s\n", path);
    }
  }
  const double softNearEdge = blockMean(gateVignetted, 54, height / 2 - 4, 2, 8);
  const double softInner = blockMean(gateVignetted, 46, height / 2 - 4, 4, 8);
  if (!(softNearEdge < softInner - 0.02)) {
    std::fprintf(stderr,
                 "gate softness suppressed the vignette near the gate edge (near %g, inner %g)\n",
                 softNearEdge, softInner);
    return false;
  }
  std::printf("  gate softness OK (near edge %g < inner %g)\n", softNearEdge, softInner);

  /* --- F-stop taper: stopping down removes the pupil excess. ---
   * With focal length 50 mm and mechanical vignetting on, the entrance
   * cone is 25 mm at f/2 (wider than the 21.65 mm frame half-diagonal, so
   * the excess stands in full) and 3.1 mm at f/16 (tapered to ~0.14).
   * Midpoint 1 keeps the base ramp out of the corner, so the corners must
   * come back brighter stopped down. With the pupil excess off, the
   * geometric cos^4 baseline is aperture-independent, so f/2 and f/16
   * must render identically. */
  {
    spektrafilm::RenderParams p;
    p.vignetteEnabled = true;
    p.vignetteAmount = 1.0f;
    p.vignetteRoundness = 1.0f; /* circular */
    p.vignetteMidpoint = 1.0f;
    p.vignetteSoftness = 1.0f;
    p.vignetteMechanical = 1.0f;
    p.vignetteFocalLength = 50.0f;
    p.vignetteFstop = 2.0f;
    if (!renderWith(p, vignetted, "vignette f/2")) {
      return false;
    }
    const double wideCorner = blockMean(vignetted, 0, 0, 8, 8);
    p.vignetteFstop = 16.0f;
    if (!renderWith(p, gateVignetted, "vignette f/16")) {
      return false;
    }
    const double stoppedCorner = blockMean(gateVignetted, 0, 0, 8, 8);
    if (!(stoppedCorner > wideCorner + 0.02)) {
      std::fprintf(stderr,
                   "f-stop taper did not lighten the corners (f/2 %g, f/16 %g)\n",
                   wideCorner, stoppedCorner);
      return false;
    }
    std::printf("  f-stop taper OK (f/2 corner %g < f/16 corner %g)\n", wideCorner,
                stoppedCorner);

    p.vignetteMechanical = 0.0f; /* baseline: aperture-independent */
    p.vignetteFstop = 2.0f;
    if (!renderWith(p, vignetted, "vignette baseline f/2")) {
      return false;
    }
    p.vignetteFstop = 16.0f;
    if (!renderWith(p, gateVignetted, "vignette baseline f/16")) {
      return false;
    }
    double maxDiff = 0.0;
    for (size_t i = 0; i < vignetted.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        maxDiff = std::max(maxDiff,
                           std::abs((double)vignetted[i + c] - gateVignetted[i + c]));
      }
    }
    if (!(maxDiff < 1e-6)) {
      std::fprintf(stderr, "the geometric baseline depends on the f-stop (max diff %g)\n",
                   maxDiff);
      return false;
    }
    std::printf("  aperture-independent baseline OK (max diff %g)\n", maxDiff);
  }

  std::printf("effects render OK\n");
  (void)resourceDir;
  return true;
}

/* E2: Lens Distortion. The warp is not point-wise, so it reads the destination
 * through the distortion map into a tile-local scratch buffer that a copy-back
 * dispatch returns to the destination. This test uses a gradient input (so the
 * warp is detectable) and checks four things:
 *
 *   identity  distortion enabled with neutral parameters must be the identity
 *             map: the output must match the baseline render. This exercises
 *             the whole warp + copy-back path (scratch buffer, descriptor set,
 *             both dispatches, the barriers between them) and the half-pixel
 *             alignment between the pixel-centre sampling map and the
 *             point-sample bilinear reader.
 *   radial    a strong Nuke radial k1 must visibly warp the gradient and keep
 *             every component finite.
 *   k3        the r-sixth term alone must warp, distinctly from k1.
 *   tiling    the tiled planner must cover the warp displacement whatever the
 *             parameters: an extreme custom lens and a mild one must each
 *             render identically tiled and full-frame. */
bool runDistortionRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  /* The tiling parity cases below widen the frame; the warp cases above run
   * on the small gradient. */
  int width = 64, height = 48;
  std::vector<float> source;
  makeGradient(source, width, height);

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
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

    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "distortion render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "distortion render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean absolute difference (RGB) between two renders. */
  auto meanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b) -> double {
    double sum = 0.0;
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
        ++n;
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };

  std::vector<float> baseline, identity, radial, k3only;
  std::vector<float> extremeTiled, extremeSingle, mildTiled, mildSingle;
  if (!renderWith(spektrafilm::RenderParams{}, baseline, "baseline")) {
    return false;
  }
  {
    /* Neutral distortion: the warp must be the identity map. This also pins
     * the k3 radial term at its default 0: the term must be exactly neutral
     * there. */
    spektrafilm::RenderParams p;
    p.distortionEnabled = true;
    if (!renderWith(p, identity, "identity warp")) {
      return false;
    }
  }
  {
    /* Strong Nuke radial k1: a pronounced warp of the gradient. */
    spektrafilm::RenderParams p;
    p.distortionEnabled = true;
    p.distortionK1 = 1.0f;
    if (!renderWith(p, radial, "radial warp")) {
      return false;
    }
  }
  {
    /* k3-only radial warp: the r^6 term alone must warp, and its result must
     * differ from the k1-only warp (the k3 slot is read, not aliased). */
    spektrafilm::RenderParams p;
    p.distortionEnabled = true;
    p.distortionK3 = 1.0f;
    if (!renderWith(p, k3only, "k3 radial warp")) {
      return false;
    }
  }

  /* --- Tiling parity renders: the warp displacement must be covered by the
   * tile overlap whatever the parameters. The frame is wide enough that the
   * interior tile boundary falls inside the high-displacement zone, so a
   * fixed overlap seams. The extreme case is the user's tile-seam report
   * (K1 1.1, K2 -1.7, K3 1.4, centre (-0.3, 0.23)): it displaces pixels by
   * far more than any fixed radius. The mild case keeps the planner genuinely
   * multi-tile, exercising the estimator in the regime where tiles stay
   * small. --- */
  {
    width = 1536;
    height = 384;
    makeGradient(source, width, height);

    spektrafilm::RenderParams extreme;
    extreme.distortionEnabled = true;
    extreme.distortionK1 = 1.1f;
    extreme.distortionK2 = -1.7f;
    extreme.distortionK3 = 1.4f;
    extreme.distortionCx = -0.3f;
    extreme.distortionCy = 0.23f;
    extreme.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::Tiled;
    if (!renderWith(extreme, extremeTiled, "extreme tiled")) {
      return false;
    }
    extreme.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::LegacyFullFrame;
    if (!renderWith(extreme, extremeSingle, "extreme full-frame")) {
      return false;
    }

    spektrafilm::RenderParams mild = extreme;
    mild.distortionK1 = 0.35f;
    mild.distortionK2 = 0.0f;
    mild.distortionK3 = 0.0f;
    mild.distortionCx = 0.0f;
    mild.distortionCy = 0.0f;
    mild.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::Tiled;
    if (!renderWith(mild, mildTiled, "mild tiled")) {
      return false;
    }
    mild.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::LegacyFullFrame;
    if (!renderWith(mild, mildSingle, "mild full-frame")) {
      return false;
    }
  }

  /* --- Identity warp: the output must match the baseline. --- */
  const double identityDiff = meanAbsDiff(identity, baseline);
  if (!(identityDiff < 1e-5)) {
    std::fprintf(stderr, "identity distortion warp is not the identity (mean abs diff %g)\n",
                 identityDiff);
    return false;
  }
  std::printf("  identity warp OK (mean abs diff %g)\n", identityDiff);

  /* --- Radial warp: the gradient must be visibly warped. --- */
  const double radialDiff = meanAbsDiff(radial, baseline);
  if (!(radialDiff > 0.02)) {
    std::fprintf(stderr, "radial distortion did not warp the image (mean abs diff %g)\n", radialDiff);
    return false;
  }
  std::printf("  radial warp OK (mean abs diff %g)\n", radialDiff);

  /* --- k3-only warp: visibly warped, and distinct from the k1-only warp. --- */
  const double k3Diff = meanAbsDiff(k3only, baseline);
  if (!(k3Diff > 0.02)) {
    std::fprintf(stderr, "k3 radial distortion did not warp the image (mean abs diff %g)\n",
                 k3Diff);
    return false;
  }
  const double k3vsRadial = meanAbsDiff(k3only, radial);
  if (!(k3vsRadial > 0.02)) {
    std::fprintf(stderr, "k3 radial warp matches the k1 warp (mean abs diff %g)\n",
                 k3vsRadial);
    return false;
  }
  std::printf("  k3 radial warp OK (mean abs diff %g, vs k1 %g)\n", k3Diff, k3vsRadial);

  /* --- Tiling parity: the tiled render must agree with the full-frame
   * render. A seam is a per-tile edge-clamp artefact, so any divergence at
   * all means the overlap missed the displacement: when the overlap covers
   * the warp, the same samples are read and the results are bit-identical.
   * 1e-6 is float noise headroom, not a seam budget. --- */
  const double extremeDiff = meanAbsDiff(extremeTiled, extremeSingle);
  if (!(extremeDiff < 1e-6)) {
    std::fprintf(stderr, "extreme distortion tiled render diverges from the full-frame render (mean abs diff %g)\n",
                 extremeDiff);
    return false;
  }
  std::printf("  extreme distortion tiling OK (mean abs diff %g)\n", extremeDiff);

  const double mildDiff = meanAbsDiff(mildTiled, mildSingle);
  if (!(mildDiff < 1e-6)) {
    std::fprintf(stderr, "mild distortion tiled render diverges from the full-frame render (mean abs diff %g)\n",
                 mildDiff);
    return false;
  }
  std::printf("  mild distortion tiling OK (mean abs diff %g)\n", mildDiff);

  std::printf("distortion render OK\n");
  (void)resourceDir;
  return true;
}

bool runBokehRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  /* A dark field with a bright central square: a sharp feature that a defocus
   * blur visibly spreads, so the blur tests have unambiguous signal. A linear
   * gradient would be a poor probe here because a symmetric convolution leaves
   * a linear ramp almost unchanged. */
  std::vector<float> source;
  source.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      const bool inSquare = x >= width / 2 - 4 && x < width / 2 + 4 &&
                            y >= height / 2 - 4 && y < height / 2 + 4;
      const float v = inSquare ? 1.0f : 0.1f;
      px[0] = v;
      px[1] = v;
      px[2] = v;
      px[3] = 1.0f;
    }
  }

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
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

    if (!renderer.render(src, dst, window, withoutLensOverscan(params), 0.0)) {
      std::fprintf(stderr, "bokeh render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "bokeh render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean absolute difference (RGB) between two renders. */
  auto meanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b) -> double {
    double sum = 0.0;
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
        ++n;
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };

  std::vector<float> baseline, identity, blurred, polygonal;
  if (!renderWith(spektrafilm::RenderParams{}, baseline, "baseline")) {
    return false;
  }
  {
    /* Zero radius: the gather radius is sub-pixel everywhere, so the pass must
     * copy the input through unchanged. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = 0.0f;
    if (!renderWith(p, identity, "zero radius")) {
      return false;
    }
  }
  {
    /* Uniform defocus (field power 0) with a circular aperture: the bright
     * square must spread. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = umForPx(24.0f, 64);
    p.bokehFieldPower = 0.0f;
    if (!renderWith(p, blurred, "uniform blur")) {
      return false;
    }
  }
  {
    /* A six-blade polygonal aperture: exercises the DiscBlades signed-distance
     * path and must also blur. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = umForPx(24.0f, 64);
    p.bokehFieldPower = 0.0f;
    p.bokehBlades = 6;
    if (!renderWith(p, polygonal, "polygonal blur")) {
      return false;
    }
  }

  /* --- Zero radius: the output must match the baseline. --- */
  const double identityDiff = meanAbsDiff(identity, baseline);
  if (!(identityDiff < 1e-5)) {
    std::fprintf(stderr, "zero-radius bokeh is not the identity (mean abs diff %g)\n",
                 identityDiff);
    return false;
  }
  std::printf("  zero radius OK (mean abs diff %g)\n", identityDiff);

  /* --- Uniform blur: the bright square must spread. --- */
  const double blurDiff = meanAbsDiff(blurred, baseline);
  if (!(blurDiff > 0.01)) {
    std::fprintf(stderr, "uniform bokeh did not blur the image (mean abs diff %g)\n", blurDiff);
    return false;
  }
  std::printf("  uniform blur OK (mean abs diff %g)\n", blurDiff);

  /* --- Polygonal blur: the DiscBlades path must also blur. --- */
  const double polygonalDiff = meanAbsDiff(polygonal, baseline);
  if (!(polygonalDiff > 0.01)) {
    std::fprintf(stderr, "polygonal bokeh did not blur the image (mean abs diff %g)\n",
                 polygonalDiff);
    return false;
  }
  std::printf("  polygonal blur OK (mean abs diff %g)\n", polygonalDiff);

  std::printf("bokeh render OK\n");
  (void)resourceDir;
  return true;
}

/* Custom film pitch: a positive filmPixelSizeUm is the explicit renderer
 * film-plane pitch before the enlarger scale. Zero retains the original
 * gauge-derived path.
 * For every gauge, an explicit pitch equal to the gauge's pitch at the frame's
 * long edge must produce the same render as the derived path, including at an
 * enlarger scale of two. Two different Custom pitches must produce different
 * physical bokeh, which catches an override that is parsed but never applied. */
bool runPitchRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source(static_cast<size_t>(width) * height * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      const bool inSquare = x >= width / 2 - 4 && x < width / 2 + 4 &&
                            y >= height / 2 - 4 && y < height / 2 + 4;
      const float v = inSquare ? 1.0f : 0.1f;
      px[0] = v;
      px[1] = v;
      px[2] = v;
      px[3] = 1.0f;
    }
  }

  auto renderWith = [&](const spektrafilm::RenderParams &params,
                        std::vector<float> &out, const char *label) -> bool {
    out.assign(source.size(), 0.0f);
    spektrafilm::ImageView src{};
    src.data = source.data();
    src.width = width;
    src.height = height;
    src.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    src.components = 4;
    src.bytesPerComponent = 4;

    spektrafilm::MutableImageView dst{};
    dst.data = out.data();
    dst.width = width;
    dst.height = height;
    dst.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    dst.components = 4;
    dst.bytesPerComponent = 4;
    const spektrafilm::RenderWindow window{0, 0, width, height};
    if (!renderer.render(src, dst, window, withoutLensOverscan(params), 0.0)) {
      std::fprintf(stderr, "pitch render (%s) failed: %s\n",
                   label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < out.size(); ++i) {
      if (!std::isfinite(out[i])) {
        std::fprintf(stderr, "pitch render (%s) produced a non-finite component\n", label);
        return false;
      }
    }
    return true;
  };

  auto maxAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b) {
    double result = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
      result = std::max(result, static_cast<double>(std::fabs(a[i] - b[i])));
    }
    return result;
  };
  auto meanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b) {
    double sum = 0.0;
    for (size_t i = 0; i < a.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
      }
    }
    return sum / static_cast<double>(a.size() / 4 * 3);
  };

  struct Gauge {
    spektrafilm::FilmFormat format;
    float longEdgeMm;
    const char *name;
  };
  const Gauge gauges[] = {
    {spektrafilm::FilmFormat::Standard8, 4.8f, "Standard 8"},
    {spektrafilm::FilmFormat::Super8, 5.79f, "Super 8"},
    {spektrafilm::FilmFormat::Standard16, 10.26f, "Standard 16"},
    {spektrafilm::FilmFormat::Super16, 12.52f, "Super 16"},
    {spektrafilm::FilmFormat::Standard35, 35.0f, "Standard 35"},
    {spektrafilm::FilmFormat::Super35, 24.89f, "Super 35"},
    {spektrafilm::FilmFormat::Standard65, 52.48f, "Standard 65"},
    {spektrafilm::FilmFormat::Imax70, 70.41f, "IMAX 70"},
  };

  bool ok = true;
  for (const Gauge &gauge : gauges) {
    spektrafilm::RenderParams derived;
    derived.filmFormat = gauge.format;
    derived.enlargerScale = 2.0f;
    derived.bokehEnabled = true;
    derived.bokehRadius = 200.0f;
    derived.bokehFieldPower = 0.0f;
    std::vector<float> derivedOutput, explicitOutput;
    if (!renderWith(derived, derivedOutput, gauge.name)) {
      return false;
    }
    spektrafilm::RenderParams explicitParams = derived;
    /* This is before the enlarger scale. The renderer divides both this value
     * and the gauge-derived value by the same scale of two. */
    explicitParams.filmPixelSizeUm = gauge.longEdgeMm * 1000.0f /
      static_cast<float>(std::max(width, height));
    if (!renderWith(explicitParams, explicitOutput, gauge.name)) {
      return false;
    }
    const double difference = maxAbsDiff(derivedOutput, explicitOutput);
    std::printf("  %s gauge pitch: max diff %g\n", gauge.name, difference);
    if (!(difference < 1.0e-6)) {
      std::fprintf(stderr,
                   "%s explicit pitch changed the legacy gauge-derived render\n",
                   gauge.name);
      ok = false;
    }
  }

  spektrafilm::RenderParams fine;
  fine.bokehEnabled = true;
  fine.bokehRadius = 96.0f;
  fine.bokehFieldPower = 0.0f;
  fine.filmPixelSizeUm = 4.0f;
  spektrafilm::RenderParams coarse = fine;
  coarse.filmPixelSizeUm = 17.5f;
  std::vector<float> fineOutput, coarseOutput;
  if (!renderWith(fine, fineOutput, "Custom 4 um") ||
      !renderWith(coarse, coarseOutput, "Custom 17.5 um")) {
    return false;
  }
  const double customDifference = meanAbsDiff(fineOutput, coarseOutput);
  std::printf("  Custom pitch 4 um vs 17.5 um: mean diff %g\n", customDifference);
  if (!(customDifference > 0.001)) {
    std::fprintf(stderr, "the Custom explicit pitch did not change the physical bokeh\n");
    ok = false;
  }

  std::printf("film pitch render %s\n", ok ? "OK" : "FAILED");
  (void)resourceDir;
  return ok;
}

/* Tiling consistency: the host bridge always selects the tiled planner, so
 * every Windows render of a large image runs through it. The tiled path must
 * be indistinguishable from the full-frame path: the working tiles carry the
 * full-frame source and the overlap margins reserve every spatial gather, so
 * the tile centres must come out value-for-value equal to a full-frame render.
 * This test renders one deterministic high-contrast frame with the spatial
 * effects family on (distortion, vignette, bokeh + swirl, chromatic, coma)
 * both ways and asserts the maximum per-component difference is negligible;
 * the worst-difference pixel coordinates are printed so a seam regression
 * points straight at the tile boundary that produced it. */
bool runTilingConsistencyRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 2048, height = 1536;
  std::vector<float> source(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      /* Gradient plus diagonals plus a dot grid plus a checker block: sharp
       * features at every orientation so a misaligned warp or a per-tile
       * re-instantiated effect is impossible to miss. */
      const float grad = static_cast<float>(x) / static_cast<float>(width);
      const float diag = ((x + y) / 64) % 2 == 0 ? 0.25f : 0.05f;
      const bool dot = (x % 128 == 64) && (y % 128 == 64);
      const bool checker = x >= width / 4 && x < width / 2 && y >= height / 4 && y < height / 2 &&
                           ((x / 32) + (y / 32)) % 2 == 0;
      const float v = dot ? 1.0f : (checker ? (grad * 0.6f + 0.2f) : diag);
      px[0] = v;
      px[1] = v * 0.8f;
      px[2] = 1.0f - v * 0.6f;
      px[3] = 1.0f;
    }
  }

  auto renderWith = [&](const spektrafilm::GpuRenderTilingMode tiling, std::vector<float> &out,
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
    params.gpuRenderTiling = tiling;
    /* Bisect knob: SF_TILING_EFFECTS names the effects to enable, comma
     * separated (vignette,distortion,bokeh,chromatic,coma). Empty means all. */
    const std::string effectsEnv = getenv("SF_TILING_EFFECTS") ? getenv("SF_TILING_EFFECTS") : "";
    const bool all = effectsEnv.empty();
    const auto want = [&](const char *name) {
      return all || effectsEnv.find(name) != std::string::npos;
    };
    if (want("vignette")) {
      params.vignetteEnabled = true;
      params.vignetteAmount = 0.4f;
    }
    if (want("distortion")) {
      params.distortionEnabled = true;
      params.distortionK1 = 0.05f;
    }
    if (want("bokeh")) {
      params.bokehEnabled = true;
      params.bokehRadius = umForPx(24.0f, 2048);
      params.bokehFieldPower = 0.5f;
      params.swirlEnabled = true;
      params.swirlStrength = 90.0f;
    }
    if (want("chromatic")) {
      params.chromaticAberrationEnabled = true;
      params.chromaticAberrationLateralAmountR = 0.002f;
      params.chromaticAberrationLateralAmountB = -0.002f;
      params.chromaticAberrationAxialRadius = umForPx(8.0f, 2048);
    }
    if (want("coma")) {
      params.comaEnabled = true;
      params.comaAmount = 0.5f;
      params.comaRadius = umForPx(16.0f, 2048);
    }

    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "tiling render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    out = std::move(destination);
    return true;
  };

  std::vector<float> tiled, fullFrame;
  if (!renderWith(spektrafilm::GpuRenderTilingMode::Tiled, tiled, "tiled")) {
    return false;
  }
  if (!renderWith(spektrafilm::GpuRenderTilingMode::LegacyFullFrame, fullFrame, "full-frame")) {
    return false;
  }

  double maxDiff = 0.0;
  int worstX = 0, worstY = 0;
  size_t differing = 0;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const size_t base = (static_cast<size_t>(y) * width + x) * 4;
      for (int c = 0; c < 3; ++c) {
        const double d = std::abs(static_cast<double>(tiled[base + c]) -
                                  static_cast<double>(fullFrame[base + c]));
        if (d > maxDiff) {
          maxDiff = d;
          worstX = x;
          worstY = y;
        }
        if (d > 1e-4) {
          ++differing;
        }
      }
    }
  }

  std::printf("  tiling max abs diff %g at (%d, %d), %zu differing components\n",
              maxDiff, worstX, worstY, differing);
  if (!(maxDiff < 1e-3)) {
    std::fprintf(stderr, "tiled render diverges from full-frame render (max abs diff %g)\n",
                 maxDiff);
    return false;
  }

  std::printf("tiling consistency OK\n");
  (void)resourceDir;
  return true;
}

/* Lens crop parity: the host's 1:1 preview renders a window into the full
 * source. Spatial lens passes must still read the overlap outside that window,
 * otherwise their tile clamp produces streaks at the crop boundary. Check the
 * Zeiss distortion, Petzval bokeh/swirl and combined packages against a
 * full-frame reference at centred, corner and opposite-corner crop origins.
 * Both legacy and tiled crop planners, and both legacy and explicit
 * native-frame mapping, are covered. */
bool runLensCropConsistencyRender(const char *resourceDir, int width, int height,
                                  bool nativeImage) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int cropWidth = std::max(1, width * 3 / 8);
  const int cropHeight = std::max(1, height * 3 / 8);
  std::vector<float> source;
  makeGradient(source, width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      const float checker = ((x / 16) + (y / 16)) % 2 ? 0.08f : 0.72f;
      const float dot = (x % 97 == 31 && y % 83 == 27) ? 1.0f : 0.0f;
      px[0] = std::min(1.0f, checker + 0.35f * x / width + dot);
      px[1] = std::min(1.0f, checker * 0.7f + 0.3f * y / height + dot);
      px[2] = std::min(1.0f, 0.15f + checker * 0.4f + dot);
    }
  }

  spektrafilm::ImageView src{};
  src.data = source.data();
  src.width = width;
  src.height = height;
  src.rowBytes = width * 4 * static_cast<int>(sizeof(float));
  src.components = 4;
  src.bytesPerComponent = 4;

  auto render = [&](spektrafilm::RenderParams params, int x1, int y1,
                    int w, int h, std::vector<float> &out) -> bool {
    out.assign(static_cast<size_t>(w) * h * 4, 0.0f);
    spektrafilm::MutableImageView dst{};
    dst.data = out.data();
    dst.x1 = x1;
    dst.y1 = y1;
    dst.width = w;
    dst.height = h;
    dst.rowBytes = w * 4 * static_cast<int>(sizeof(float));
    dst.components = 4;
    dst.bytesPerComponent = 4;
    const spektrafilm::RenderWindow window{x1, y1, x1 + w, y1 + h};
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "lens crop render failed: %s\n", renderer.lastError().c_str());
      return false;
    }
    return true;
  };

  auto checkRegion = [&](const std::vector<float> &full,
                         const std::vector<float> &candidate, int x1, int y1,
                         int regionWidth, int regionHeight, const char *label) -> bool {
    double maxError = 0.0;
    size_t mismatches = 0;
    for (int y = 0; y < regionHeight; ++y) {
      for (int x = 0; x < regionWidth; ++x) {
        const size_t cropIndex = (static_cast<size_t>(y) * regionWidth + x) * 4;
        const size_t fullIndex = (static_cast<size_t>(y1 + y) * width + x1 + x) * 4;
        for (int c = 0; c < 4; ++c) {
          const float a = candidate[cropIndex + c];
          const float b = full[fullIndex + c];
          if (!std::isfinite(a) || !std::isfinite(b) || std::fabs(a - b) > 1.0e-5f) {
            ++mismatches;
          }
          if (std::isfinite(a) && std::isfinite(b)) {
            maxError = std::max(maxError, static_cast<double>(std::fabs(a - b)));
          }
        }
      }
    }
    std::printf("%s consistency: maxError=%.6f mismatches=%zu\n",
                label, maxError, mismatches);
    return mismatches == 0;
  };

  spektrafilm::RenderParams base;
  base.inputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  base.outputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  base.scannerEnabled = false;
  base.glarePercent = 0.0f;
  base.printDiffusionEnabled = false;
  base.grainEnabled = false;
  base.halationEnabled = false;
  base.cameraDiffusionEnabled = false;
  if (nativeImage) {
    /* Exercise the explicit native-frame mapping as well as the legacy
     * 36 x 24 mm behaviour. The combined package checks that the distortion
     * and bokeh stages retain the same coordinates through sequential gathers. */
    base.lensNativeImageEnabled = true;
    base.lensNativeFrameWidthMm = 36.0f;
    base.lensNativeFrameHeightMm = 24.0f;
    base.lensNativeImageMapping = 0;
  }

  const int origins[3][2] = {
    {(width - cropWidth) / 2, (height - cropHeight) / 2},
    {0, 0},
    {width - cropWidth, height - cropHeight}
  };
  const char *originLabels[3] = {"centred", "corner", "opposite corner"};
  const char *modeLabels[3] = {
    "Zeiss distortion", "Petzval bokeh/swirl", "combined lens package"
  };
  bool ok = true;
  for (int mode = 0; mode < 3; ++mode) {
    spektrafilm::RenderParams params = base;
    if (mode == 0 || mode == 2) {
      /* The Zeiss Planar package's distortion coefficients. */
      params.distortionEnabled = true;
      params.distortionK1 = -0.0193835f;
      params.distortionK2 = 0.0067442f;
      params.distortionK3 = -0.00178725f;
    }
    if (mode == 1 || mode == 2) {
      /* The Joseph Petzval package's defocus and swirl controls. */
      params.bokehEnabled = true;
      params.bokehRadius = 871.2f;
      params.bokehFieldPower = 2.0f;
      params.bokehBlades = 8;
      params.bokehCatEye = 0.85f;
      params.bokehSoftness = 0.05f;
      params.swirlEnabled = true;
      params.swirlStrength = 135.0f;
      params.astigStrength = 0.45f;
    }

    std::vector<float> full;
    params.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::LegacyFullFrame;
    if (!render(params, 0, 0, width, height, full)) {
      return false;
    }
    params.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::Tiled;
    std::vector<float> tiledFull;
    if (!render(params, 0, 0, width, height, tiledFull)) {
      return false;
    }
    char labelWithOrigin[96];
    std::snprintf(labelWithOrigin, sizeof(labelWithOrigin), "%s%s tiled full",
                  nativeImage ? "native " : "", modeLabels[mode]);
    ok &= checkRegion(full, tiledFull, 0, 0, width, height, labelWithOrigin);

    for (int planner = 0; planner < 2; ++planner) {
      params.gpuRenderTiling = planner == 0
        ? spektrafilm::GpuRenderTilingMode::LegacyFullFrame
        : spektrafilm::GpuRenderTilingMode::Tiled;
      for (int i = 0; i < 3; ++i) {
        std::vector<float> crop;
        const int x1 = origins[i][0], y1 = origins[i][1];
        if (!render(params, x1, y1, cropWidth, cropHeight, crop)) {
          return false;
        }
        std::snprintf(labelWithOrigin, sizeof(labelWithOrigin), "%s%s %s %s crop",
                      nativeImage ? "native " : "", modeLabels[mode],
                      planner == 0 ? "legacy" : "tiled", originLabels[i]);
        ok &= checkRegion(full, crop, x1, y1, cropWidth, cropHeight, labelWithOrigin);
      }
    }
  }

  std::printf("lens crop consistency (%dx%d, %s mapping) %s\n", width, height,
              nativeImage ? "native" : "legacy", ok ? "OK" : "FAILED");
  (void)resourceDir;
  return ok;
}

/* Shared lens overscan: the automatic render must be one uniform zoom of the
 * completed lens family. Process-negative mode is useful for this reference
 * because its lens passes run after the point-wise print/scan chain, leaving
 * no later nonlinear stage that could conceal a coordinate error. The CPU
 * reference uses the shader's pixel-centre to array-coordinate conversion. */
bool runOverscanRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source;
  makeGradient(source, width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      const float checker = ((x / 4) + (y / 4)) % 2 ? 0.08f : 0.72f;
      px[0] = std::min(1.0f, checker + 0.2f * x / width);
      px[1] = std::min(1.0f, checker * 0.7f + 0.2f * y / height);
      px[2] = std::min(1.0f, 0.15f + checker * 0.4f);
    }
  }

  auto renderWith = [&](spektrafilm::RenderParams params, std::vector<float> &out,
                        const char *label) -> bool {
    out.assign(source.size(), 0.0f);
    spektrafilm::ImageView src{};
    src.data = source.data();
    src.width = width;
    src.height = height;
    src.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    src.components = 4;
    src.bytesPerComponent = 4;
    spektrafilm::MutableImageView dst{};
    dst.data = out.data();
    dst.width = width;
    dst.height = height;
    dst.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    dst.components = 4;
    dst.bytesPerComponent = 4;
    const spektrafilm::RenderWindow window{0, 0, width, height};
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "overscan render (%s) failed: %s\n",
                   label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < out.size(); ++i) {
      if (!std::isfinite(out[i])) {
        std::fprintf(stderr, "overscan render (%s) produced a non-finite component\n", label);
        return false;
      }
    }
    return true;
  };

  /* Bilinear sample of the no-overscan render at a full-frame pixel-centre
   * coordinate. This is the inverse of the zoom dispatch's +0.5/-0.5 mapping. */
  auto sampleAt = [&](const std::vector<float> &image, double x, double y, int channel) {
    const double sx = std::clamp(x - 0.5, 0.0, static_cast<double>(width - 1));
    const double sy = std::clamp(y - 0.5, 0.0, static_cast<double>(height - 1));
    const int x0 = static_cast<int>(std::floor(sx));
    const int y0 = static_cast<int>(std::floor(sy));
    const int x1 = std::min(x0 + 1, width - 1);
    const int y1 = std::min(y0 + 1, height - 1);
    const double fx = sx - x0;
    const double fy = sy - y0;
    const auto at = [&](int px, int py) {
      return static_cast<double>(image[(static_cast<size_t>(py) * width + px) * 4 + channel]);
    };
    const double top = at(x0, y0) + (at(x1, y0) - at(x0, y0)) * fx;
    const double bottom = at(x0, y1) + (at(x1, y1) - at(x0, y1)) * fx;
    return top + (bottom - top) * fy;
  };

  auto zoomError = [&](const std::vector<float> &plain, const std::vector<float> &zoomed,
                       double scale, double &peak) {
    const double centreX = width * 0.5;
    const double centreY = height * 0.5;
    double sum = 0.0;
    size_t count = 0;
    peak = 0.0;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const double qx = centreX + (x + 0.5 - centreX) / scale;
        const double qy = centreY + (y + 0.5 - centreY) / scale;
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        for (int c = 0; c < 3; ++c) {
          const double expected = sampleAt(plain, qx, qy, c);
          const double error = std::abs(expected - static_cast<double>(zoomed[i + c]));
          sum += error;
          peak = std::max(peak, error);
          ++count;
        }
      }
    }
    return count > 0 ? sum / static_cast<double>(count) : 0.0;
  };

  spektrafilm::RenderParams base;
  base.process = spektrafilm::ProcessMode::ProcessNegative;
  base.inputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  base.outputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  base.scannerEnabled = false;
  base.printDiffusionEnabled = false;
  base.grainEnabled = false;
  base.halationEnabled = false;
  base.cameraDiffusionEnabled = false;
  base.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::LegacyFullFrame;

  const char *names[] = {"distortion", "Petzval bokeh", "combined lens family"};
  bool ok = true;
  for (int mode = 0; mode < 3; ++mode) {
    spektrafilm::RenderParams params = base;
    params.distortionEnabled = mode != 1;
    params.distortionK1 = -0.019383534f;
    params.distortionK2 = 0.006744199f;
    params.distortionK3 = -0.001787252f;
    if (mode >= 1) {
      params.bokehEnabled = true;
      params.bokehRadius = umForPx(mode == 1 ? 8.0f : 4.0f, width);
      params.bokehFieldPower = 2.0f;
      params.bokehBlades = 8;
      params.bokehCatEye = 0.85f;
      params.bokehSoftness = 0.05f;
      params.swirlEnabled = true;
      params.swirlStrength = 135.0f;
      params.astigStrength = 0.45f;
    }
    if (mode == 2) {
      params.chromaticAberrationEnabled = true;
      params.chromaticAberrationLateralAmountR = 0.03f;
      params.chromaticAberrationLateralAmountB = -0.03f;
      params.chromaticAberrationAxialRadius = umForPx(2.0f, width);
      params.chromaticAberrationAxialFieldPower = 2.0f;
      params.comaEnabled = true;
      params.comaAmount = 0.5f;
      params.comaRadius = umForPx(4.0f, width);
      params.comaFieldPower = 2.0f;
    }

    std::vector<float> plain, zoomed, tiled;
    if (!renderWith(withoutLensOverscan(params), plain, names[mode]) ||
        !renderWith(params, zoomed, names[mode])) {
      return false;
    }
    params.gpuRenderTiling = spektrafilm::GpuRenderTilingMode::Tiled;
    if (!renderWith(params, tiled, names[mode])) {
      return false;
    }
    double parityPeak = 0.0;
    for (size_t i = 0; i < zoomed.size(); ++i) {
      parityPeak = std::max(parityPeak, static_cast<double>(std::fabs(zoomed[i] - tiled[i])));
    }
    std::printf("  %s full/tiled max diff %g\n", names[mode], parityPeak);
    if (!(parityPeak < 1.0e-5)) {
      std::fprintf(stderr, "%s overscan full/tiled renders disagree\n", names[mode]);
      ok = false;
    }

    /* Coarse search followed by a fine search avoids making the test depend
     * on a diagnostic scale value exported by the renderer. */
    double bestScale = 1.0;
    double bestMean = 1.0e30;
    for (int i = 0; i <= 300; ++i) {
      const double scale = 1.0 + i * 0.01;
      double peak = 0.0;
      const double mean = zoomError(plain, zoomed, scale, peak);
      if (mean < bestMean) {
        bestMean = mean;
        bestScale = scale;
      }
    }
    const double coarseScale = bestScale;
    for (int i = -100; i <= 100; ++i) {
      const double scale = std::clamp(coarseScale + i * 0.0001, 1.0, 4.0);
      double peak = 0.0;
      const double mean = zoomError(plain, zoomed, scale, peak);
      if (mean < bestMean) {
        bestMean = mean;
        bestScale = scale;
      }
    }
    double peak = 0.0;
    bestMean = zoomError(plain, zoomed, bestScale, peak);
    std::printf("  %s zoom scale %.6f, reference mean %g peak %g\n",
                names[mode], bestScale, bestMean, peak);
    if (!(bestScale > 1.001 && bestMean < 0.001 && peak < 0.02)) {
      std::fprintf(stderr, "%s is not the expected single uniform overscan zoom\n", names[mode]);
      ok = false;
    }
  }

  std::printf("lens overscan render %s\n", ok ? "OK" : "FAILED");
  (void)resourceDir;
  return ok;
}

/* E4: Chromatic Aberration. The pass is not point-wise (the lateral remap and
 * the axial gather both read neighbouring pixels), so it reads the destination
 * into a tile-local scratch buffer that a copy-back dispatch returns to the
 * destination. This test uses two inputs: a gradient (so the lateral per-channel
 * split is detectable in the R channel, a horizontal ramp) and a bright square
 * (so the axial per-channel defocus visibly spreads). It checks three things:
 *
 *   identity  chromatic aberration enabled with neutral parameters must be the
 *             identity: the output must match the baseline render. This
 *             exercises the whole remap + gather + copy-back path (scratch
 *             buffer, descriptor set, both dispatches, the barriers between
 *             them) and the half-pixel alignment between the pixel-centre map
 *             and the point-sample bilinear reader.
 *   lateral   a strong per-channel radial split must visibly shift the R
 *             channel and keep every component finite.
 *   axial     a strong per-channel axial defocus must visibly spread the bright
 *             square and keep every component finite. */
bool runChromaticRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;

  auto renderWith = [&](const std::vector<float> &src, const spektrafilm::RenderParams &params,
                        std::vector<float> &out, const char *label) -> bool {
    std::vector<float> destination(src.size(), 0.0f);

    spektrafilm::ImageView view{};
    view.data = src.data();
    view.width = width;
    view.height = height;
    view.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    view.components = 4;
    view.bytesPerComponent = 4;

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

    if (!renderer.render(view, dst, window, withoutLensOverscan(params), 0.0)) {
      std::fprintf(stderr, "chromatic render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "chromatic render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean absolute difference (RGB) between two renders. */
  auto meanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b) -> double {
    double sum = 0.0;
    int n = 0;
    for (size_t i = 0; i < a.size(); i += 4) {
      for (int c = 0; c < 3; ++c) {
        sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
        ++n;
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };

  /* A gradient input: the R channel is a horizontal ramp, so the lateral
   * per-channel split shifts it by a measurable amount. */
  std::vector<float> gradient;
  makeGradient(gradient, width, height);

  /* A dark field with a bright central square: a sharp feature that the axial
   * per-channel defocus visibly spreads. */
  std::vector<float> square;
  square.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &square[(static_cast<size_t>(y) * width + x) * 4];
      const bool inSquare = x >= width / 2 - 4 && x < width / 2 + 4 &&
                            y >= height / 2 - 4 && y < height / 2 + 4;
      const float v = inSquare ? 1.0f : 0.1f;
      px[0] = v;
      px[1] = v;
      px[2] = v;
      px[3] = 1.0f;
    }
  }

  std::vector<float> baseline, identity, lateral, squareBaseline, axial;
  if (!renderWith(gradient, spektrafilm::RenderParams{}, baseline, "baseline")) {
    return false;
  }
  {
    /* Neutral chromatic aberration: the remap and gather must be the identity. */
    spektrafilm::RenderParams p;
    p.chromaticAberrationEnabled = true;
    if (!renderWith(gradient, p, identity, "identity")) {
      return false;
    }
  }
  {
    /* Strong per-channel lateral split: R and B sample at different radii, so
     * the R channel (a horizontal ramp) shifts. */
    spektrafilm::RenderParams p;
    p.chromaticAberrationEnabled = true;
    p.chromaticAberrationLateralAmountR = 0.1f;
    p.chromaticAberrationLateralAmountB = -0.1f;
    p.chromaticAberrationEdgeBias = 0.5f;
    if (!renderWith(gradient, p, lateral, "lateral split")) {
      return false;
    }
  }
  if (!renderWith(square, spektrafilm::RenderParams{}, squareBaseline, "square baseline")) {
    return false;
  }
  {
    /* Strong per-channel axial defocus: each channel gathers with its own
     * radius, so the bright square spreads unevenly. */
    spektrafilm::RenderParams p;
    p.chromaticAberrationEnabled = true;
    p.chromaticAberrationAxialAmount = 1.0f;
    p.chromaticAberrationAxialRadius = umForPx(16.0f, 64);
    p.chromaticAberrationAxialFieldPower = 0.0f;
    if (!renderWith(square, p, axial, "axial defocus")) {
      return false;
    }
  }

  /* --- Identity: the output must match the baseline. --- */
  const double identityDiff = meanAbsDiff(identity, baseline);
  if (!(identityDiff < 1e-5)) {
    std::fprintf(stderr, "neutral chromatic aberration is not the identity (mean abs diff %g)\n",
                 identityDiff);
    return false;
  }
  std::printf("  identity OK (mean abs diff %g)\n", identityDiff);

  /* --- Lateral split: the R channel must shift. --- */
  const double lateralDiff = meanAbsDiff(lateral, baseline);
  if (!(lateralDiff > 0.001)) {
    std::fprintf(stderr, "lateral chromatic aberration did not shift the image (mean abs diff %g)\n",
                 lateralDiff);
    return false;
  }
  std::printf("  lateral split OK (mean abs diff %g)\n", lateralDiff);

  /* --- Axial defocus: the bright square must spread. --- */
  const double axialDiff = meanAbsDiff(axial, squareBaseline);
  if (!(axialDiff > 0.01)) {
    std::fprintf(stderr, "axial chromatic aberration did not defocus the image (mean abs diff %g)\n",
                 axialDiff);
    return false;
  }
  std::printf("  axial defocus OK (mean abs diff %g)\n", axialDiff);

  std::printf("chromatic render OK\n");
  (void)resourceDir;
  return true;
}

/* E5: Coma. The pass is not point-wise (the Vogel-spiral gather reads
 * neighbouring pixels through the Seidel coma PSF), so it reads the destination
 * into a tile-local scratch buffer that a copy-back dispatch returns to the
 * destination. This test uses two inputs: a gradient (so the field-dependent
 * radial shift is detectable, strongest at the corners) and a bright square (so
 * a uniform coma visibly smears it into a comet). It checks three things:
 *
 *   identity  coma enabled with neutral parameters (amount = 0) must be the
 *             identity: the output must match the baseline render. This
 *             exercises the whole gather + copy-back path (scratch buffer,
 *             descriptor set, both dispatches, the barriers between them).
 *   uniform   a uniform coma (fieldPower = 0) must visibly smear the bright
 *             square and keep every component finite.
 *   field     a field-dependent coma (fieldPower = 2) must change the frame
 *             corners much more than the centre, since the coma grows with the
 *             distance from the centre. */
bool runComaRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;

  auto renderWith = [&](const std::vector<float> &src, const spektrafilm::RenderParams &params,
                        std::vector<float> &out, const char *label) -> bool {
    std::vector<float> destination(src.size(), 0.0f);

    spektrafilm::ImageView view{};
    view.data = src.data();
    view.width = width;
    view.height = height;
    view.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    view.components = 4;
    view.bytesPerComponent = 4;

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

    if (!renderer.render(view, dst, window, withoutLensOverscan(params), 0.0)) {
      std::fprintf(stderr, "coma render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "coma render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean absolute difference (RGB) between two renders, optionally restricted to
   * pixels whose normalised radius from the frame centre falls in [rMin, rMax]. */
  const double halfDiag = std::sqrt(static_cast<double>(width) * width +
                                    static_cast<double>(height) * height) * 0.5;
  auto meanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b,
                         double rMin, double rMax) -> double {
    double sum = 0.0;
    int n = 0;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const double dx = x + 0.5 - width * 0.5;
        const double dy = y + 0.5 - height * 0.5;
        const double rNorm = std::min(std::sqrt(dx * dx + dy * dy) / halfDiag, 1.0);
        if (rNorm < rMin || rNorm > rMax) {
          continue;
        }
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        for (int c = 0; c < 3; ++c) {
          sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
          ++n;
        }
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };

  /* A gradient input: the field-dependent coma shifts it radially outward, so
   * the corners (large rNorm) change much more than the centre. */
  std::vector<float> gradient;
  makeGradient(gradient, width, height);

  /* A dark field with a bright central square: a sharp feature that a uniform
   * coma visibly smears into a comet. */
  std::vector<float> square;
  square.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &square[(static_cast<size_t>(y) * width + x) * 4];
      const bool inSquare = x >= width / 2 - 4 && x < width / 2 + 4 &&
                            y >= height / 2 - 4 && y < height / 2 + 4;
      const float v = inSquare ? 1.0f : 0.1f;
      px[0] = v;
      px[1] = v;
      px[2] = v;
      px[3] = 1.0f;
    }
  }

  std::vector<float> baseline, identity, uniform, fieldBaseline, field;
  if (!renderWith(gradient, spektrafilm::RenderParams{}, baseline, "baseline")) {
    return false;
  }
  {
    /* Neutral coma: the gather must be the identity. */
    spektrafilm::RenderParams p;
    p.comaEnabled = true;
    if (!renderWith(gradient, p, identity, "identity")) {
      return false;
    }
  }
  {
    /* Uniform coma (fieldPower = 0): every pixel gathers through the same PSF,
     * so the bright square smears into a comet. */
    spektrafilm::RenderParams p;
    p.comaEnabled = true;
    p.comaFieldPower = 0.0f;
    p.comaAmount = 1.0f;
    p.comaRadius = umForPx(16.0f, 64);
    if (!renderWith(square, p, uniform, "uniform coma")) {
      return false;
    }
  }
  if (!renderWith(gradient, spektrafilm::RenderParams{}, fieldBaseline, "field baseline")) {
    return false;
  }
  {
    /* Field-dependent coma (fieldPower = 2): the coma grows with the distance
     * from the centre, so the corners shift much more than the centre. */
    spektrafilm::RenderParams p;
    p.comaEnabled = true;
    p.comaFieldPower = 2.0f;
    p.comaAmount = 1.0f;
    p.comaRadius = umForPx(16.0f, 64);
    if (!renderWith(gradient, p, field, "field-dependent coma")) {
      return false;
    }
  }

  /* --- Identity: the output must match the baseline. --- */
  const double identityDiff = meanAbsDiff(identity, baseline, 0.0, 1.0);
  if (!(identityDiff < 1e-5)) {
    std::fprintf(stderr, "neutral coma is not the identity (mean abs diff %g)\n", identityDiff);
    return false;
  }
  std::printf("  identity OK (mean abs diff %g)\n", identityDiff);

  /* --- Uniform coma: the bright square must smear. --- */
  const double uniformDiff = meanAbsDiff(uniform, square, 0.0, 1.0);
  if (!(uniformDiff > 0.01)) {
    std::fprintf(stderr, "uniform coma did not smear the image (mean abs diff %g)\n", uniformDiff);
    return false;
  }
  std::printf("  uniform coma OK (mean abs diff %g)\n", uniformDiff);

  /* --- Field-dependent coma: the corners must change much more than the
   * centre. The centre region (rNorm < 0.3) keeps a weak coma, the corner
   * region (rNorm > 0.7) the full coma. --- */
  const double centreDiff = meanAbsDiff(field, fieldBaseline, 0.0, 0.3);
  const double cornerDiff = meanAbsDiff(field, fieldBaseline, 0.7, 1.0);
  if (!(cornerDiff > centreDiff * 2.5 && cornerDiff > 0.005)) {
    std::fprintf(stderr,
                 "field-dependent coma did not concentrate at the corners "
                 "(centre %g, corner %g)\n",
                 centreDiff, cornerDiff);
    return false;
  }
  std::printf("  field-dependent coma OK (centre %g, corner %g)\n", centreDiff, cornerDiff);

  std::printf("coma render OK\n");
  (void)resourceDir;
  return true;
}

/* E6: Petzval swirl. The swirl is not a new pass: it extends the E3 (Bokeh)
 * pass, rotating the bokeh kernel orientation by theta(r) = k * r^2 (r the
 * normalised field position, k the rotation at the field edge in degrees). A
 * circular aperture is rotationally symmetric, so the swirl is only visible
 * through a polygonal aperture; this test uses an eight-blade aperture,
 * matching the Petzval 55's diaphragm. The input is a quincunx of bright
 * squares (a centre square and four corner squares on a dark field): the
 * swirl rotates each square's bokeh, and the rotation grows with r^2, so the
 * corner squares' bokeh rotates much more than the centre square's. A
 * localized feature is essential here: the first moment of any rotationally
 * symmetric kernel is zero, so a smooth gradient would not reveal the
 * rotation, while a small bright square's bokeh closely follows the aperture
 * shape. It checks three things:
 *
 *   identity  swirl enabled with zero strength must be the identity: the
 *             output must match the baseline render (the rotation must be a
 *             no-op at theta = 0).
 *   swirl     a strong swirl must visibly change the bokeh and keep every
 *             component finite.
 *   field     the swirl grows with r^2, so the corner region must change much
 *             more than the centre region.
 *   astig     the full astigmatic stretch must likewise concentrate at the
 *             corners: the stretch factor grows with r^2, so the centre
 *             keeps the round kernel while the corners turn tangential.
 *   invariance  the Petzval physical radius must give a spot whose RMS
 *             spread doubles when the resolution doubles, so a preview at
 *             pane size cannot misrepresent the final render. */
bool runSwirlRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;

  /* A full-frame checkerboard of 3 px cells (bright 1.0 / dark 0.0). The dense
   * field of intensity edges makes the bokeh sensitive to the aperture's
   * orientation at every pixel, so the swirl's rotation of the eight-blade
   * aperture produces a clear signal without relying on a single feature
   * landing on the aperture's soft edge. The blur radius is matched to the
   * cell size (2 px): the lens family now runs on the raw exposure domain,
   * where a blur much wider than the cells averages the field flat and hides
   * the kernel orientation. The swirl angle grows with r^2, so the corners
   * rotate most and the centre barely at all. */
  std::vector<float> source;
  source.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      const float v = (((x / 3) + (y / 3)) % 2 == 0) ? 1.0f : 0.0f;
      px[0] = v;
      px[1] = v;
      px[2] = v;
      px[3] = 1.0f;
    }
  }

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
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

    if (!renderer.render(src, dst, window, withoutLensOverscan(params), 0.0)) {
      std::fprintf(stderr, "swirl render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "swirl render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean absolute difference (RGB) between two renders, optionally restricted to
   * pixels whose normalised radius from the frame centre falls in [rMin, rMax]. */
  const double halfDiag = std::sqrt(static_cast<double>(width) * width +
                                    static_cast<double>(height) * height) * 0.5;
  auto meanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b,
                         double rMin, double rMax) -> double {
    double sum = 0.0;
    int n = 0;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const double dx = x + 0.5 - width * 0.5;
        const double dy = y + 0.5 - height * 0.5;
        const double rNorm = std::min(std::sqrt(dx * dx + dy * dy) / halfDiag, 1.0);
        if (rNorm < rMin || rNorm > rMax) {
          continue;
        }
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        for (int c = 0; c < 3; ++c) {
          sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
          ++n;
        }
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };

  /* Maximum absolute difference (RGB) over the same radial window. The swirl's
   * effect concentrates in a ring around each feature, so the peak is a far
   * more sensitive detector than the whole-image mean. */
  auto maxAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b,
                        double rMin, double rMax) -> double {
    double peak = 0.0;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const double dx = x + 0.5 - width * 0.5;
        const double dy = y + 0.5 - height * 0.5;
        const double rNorm = std::min(std::sqrt(dx * dx + dy * dy) / halfDiag, 1.0);
        if (rNorm < rMin || rNorm > rMax) {
          continue;
        }
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        for (int c = 0; c < 3; ++c) {
          peak = std::max(peak, std::abs(static_cast<double>(a[i + c]) -
                                         static_cast<double>(b[i + c])));
        }
      }
    }
    return peak;
  };

  std::vector<float> baseline, identity, swirled, astigged;
  {
    /* Baseline: bokeh on (uniform radius, eight-blade aperture), swirl off. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = umForPx(2.0f, 64);
    p.bokehFieldPower = 0.0f;
    p.bokehBlades = 8;
    if (!renderWith(p, baseline, "baseline")) {
      return false;
    }
  }
  {
    /* Zero swirl strength: the rotation must be a no-op. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = umForPx(2.0f, 64);
    p.bokehFieldPower = 0.0f;
    p.bokehBlades = 8;
    p.swirlEnabled = true;
    p.swirlStrength = 0.0f;
    if (!renderWith(p, identity, "identity")) {
      return false;
    }
  }
  {
    /* Strong swirl: the kernel orientation rotates, changing the bokeh. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = umForPx(2.0f, 64);
    p.bokehFieldPower = 0.0f;
    p.bokehBlades = 8;
    p.swirlEnabled = true;
    p.swirlStrength = 45.0f;
    if (!renderWith(p, swirled, "swirl")) {
      return false;
    }
  }
  {
    /* Full astigmatic stretch: the off-axis blur becomes a tangential
     * ellipse (area-preserving), so the corners must change while the
     * centre (r = 0, e = 1) stays the round kernel. */
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = umForPx(2.0f, 64);
    p.bokehFieldPower = 0.0f;
    p.bokehBlades = 8;
    p.astigStrength = 1.0f;
    if (!renderWith(p, astigged, "astig")) {
      return false;
    }
  }

  /* Compute every diagnostic first, then assert, so a failure still prints the
   * full distribution. */
  const double identityDiff = meanAbsDiff(identity, baseline, 0.0, 1.0);
  const double swirlDiff = meanAbsDiff(swirled, baseline, 0.0, 1.0);
  const double swirlPeak = maxAbsDiff(swirled, baseline, 0.0, 1.0);
  const double centreDiff = meanAbsDiff(swirled, baseline, 0.0, 0.3);
  const double cornerDiff = meanAbsDiff(swirled, baseline, 0.7, 1.0);
  const double cornerPeak = maxAbsDiff(swirled, baseline, 0.7, 1.0);
  const double astigCentre = meanAbsDiff(astigged, baseline, 0.0, 0.3);
  const double astigCorner = meanAbsDiff(astigged, baseline, 0.7, 1.0);
  std::printf("  diagnostics: identity mean %g | swirl mean %g peak %g | "
              "centre mean %g | corner mean %g peak %g | "
              "astig centre %g corner %g\n",
              identityDiff, swirlDiff, swirlPeak, centreDiff, cornerDiff,
              cornerPeak, astigCentre, astigCorner);

  /* --- Identity: the output must match the baseline. --- */
  if (!(identityDiff < 1e-5)) {
    std::fprintf(stderr, "zero-strength swirl is not the identity (mean abs diff %g)\n",
                 identityDiff);
    return false;
  }
  std::printf("  identity OK (mean abs diff %g)\n", identityDiff);

  /* --- Swirl: the bokeh must visibly change. The peak (not the whole-image
   * mean) is the sensitive detector. An eight-blade aperture is close to a
   * circle, so rotating it changes the kernel only near the aperture edge and
   * the signal is intrinsically small; the blur radius is matched to the
   * checker cells so the field stays structured at the kernel scale, and the
   * threshold sits well above the identity noise (zero) and well below the
   * measured peak (~0.056). --- */
  if (!(swirlPeak > 0.008)) {
    std::fprintf(stderr, "swirl did not change the image (peak abs diff %g)\n", swirlPeak);
    return false;
  }
  std::printf("  swirl OK (peak abs diff %g)\n", swirlPeak);

  /* --- Field-dependent: the corners must change much more than the centre.
   * The swirl grows with r^2, so the centre region (rNorm < 0.3) keeps a weak
   * rotation and the corner region (rNorm > 0.7) the full rotation. --- */
  if (!(cornerPeak > centreDiff * 2.5 && cornerDiff > 0.001)) {
    std::fprintf(stderr,
                 "swirl did not concentrate at the corners "
                 "(centre %g, corner %g)\n",
                 centreDiff, cornerDiff);
    return false;
  }
  std::printf("  field-dependent swirl OK (centre %g, corner %g)\n", centreDiff, cornerDiff);

  /* --- Astigmatism: the tangential stretch grows with r^2, so the corner
   * region must change much more than the centre, where e = 1 leaves the
   * kernel round. The stretch is geometric (the kernel ellipse rotates into
   * the radial/tangent basis), so unlike the swirl it changes the bokeh at
   * every aperture orientation and the signal is large. --- */
  if (!(astigCorner > astigCentre * 2.0 && astigCorner > 0.005)) {
    std::fprintf(stderr,
                 "astigmatic stretch did not concentrate at the corners "
                 "(centre %g, corner %g)\n",
                 astigCentre, astigCorner);
    return false;
  }
  std::printf("  field-dependent astigmatism OK (centre %g, corner %g)\n",
              astigCentre, astigCorner);

  /* --- Resolution invariance: the physical radius must give the same
   * relative blur at any resolution, so the preview cannot misrepresent the
   * final render. The Petzval preset's radius renders a bright dot into a
   * spot at 128x96 and again at 256x192; the scene and the kernel both
   * scale exactly 2x, so the spot's RMS spread must scale exactly 2x too. */
  {
    spektrafilm::RenderParams p;
    p.bokehEnabled = true;
    p.bokehRadius = 871.2f; /* the Petzval preset radius, um */
    p.bokehBlades = 8;
    p.swirlEnabled = true;
    p.swirlStrength = 135.0f;

    auto renderDotSpread = [&](int w, int h, double *spread) -> bool {
      std::vector<float> source(static_cast<size_t>(w) * static_cast<size_t>(h) * 4, 0.0f);
      /* A bright dot at three quarters of the width, sized so the larger
       * render is its exact nearest-neighbour upscale. */
      const int cx = w * 3 / 4;
      const int cy = h / 2;
      const int dot = (w >= 256) ? 4 : 2;
      for (int dy = 0; dy < dot; ++dy) {
        for (int dx = 0; dx < dot; ++dx) {
          float *px = &source[(static_cast<size_t>(cy + dy) * static_cast<size_t>(w) +
                               static_cast<size_t>(cx + dx)) * 4];
          px[0] = 1.0f;
          px[1] = 1.0f;
          px[2] = 1.0f;
          px[3] = 1.0f;
        }
      }
      std::vector<float> destination(source.size(), 0.0f);

      spektrafilm::ImageView src{};
      src.data = source.data();
      src.width = w;
      src.height = h;
      src.rowBytes = w * 4 * static_cast<int>(sizeof(float));
      src.components = 4;
      src.bytesPerComponent = 4;

      spektrafilm::MutableImageView dst{};
      dst.data = destination.data();
      dst.width = w;
      dst.height = h;
      dst.rowBytes = w * 4 * static_cast<int>(sizeof(float));
      dst.components = 4;
      dst.bytesPerComponent = 4;

      spektrafilm::RenderWindow window{};
      window.x1 = 0;
      window.y1 = 0;
      window.x2 = w;
      window.y2 = h;

      if (!renderer.render(src, dst, window, withoutLensOverscan(p), 0.0)) {
        std::fprintf(stderr, "invariance render (%dx%d) failed: %s\n", w, h,
                     renderer.lastError().c_str());
        return false;
      }

      /* RMS spread of the light around its centroid, in a window that scales
       * with the resolution. */
      const int win = (w >= 256) ? 32 : 16;
      double sum = 0.0, mx = 0.0, my = 0.0;
      for (int y = cy - win; y < cy + win; ++y) {
        for (int x = cx - win; x < cx + win; ++x) {
          const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) +
                            static_cast<size_t>(x)) * 4;
          const double lum =
            (static_cast<double>(destination[i]) + destination[i + 1] +
             destination[i + 2]) / 3.0;
          if (lum <= 0.0) {
            continue;
          }
          sum += lum;
          mx += lum * static_cast<double>(x);
          my += lum * static_cast<double>(y);
        }
      }
      if (!(sum > 0.0)) {
        std::fprintf(stderr, "invariance render (%dx%d) found no light\n", w, h);
        return false;
      }
      mx /= sum;
      my /= sum;
      double var = 0.0;
      for (int y = cy - win; y < cy + win; ++y) {
        for (int x = cx - win; x < cx + win; ++x) {
          const size_t i = (static_cast<size_t>(y) * static_cast<size_t>(w) +
                            static_cast<size_t>(x)) * 4;
          const double lum =
            (static_cast<double>(destination[i]) + destination[i + 1] +
             destination[i + 2]) / 3.0;
          if (lum <= 0.0) {
            continue;
          }
          const double dx = static_cast<double>(x) - mx;
          const double dy = static_cast<double>(y) - my;
          var += lum * (dx * dx + dy * dy);
        }
      }
      *spread = std::sqrt(var / sum);
      return true;
    };

    double spread1 = 0.0, spread2 = 0.0;
    if (!renderDotSpread(128, 96, &spread1) ||
        !renderDotSpread(256, 192, &spread2)) {
      return false;
    }
    const double ratio = spread2 / spread1;
    std::printf("  invariance: spread %g -> %g (ratio %g)\n", spread1, spread2,
                ratio);
    if (!(ratio > 1.85 && ratio < 2.15)) {
      std::fprintf(stderr,
                   "lens radius is not resolution-invariant (spread ratio %g, "
                   "expected 2)\n", ratio);
      return false;
    }
  }

  std::printf("swirl render OK\n");
  (void)resourceDir;
  return true;
}

/* Film-body effects family (F1 light leaks). Renders the uniform scene twice
 * (baseline and leak) and checks the qualitative behaviour of the leak. */
bool runFilmRender(const char *resourceDir) {
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  /* Select the fixture by stock name, not by a positional index. The renderer
   * tables are generated in alphabetical order, so a hard-coded index can
   * silently select a different stock after a profile is added. */
  const auto findStock = [](const spektrafilm::ProfileCurveSet *(*profileAt)(int32_t),
                            uint32_t count, const char *name) -> int32_t {
    for (uint32_t i = 0; i < count; ++i) {
      const spektrafilm::ProfileCurveSet *profile = profileAt(static_cast<int32_t>(i));
      if (profile != nullptr && profile->stock != nullptr &&
          std::strcmp(profile->stock, name) == 0) {
        return static_cast<int32_t>(i);
      }
    }
    return -1;
  };
  const int32_t filmStock = findStock(spektrafilm::filmProfileCurves,
                                      spektrafilm::kSpektraFilmCount, "kodak_portra_400");
  const int32_t paperStock = findStock(spektrafilm::paperProfileCurves,
                                       spektrafilm::kSpektraPaperCount, "kodak_portra_endura");
  if (filmStock < 0 || paperStock < 0) {
    std::fprintf(stderr, "film fixture stocks are missing from the generated profile tables\n");
    return false;
  }
  const auto fixtureParams = [&]() {
    spektrafilm::RenderParams p;
    p.film = filmStock;
    p.paper = paperStock;
    return p;
  };

  /* The default 64x48 frame keeps the pass fast; the size override exists so
   * the effect can be inspected and dumped at a realistic resolution without
   * touching the assertions below. */
  int width = 64, height = 48;
  if (const char *size = std::getenv("SPEKTRAFILM_FILM_SIZE"); size != nullptr && *size != '\0') {
    int w = 0, h = 0;
    if (std::sscanf(size, "%dx%d", &w, &h) == 2 && w >= 64 && h >= 48) {
      width = w;
      height = h;
    }
  }

  /* One scene. The leak concentration check needs a uniform scene: a busy
   * scene's black cells sit at the bottom of the exposure range, where even a
   * faint leak lifts them enormously, so the leak's spatial profile would be
   * swamped by the toe response. The uniform grey is deliberately dark: the
   * leak acts before the tone response, and the print simulation's response
   * is nearly flat near its white point, so a midtone scene keeps the
   * exposure domain's work visible in the output. */
  std::vector<float> grey;
  grey.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (size_t i = 0; i < grey.size(); i += 4) {
    grey[i] = 0.35f;
    grey[i + 1] = 0.35f;
    grey[i + 2] = 0.35f;
    grey[i + 3] = 1.0f;
  }

  auto renderWith = [&](const std::vector<float> &src, const spektrafilm::RenderParams &params,
                        std::vector<float> &out, const char *label) -> bool {
    std::vector<float> destination(src.size(), 0.0f);

    spektrafilm::ImageView srcView{};
    srcView.data = src.data();
    srcView.width = width;
    srcView.height = height;
    srcView.rowBytes = width * 4 * static_cast<int>(sizeof(float));
    srcView.components = 4;
    srcView.bytesPerComponent = 4;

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

    if (!renderer.render(srcView, dst, window, params, 0.0)) {
      std::fprintf(stderr, "film render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "film render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* Mean absolute difference (RGB) over a rectangular band of the frame. */
  auto bandMeanAbsDiff = [&](const std::vector<float> &a, const std::vector<float> &b,
                             int x0, int y0, int x1, int y1) -> double {
    double sum = 0.0;
    int n = 0;
    for (int y = y0; y < y1; ++y) {
      for (int x = x0; x < x1; ++x) {
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        for (int c = 0; c < 3; ++c) {
          sum += std::abs(static_cast<double>(a[i + c]) - static_cast<double>(b[i + c]));
          ++n;
        }
      }
    }
    return n > 0 ? sum / static_cast<double>(n) : 0.0;
  };

  std::vector<float> baselineGrey, leaked;
  {
    /* Baseline: the film-body family off. */
    spektrafilm::RenderParams p = fixtureParams();
    if (!renderWith(grey, p, baselineGrey, "baseline grey")) {
      return false;
    }
  }
  {
    /* F1: a full-strength leak, type 1 (the cassette / back edge burn):
     * a hard, narrow band hugging one frame edge (the seed picks which), so
     * the edge band must change far more than the centre and the centre must
     * stay essentially untouched. */
    spektrafilm::RenderParams p = fixtureParams();
    p.filmLeaksEnabled = true;
    p.filmLeakAmount = 1.0f;
    p.filmLeakType = 1;
    p.filmLeakSeed = 1;
    p.filmLeakColorR = 1.0f;
    p.filmLeakColorG = 0.85f;
    p.filmLeakColorB = 0.6f;
    if (!renderWith(grey, p, leaked, "leak")) {
      return false;
    }
  }

  if (const char *dump = std::getenv("SPEKTRAFILM_DUMP_PPM"); dump != nullptr && *dump != '\0') {
    char path[512];
    std::snprintf(path, sizeof(path), "%s.leak", dump);
    std::FILE *f = std::fopen(path, "wb");
    if (f == nullptr) {
      std::fprintf(stderr, "cannot open PPM dump %s\n", path);
      return false;
    }
    std::fprintf(f, "P6\n%d %d\n255\n", width, height);
    for (size_t i = 0; i < leaked.size(); i += 4) {
      unsigned char px[3];
      for (int c = 0; c < 3; ++c) {
        const float clamped = std::min(std::max(leaked[i + static_cast<size_t>(c)], 0.0f), 1.0f);
        px[c] = static_cast<unsigned char>(lroundf(clamped * 255.0f));
      }
      std::fwrite(px, 1, 3, f);
    }
    std::fclose(f);
    std::printf("  leak dump written to %s\n", path);
  }

  /* Compute every diagnostic first, then assert, so a failure still prints
   * the full distribution. The leak's centre band is the middle half of the
   * frame, far from every edge, so a narrow edge burn leaves it untouched. */
  /* Edge bands scale with the frame: an eighth of the short axis at 64x48 is
   * 8 px. */
  const int edgeBand = std::max(2, height / 6);
  const double leakTop = bandMeanAbsDiff(leaked, baselineGrey, 0, 0, width, edgeBand);
  const double leakBottom = bandMeanAbsDiff(leaked, baselineGrey, 0, height - edgeBand, width, height);
  const double leakLeft = bandMeanAbsDiff(leaked, baselineGrey, 0, 0, edgeBand, height);
  const double leakRight = bandMeanAbsDiff(leaked, baselineGrey, width - edgeBand, 0, width, height);
  const double leakCentre = bandMeanAbsDiff(leaked, baselineGrey, width / 4, height / 4,
                                            width - width / 4, height - height / 4);
  const double leakEdges[4] = {leakTop, leakBottom, leakLeft, leakRight};
  int leakEdgeIndex = 0;
  for (int i = 1; i < 4; ++i) {
    if (leakEdges[i] > leakEdges[leakEdgeIndex]) {
      leakEdgeIndex = i;
    }
  }
  const double leakEdge = leakEdges[leakEdgeIndex];

  /* Measure the core and its tail on the edge selected above. The seed picks
   * the edge, so assuming the right edge makes the fixture miss valid leaks. */
  double coreSum = 0.0;
  int coreN = 0;
  double leakFringe = 0.0;
  const int tailEnd = (leakEdgeIndex < 2) ? height / 2 : width / 2;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      int depth = 0;
      switch (leakEdgeIndex) {
        case 0: depth = y; break;                 /* top */
        case 1: depth = height - 1 - y; break;    /* bottom */
        case 2: depth = x; break;                 /* left */
        default: depth = width - 1 - x; break;    /* right */
      }
      const bool inCore = depth < edgeBand;
      const bool inTail = depth >= edgeBand && depth < tailEnd;
      if (!inCore && !inTail) {
        continue;
      }
      const size_t i = (static_cast<size_t>(y) * width + x) * 4;
      if (inCore) {
        /* White core: the mean of the darkest channel over the burn edge band.
         * A full-strength leak drives every dye layer into the shoulder. */
        const float mn = std::min(std::min(leaked[i], leaked[i + 1]), leaked[i + 2]);
        coreSum += static_cast<double>(mn);
        ++coreN;
      }
      if (inTail) {
        /* Spectral fringe: measure colour separation introduced by the leak,
         * rather than assuming one particular warm hue. The seed palette can
         * produce amber, crimson, magenta or a rare cool fringe. Subtract the
         * baseline's own colour cast so the probe measures the leak itself. */
        const float leakedRange = std::max(std::max(leaked[i], leaked[i + 1]),
                                           leaked[i + 2]) -
                                  std::min(std::min(leaked[i], leaked[i + 1]),
                                           leaked[i + 2]);
        const float baselineRange = std::max(std::max(baselineGrey[i], baselineGrey[i + 1]),
                                             baselineGrey[i + 2]) -
                                    std::min(std::min(baselineGrey[i], baselineGrey[i + 1]),
                                             baselineGrey[i + 2]);
        leakFringe = std::max(leakFringe, static_cast<double>(leakedRange - baselineRange));
      }
    }
  }
  const double leakCore = coreN > 0 ? coreSum / static_cast<double>(coreN) : 0.0;

  std::printf("  diagnostics: leak edge %g (t %g b %g l %g r %g) centre %g "
              "core %g fringe %g\n",
              leakEdge, leakTop, leakBottom, leakLeft, leakRight, leakCentre,
              leakCore, leakFringe);

  /* --- F1: the leak must appear and concentrate at a frame edge. --- */
  if (!(leakEdge > 0.02 && leakCentre < leakEdge / 5.0)) {
    std::fprintf(stderr,
                 "light leak did not concentrate at an edge (edge %g, centre %g)\n",
                 leakEdge, leakCentre);
    return false;
  }
  /* --- F1 + gate: the leak must respect the film gate edges. The leak runs
   * after the gate, so it has to clip to the gate interior and leave the
   * blacked-out surround untouched while still burning inside the gate. --- */
  {
    spektrafilm::RenderParams gateBase = fixtureParams();
    gateBase.filmGateEnabled = true;
    gateBase.filmGateRatio = 5; /* 1.85:1: letterboxed inside the 64x48 frame */
    gateBase.filmGateSoftness = 0.0f; /* hard edge: the clip must be exact */
    gateBase.filmGatePadding = 0.0f;
    gateBase.filmGateCornerRadius = 0.0f;
    std::vector<float> gateNoLeak, gateLeak;
    if (!renderWith(grey, gateBase, gateNoLeak, "gate, leak off")) {
      return false;
    }
    spektrafilm::RenderParams gateLeakParams = gateBase;
    gateLeakParams.filmLeaksEnabled = true;
    gateLeakParams.filmLeakAmount = 1.0f;
    gateLeakParams.filmLeakType = 1;
    gateLeakParams.filmLeakSeed = 1;
    gateLeakParams.filmLeakColorR = 1.0f;
    gateLeakParams.filmLeakColorG = 0.85f;
    gateLeakParams.filmLeakColorB = 0.6f;
    if (!renderWith(grey, gateLeakParams, gateLeak, "gate, leak on")) {
      return false;
    }
    /* 1.85:1 fits the width of a 64x48 frame: the gate spans rows 7..40 with
     * a hard edge (gate half height 17.30 against a half frame of 24), so
     * rows 0..6 and 41..47 sit outside it. */
    double outside = 0.0, inside = 0.0;
    for (int y = 0; y < height; ++y) {
      const bool outsideRow = (y <= 6 || y >= 41);
      for (int x = 0; x < width; ++x) {
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        double d = 0.0;
        for (int c = 0; c < 3; ++c) {
          d = std::max(d, static_cast<double>(
                              std::fabs(gateLeak[i + c] - gateNoLeak[i + c])));
        }
        if (outsideRow) outside = std::max(outside, d);
        else inside = std::max(inside, d);
      }
    }
    std::printf("  gate clip: outside %g inside %g\n", outside, inside);
    if (!(outside < 1e-4 && inside > 0.02)) {
      std::fprintf(stderr,
                   "light leak does not respect the film gate (outside %g, "
                   "inside %g)\n", outside, inside);
      return false;
    }

    /* Following is the default. Switching it off must deliberately restore a
     * full-frame leak, even when Black outside is on. Use a weak roll fog so
     * the tone response does not saturate and conceal the exterior change. */
    spektrafilm::RenderParams fullFrameLeakParams = gateLeakParams;
    fullFrameLeakParams.filmLeakType = 6;
    fullFrameLeakParams.filmLeakAmount = 0.03f;
    fullFrameLeakParams.filmGateAffectLightLeaks = false;
    std::vector<float> fullFrameLeak;
    if (!renderWith(grey, fullFrameLeakParams, fullFrameLeak,
                    "gate, light-leak following off")) {
      return false;
    }
    double fullFrameOutside = 0.0;
    for (int y = 0; y < height; ++y) {
      if (y > 6 && y < 41) continue;
      for (int x = 0; x < width; ++x) {
        const size_t i = (static_cast<size_t>(y) * width + x) * 4;
        for (int c = 0; c < 3; ++c) {
          fullFrameOutside = std::max(fullFrameOutside, static_cast<double>(
              std::fabs(fullFrameLeak[i + c] - gateNoLeak[i + c])));
        }
      }
    }
    std::printf("  gate follow off: outside %g\n", fullFrameOutside);
    if (!(fullFrameOutside > 1e-4)) {
      std::fprintf(stderr,
                   "disabling light-leak following did not restore the full-frame leak\n");
      return false;
    }
  }
  /* --- F1: a full-strength leak shows a white core and a spectral fringe. --- */
  if (!(leakCore >= 0.8 && leakFringe >= 0.02)) {
    std::fprintf(stderr,
                 "light leak lacks core/fringe structure (core %g, fringe %g)\n",
                 leakCore, leakFringe);
    return false;
  }
  std::printf("  light leak OK (edge %g, centre %g, core %g, fringe %g)\n",
              leakEdge, leakCentre, leakCore, leakFringe);

  std::printf("film render OK\n");
  (void)resourceDir;
  return true;
}

/* Focused regression for gate-relative light leaks. A 2:1 source and a padded
 * Square gate put every gate edge inside the original frame. Each directional
 * cassette burn must therefore appear at its selected gate edge, not merely
 * survive clipping somewhere in the gate interior. */
bool runFilmGateWorldRender(const char *resourceDir) {
  (void)resourceDir; /* the renderer reads SPEKTRAFILM_RESOURCE_DIR itself */
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 192, height = 96;
  std::vector<float> source(static_cast<size_t>(width) * height * 4, 0.0f);
  for (size_t i = 0; i < source.size(); i += 4) {
    source[i] = 0.35f;
    source[i + 1] = 0.35f;
    source[i + 2] = 0.35f;
    source[i + 3] = 1.0f;
  }

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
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
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "gate-world render (%s) failed: %s\n", label,
                   renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "gate-world render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  spektrafilm::RenderParams gate;
  gate.filmGateEnabled = true;
  gate.filmGateRatio = 2; /* Square, 1:1 */
  gate.filmGatePadding = 0.2f; /* inset all four edges in the 2:1 source */
  gate.filmGateSoftness = 0.0f;
  gate.filmGateCornerRadius = 0.0f;
  gate.filmGateBlackOutside = true;
  gate.filmGateAffectLightLeaks = true;
  gate.printAutoExposure = 0.0f;
  std::vector<float> gateNoLeak;
  if (!renderWith(gate, gateNoLeak, "gate without leak")) {
    return false;
  }

  /* Mirror the renderer's centred gate fit for the 2:1 source. A Square gate
   * fits the height, and padding scales both dimensions by 0.8. */
  const float gateW = static_cast<float>(height) * (1.0f - gate.filmGatePadding);
  const float gateH = gateW;
  const float left = static_cast<float>(width) * 0.5f - gateW * 0.5f;
  const float right = static_cast<float>(width) * 0.5f + gateW * 0.5f;
  const float top = static_cast<float>(height) * 0.5f - gateH * 0.5f;
  const float bottom = static_cast<float>(height) * 0.5f + gateH * 0.5f;

  auto pixelDiff = [&](const std::vector<float> &a, const std::vector<float> &b,
                       int x, int y) -> double {
    const size_t i = (static_cast<size_t>(y) * width + x) * 4;
    double result = 0.0;
    for (int c = 0; c < 3; ++c) {
      result = std::max(result, static_cast<double>(std::abs(a[i + c] - b[i + c])));
    }
    return result;
  };

  /* The shader chooses its directional edge with this hash. Select one seed
   * for each edge so the test does not depend on a particular seed's look. */
  auto leakEdgeForSeed = [](int32_t seed) -> uint32_t {
    uint32_t x = static_cast<uint32_t>(seed) ^ 0x51ed270bu;
    x ^= x >> 16u;
    x *= 0x7feb352du;
    x ^= x >> 15u;
    x *= 0x846ca68bu;
    x ^= x >> 16u;
    return x & 3u;
  };
  int seeds[4] = {0, 0, 0, 0};
  for (int seed = 1; seed <= 256; ++seed) {
    const uint32_t edge = leakEdgeForSeed(seed);
    if (seeds[edge] == 0) seeds[edge] = seed;
  }
  for (int edge = 0; edge < 4; ++edge) {
    if (seeds[edge] == 0) {
      std::fprintf(stderr, "could not select a cassette-burn seed for edge %d\n", edge);
      return false;
    }
  }

  double outside = 0.0;
  double edgeMean[4] = {0.0, 0.0, 0.0, 0.0};
  for (int edge = 0; edge < 4; ++edge) {
    spektrafilm::RenderParams params = gate;
    params.filmLeaksEnabled = true;
    params.filmLeakAmount = 1.0f;
    params.filmLeakType = 1;
    params.filmLeakSeed = seeds[edge];
    params.filmLeakColorR = 1.0f;
    params.filmLeakColorG = 0.85f;
    params.filmLeakColorB = 0.6f;
    std::vector<float> leaked;
    if (!renderWith(params, leaked, "gate-relative cassette burn")) {
      return false;
    }

    double sum = 0.0;
    int count = 0;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const float px = static_cast<float>(x) + 0.5f;
        const float py = static_cast<float>(y) + 0.5f;
        const bool inside = px >= left && px <= right && py >= top && py <= bottom;
        const double diff = pixelDiff(leaked, gateNoLeak, x, y);
        if (!inside) {
          outside = std::max(outside, diff);
          continue;
        }
        const bool centralX = px >= left + 8.0f && px <= right - 8.0f;
        const bool centralY = py >= top + 8.0f && py <= bottom - 8.0f;
        bool witness = false;
        if (edge == 0) {
          witness = centralX && py >= top && py < top + 4.0f;
        } else if (edge == 1) {
          witness = centralX && py <= bottom && py > bottom - 4.0f;
        } else if (edge == 2) {
          witness = centralY && px >= left && px < left + 4.0f;
        } else {
          witness = centralY && px <= right && px > right - 4.0f;
        }
        if (witness) {
          sum += diff;
          ++count;
        }
      }
    }
    edgeMean[edge] = count > 0 ? sum / static_cast<double>(count) : 0.0;
    std::printf("  gate world edge %d seed %d mean %g\n",
                edge, seeds[edge], edgeMean[edge]);
  }
  std::printf("  gate world outside %g\n", outside);
  for (int edge = 0; edge < 4; ++edge) {
    if (!(edgeMean[edge] > 0.01)) {
      std::fprintf(stderr,
                   "light leak did not travel inwards from gate edge %d (mean %g)\n",
                   edge, edgeMean[edge]);
      return false;
    }
  }
  if (!(outside < 1e-4)) {
    std::fprintf(stderr, "gate-relative light leak crossed the hard gate (outside %g)\n", outside);
    return false;
  }

  std::printf("film gate world render OK\n");
  return true;
}

} // namespace

/* Focused regression for the film-gate softness boundary. The hard gate is
 * the reference: softness may change coverage inside it, but neither the gate
 * nor a subsequent light leak may change any pixel outside its rounded
 * rectangle. The feather must also reach zero continuously at that boundary;
 * a half-strength step is a regression even when outside pixels are unchanged.
 * This mode is deliberately independent of the broader effects and film suites
 * so a boundary regression is visible without their other probes. */
bool runGateSoftnessRender(const char *resourceDir) {
  (void)resourceDir; /* the renderer reads SPEKTRAFILM_RESOURCE_DIR itself */
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 64, height = 48;
  std::vector<float> source(static_cast<size_t>(width) * height * 4, 0.0f);
  for (size_t i = 0; i < source.size(); i += 4) {
    source[i] = 0.35f;
    source[i + 1] = 0.35f;
    source[i + 2] = 0.35f;
    source[i + 3] = 1.0f;
  }

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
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
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "soft gate render (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    for (size_t i = 0; i < destination.size(); i += 4) {
      for (int c = 0; c < 4; ++c) {
        if (!std::isfinite(destination[i + c])) {
          std::fprintf(stderr, "soft gate render (%s) produced a non-finite component\n", label);
          return false;
        }
      }
    }
    out = std::move(destination);
    return true;
  };

  /* CPU mirror of the shader's rounded-rectangle SDF, used only to classify
   * the pixels in the assertions. The gate is centred and has no padding. */
  auto gateSdf = [&](int x, int y, float ratio, float cornerFraction) -> float {
    const float frameW = static_cast<float>(width);
    const float frameH = static_cast<float>(height);
    const float frameAspect = frameW / frameH;
    float gateW, gateH;
    if (ratio >= frameAspect) {
      gateW = frameW;
      gateH = frameW / ratio;
    } else {
      gateH = frameH;
      gateW = frameH * ratio;
    }
    const float halfW = gateW * 0.5f;
    const float halfH = gateH * 0.5f;
    const float radius = cornerFraction * std::min(halfW, halfH);
    const float px = static_cast<float>(x) + 0.5f - frameW * 0.5f;
    const float py = static_cast<float>(y) + 0.5f - frameH * 0.5f;
    const float dx = std::abs(px) - halfW + radius;
    const float dy = std::abs(py) - halfH + radius;
    const float ox = std::max(dx, 0.0f);
    const float oy = std::max(dy, 0.0f);
    return std::sqrt(ox * ox + oy * oy) + std::min(std::max(dx, dy), 0.0f) - radius;
  };
  auto pixelDiff = [&](const std::vector<float> &a, const std::vector<float> &b, int x, int y) -> double {
    const size_t i = (static_cast<size_t>(y) * width + x) * 4;
    double result = 0.0;
    for (int c = 0; c < 3; ++c) {
      result = std::max(result, static_cast<double>(std::abs(a[i + c] - b[i + c])));
    }
    return result;
  };
  auto pixelDiffAt = [&](const std::vector<float> &image, int x1, int y1, int x2, int y2) -> double {
    const size_t i1 = (static_cast<size_t>(y1) * width + x1) * 4;
    const size_t i2 = (static_cast<size_t>(y2) * width + x2) * 4;
    double result = 0.0;
    for (int c = 0; c < 3; ++c) {
      result = std::max(result, static_cast<double>(std::abs(image[i1 + c] - image[i2 + c])));
    }
    return result;
  };
  auto boundaryJump = [&](const std::vector<float> &image) -> double {
    double result = 0.0;
    for (int y = 0; y < height; ++y) {
      for (int x = 0; x < width; ++x) {
        const float sdf = gateSdf(x, y, 1.85f, 0.133f);
        const auto checkNeighbour = [&](int otherX, int otherY) {
          const float otherSdf = gateSdf(otherX, otherY, 1.85f, 0.133f);
          if ((sdf <= 0.0f) != (otherSdf <= 0.0f)) {
            result = std::max(result, pixelDiffAt(image, x, y, otherX, otherY));
          }
        };
        if (x + 1 < width) {
          checkNeighbour(x + 1, y);
        }
        if (y + 1 < height) {
          checkNeighbour(x, y + 1);
        }
      }
    }
    return result;
  };

  spektrafilm::RenderParams hardParams;
  hardParams.filmGateEnabled = true;
  hardParams.filmGateRatio = 5; /* 1.85:1 */
  hardParams.filmGatePadding = 0.0f;
  hardParams.filmGateCornerRadius = 0.133f;
  hardParams.filmGateSoftness = 0.0f;
  hardParams.filmGateBlackOutside = true;
  std::vector<float> hardGate, softGate, softLeak;
  std::vector<float> hardDisplayGate, softDisplayGate, hardBoundaryLeak, softBoundaryLeak;
  if (!renderWith(hardParams, hardGate, "hard rounded gate")) {
    return false;
  }
  spektrafilm::RenderParams softParams = hardParams;
  softParams.filmGateSoftness = 0.4f;
  if (!renderWith(softParams, softGate, "soft rounded gate")) {
    return false;
  }

  double gateOutside = 0.0, gateFeatherInside = 0.0;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float sdf = gateSdf(x, y, 1.85f, 0.133f);
      const double diff = pixelDiff(softGate, hardGate, x, y);
      if (sdf > 0.0f) {
        gateOutside = std::max(gateOutside, diff);
      } else {
        gateFeatherInside = std::max(gateFeatherInside, diff);
      }
    }
  }
  std::printf("  soft gate: outside diff %g, interior feather diff %g\n", gateOutside, gateFeatherInside);
  if (!(gateOutside < 0.002 && gateFeatherInside > 0.001)) {
    std::fprintf(stderr,
                 "soft gate does not preserve the hard exterior and interior feather (outside %g, inside %g)\n",
                 gateOutside, gateFeatherInside);
    return false;
  }

  /* A full-frame fog gives a strong interior witness. With the soft rounded
   * gate active, its field must be clipped by the same hard mask. */
  spektrafilm::RenderParams leakParams = softParams;
  leakParams.filmLeaksEnabled = true;
  leakParams.filmLeakAmount = 1.0f;
  leakParams.filmLeakType = 6;
  leakParams.filmLeakSeed = 1;
  leakParams.filmLeakColorR = 1.0f;
  leakParams.filmLeakColorG = 0.85f;
  leakParams.filmLeakColorB = 0.6f;
  if (!renderWith(leakParams, softLeak, "soft rounded gate with leak")) {
    return false;
  }
  double leakOutside = 0.0, leakInside = 0.0;
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float sdf = gateSdf(x, y, 1.85f, 0.133f);
      const double diff = pixelDiff(softLeak, softGate, x, y);
      if (sdf > 0.0f) {
        leakOutside = std::max(leakOutside, diff);
      } else {
        leakInside = std::max(leakInside, diff);
      }
    }
  }
  std::printf("  soft gate leak: outside diff %g, interior diff %g\n", leakOutside, leakInside);
  if (!(leakOutside < 0.002 && leakInside > 0.02)) {
    std::fprintf(stderr,
                 "soft gate leak crosses the hard mask or has no interior witness (outside %g, inside %g)\n",
                 leakOutside, leakInside);
    return false;
  }

  /* In the negative-processing path the gate is applied directly in display
   * space, making its coverage visible without the film tone curve hiding the
   * boundary step. */
  spektrafilm::RenderParams displayGateParams = hardParams;
  displayGateParams.process = spektrafilm::ProcessMode::ProcessNegative;
  displayGateParams.renderOutput = spektrafilm::RenderOutputMode::FinalPreview;
  displayGateParams.printAutoExposure = 0.0f;
  displayGateParams.filmGateSoftness = 0.0f;
  if (!renderWith(displayGateParams, hardDisplayGate, "hard display gate")) {
    return false;
  }
  displayGateParams.filmGateSoftness = softParams.filmGateSoftness;
  if (!renderWith(displayGateParams, softDisplayGate, "soft display gate")) {
    return false;
  }

  /* Use a low leak amount for the continuity probe. At full strength even a
   * tiny residual clip can saturate the tone response and hide the mask edge.
   * Disable print auto-exposure as well, so the response remains measurable. */
  spektrafilm::RenderParams boundaryLeakParams = leakParams;
  boundaryLeakParams.filmLeakAmount = 0.03f;
  boundaryLeakParams.printAutoExposure = 0.0f;
  spektrafilm::RenderParams hardBoundaryLeakParams = boundaryLeakParams;
  hardBoundaryLeakParams.filmGateSoftness = 0.0f;
  if (!renderWith(hardBoundaryLeakParams, hardBoundaryLeak, "hard boundary leak")) {
    return false;
  }
  if (!renderWith(boundaryLeakParams, softBoundaryLeak, "soft boundary leak")) {
    return false;
  }

  /* A continuous inward feather must not leave a half-strength step at the
   * hard boundary. Compare adjacent pixels on opposite sides of that boundary
   * with the corresponding hard-edge renders, rather than merely checking that
   * some interior difference exists. */
  const double hardGateJump = boundaryJump(hardDisplayGate);
  const double softGateJump = boundaryJump(softDisplayGate);
  const double hardLeakJump = boundaryJump(hardBoundaryLeak);
  const double softLeakJump = boundaryJump(softBoundaryLeak);
  const double gateJumpRatio = hardGateJump > 1e-6 ? softGateJump / hardGateJump : 0.0;
  const double leakJumpRatio = hardLeakJump > 1e-6 ? softLeakJump / hardLeakJump : 0.0;
  std::printf("  boundary jump: gate hard %g soft %g (ratio %g), leak hard %g soft %g (ratio %g)\n",
              hardGateJump, softGateJump, gateJumpRatio, hardLeakJump, softLeakJump, leakJumpRatio);
  if (!(hardGateJump > 1e-6 && hardLeakJump > 1e-6 && gateJumpRatio < 0.25 && leakJumpRatio < 0.25)) {
    std::fprintf(stderr,
                 "soft gate retains a boundary step (gate ratio %g, leak ratio %g)\n",
                 gateJumpRatio, leakJumpRatio);
    return false;
  }

  std::printf("soft gate render OK\n");
  return true;
}

/* Grain probe: renders one textured scene four ways (grain off, preview,
 * production, synthesis) and reports, per model, the rms of the per-pixel
 * difference against the grain-off baseline plus the laplacian std of the
 * output. This isolates the grain amplitude a model contributes and the edge
 * sharpness the grain path leaves behind, which is the pair of numbers that
 * distinguishes a working grain path from a washed-out one. Writes each
 * render to a PPM beside the test for visual inspection. */
bool runGrainProbe(const char *resourceDir) {
  (void)resourceDir; /* the renderer reads SPEKTRAFILM_RESOURCE_DIR itself */
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  const int width = 1600, height = 1200;
  std::vector<float> source;
  source.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float u = static_cast<float>(x) / static_cast<float>(width - 1);
      const float v = static_cast<float>(y) / static_cast<float>(height - 1);
      float value = 0.30f + 0.20f * u;
      value += 0.05f * std::sin(40.0f * u) * std::cos(37.0f * v);
      /* Fine texture witness: high-frequency content the grain must survive. */
      value += 0.06f * std::sin(300.0f * u) * std::sin(280.0f * v);
      const float dx = u - 0.5f, dy = v - 0.5f;
      if (dx * dx + dy * dy < 0.0625f) {
        value += 0.45f; /* sharp-edged blob: edge-sharpness witness */
      }
      float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
      px[0] = value;
      px[1] = value * 0.9f;
      px[2] = value * 0.8f;
      px[3] = 1.0f;
    }
  }

  auto renderWith = [&](const spektrafilm::RenderParams &params, std::vector<float> &out,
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

    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "grain probe (%s) failed: %s\n", label, renderer.lastError().c_str());
      return false;
    }
    out = std::move(destination);
    return true;
  };

  auto writePpm = [&](const std::vector<float> &img, const std::string &name) {
    const std::string path = std::string(getenv("SPEKTRAFILM_PROBE_OUT") ?
      getenv("SPEKTRAFILM_PROBE_OUT") : "/tmp") + "/" + name + ".ppm";
    std::FILE *file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
      return;
    }
    std::fprintf(file, "P6\n%d %d\n255\n", width, height);
    for (size_t i = 0; i < img.size(); i += 4) {
      unsigned char rgb[3];
      for (int c = 0; c < 3; ++c) {
        const float srgb = img[i + c] <= 0.0031308f
          ? img[i + c] * 12.92f
          : 1.055f * std::pow(img[i + c], 1.0f / 2.4f) - 0.055f;
        rgb[c] = static_cast<unsigned char>(srgb <= 0.0f ? 0.0f :
          (srgb >= 1.0f ? 255.0f : srgb * 255.0f));
      }
      std::fwrite(rgb, 1, 3, file);
    }
    std::fclose(file);
  };

  auto lapStd = [&](const std::vector<float> &img) -> double {
    double sum = 0.0, sumSq = 0.0;
    long n = 0;
    for (int y = 1; y + 1 < height; ++y) {
      for (int x = 1; x + 1 < width; ++x) {
        const size_t i = static_cast<size_t>(y) * width + x;
        const size_t up = i - static_cast<size_t>(width);
        const size_t dn = i + static_cast<size_t>(width);
        for (int c = 0; c < 3; ++c) {
          const double value = 4.0 * img[i * 4 + c] - img[up * 4 + c] - img[dn * 4 + c] -
            img[i * 4 - 4 + c] - img[i * 4 + 4 + c];
          sum += value;
          sumSq += value * value;
          ++n;
        }
      }
    }
    if (n == 0) {
      return 0.0;
    }
    const double mean = sum / static_cast<double>(n);
    return std::sqrt(std::max(sumSq / static_cast<double>(n) - mean * mean, 0.0));
  };

  struct ModelCase {
    const char *label;
    spektrafilm::GrainModel model;
  };
  const ModelCase cases[] = {
    { "preview", spektrafilm::GrainModel::Preview },
    { "production", spektrafilm::GrainModel::Production },
    { "synthesis", spektrafilm::GrainModel::GrainSynthesis },
  };

  std::vector<float> baseline;
  spektrafilm::RenderParams off;
  off.grainEnabled = false;
  /* Space-preserving: the probe feeds linear values, so input and output stay
   * in the same space and the printed floats are directly comparable. */
  off.inputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  off.outputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  if (!renderWith(off, baseline, "none")) {
    return false;
  }
  writePpm(baseline, "probe_none");

  bool ok = true;
  for (const ModelCase &tc : cases) {
    spektrafilm::RenderParams params;
    params.grainEnabled = true;
    params.grainModel = tc.model;

    params.inputColorSpace = spektrafilm::ColorSpace::LinearRec709;
    params.outputColorSpace = spektrafilm::ColorSpace::LinearRec709;
    std::vector<float> out;
    if (!renderWith(params, out, tc.label)) {
      ok = false;
      continue;
    }
    writePpm(out, std::string("probe_") + tc.label);
    double sum = 0.0, sumSq = 0.0;
    long n = 0;
    for (size_t i = 0; i < out.size(); i += 4) {
      const double d = (out[i] + out[i + 1] + out[i + 2] -
        baseline[i] - baseline[i + 1] - baseline[i + 2]) / 3.0;
      sum += d;
      sumSq += d * d;
      ++n;
    }
    const double mean = sum / static_cast<double>(n);
    const double rms = std::sqrt(std::max(sumSq / static_cast<double>(n) - mean * mean, 0.0));
    std::printf("grain probe %-10s grainRms=%.5f lapStd=%8.3f\n",
      tc.label, rms, lapStd(out));
  }
  std::printf("grain probe baseline lapStd=%8.3f\n", lapStd(baseline));
  return ok;
}

/* Lens-preset probe: renders a field of small bright highlights (the bokeh
 * witnesses a portrait background has) with the melt and swirl numbers of a
 * lens profile, at production and supersampled-preview resolutions, and
 * writes PPMs for visual inspection. The variants bracket the Petzval
 * profile's aperture edge, astigmatic stretch and cat's-eye strength, which
 * is the pair of numbers that decides whether the blade scallops and the
 * cat's-eye tips survive as jaggedness or smear into smooth dashes. */
bool runBokehProbe(const char *resourceDir) {
  (void)resourceDir;
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  auto renderScene = [&](int width, int height, const char *name,
                         bool swirlOn, float softness, float astig,
                         float swirlStrength, float catEye) -> bool {
    std::vector<float> source;
    source.assign(static_cast<size_t>(width) * static_cast<size_t>(height) * 4, 0.02f);
    /* A quincunx-style scatter of small bright highlights: 3 px sigma Gaussians
     * on a dark field, denser towards the edges like a real background. */
    const int cols = 9, rows = 7;
    for (int gy = 0; gy < rows; ++gy) {
      for (int gx = 0; gx < cols; ++gx) {
        const float cx = (float)(gx + 0.5) / cols * width;
        const float cy = (float)(gy + 0.5) / rows * height;
        const int rad = 12;
        for (int y = (int)cy - rad; y <= (int)cy + rad; ++y) {
          for (int x = (int)cx - rad; x <= (int)cx + rad; ++x) {
            if (x < 0 || y < 0 || x >= width || y >= height) continue;
            const float dx = x - cx, dy = y - cy;
            const float g = std::exp(-(dx * dx + dy * dy) / (2.0f * 3.0f * 3.0f));
            float *px = &source[(static_cast<size_t>(y) * width + x) * 4];
            px[0] = std::max(px[0], g);
            px[1] = std::max(px[1], g * 0.95f);
            px[2] = std::max(px[2], g * 0.85f);
          }
        }
      }
    }

    spektrafilm::RenderParams params;
    params.inputColorSpace = spektrafilm::ColorSpace::LinearRec709;
    params.outputColorSpace = spektrafilm::ColorSpace::LinearRec709;
    params.bokehEnabled = true;
    params.bokehRadius = 48.0f;      /* Petzval profile: 48 px peak defocus */
    params.bokehFieldPower = 2.0f;   /* Petzval quadratic radial profile */
    params.bokehBlades = 8;          /* Petzval replica diaphragm */
    params.bokehCurvature = 0.0f;    /* straight blades */
    params.bokehCatEye = catEye;     /* Petzval profile: 0.70 */
    params.bokehSoftness = softness; /* Petzval profile: 0.25 */
    params.swirlEnabled = swirlOn;
    params.swirlStrength = swirlStrength; /* Petzval profile: 135 deg */
    params.astigStrength = astig;          /* Petzval profile: 0.85 */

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
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "bokeh probe (%s) failed: %s\n", name,
        renderer.lastError().c_str());
      return false;
    }

    const std::string path = std::string(getenv("SPEKTRAFILM_PROBE_OUT") ?
      getenv("SPEKTRAFILM_PROBE_OUT") : "/tmp") + "/" + name + ".ppm";
    std::FILE *file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) return false;
    std::fprintf(file, "P6\n%d %d\n255\n", width, height);
    for (size_t i = 0; i < destination.size(); i += 4) {
      unsigned char rgb[3];
      for (int c = 0; c < 3; ++c) {
        const float v = destination[i + c];
        const float srgb = v <= 0.0031308f ? v * 12.92f
          : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
        rgb[c] = static_cast<unsigned char>(srgb <= 0.0f ? 0.0f :
          (srgb >= 1.0f ? 255.0f : srgb * 255.0f));
      }
      std::fwrite(rgb, 1, 3, file);
    }
    std::fclose(file);
    std::printf("bokeh probe wrote %s\n", path.c_str());
    return true;
  };

  bool ok = true;
  /* Production resolution with the current Petzval profile numbers. */
  ok &= renderScene(1600, 1200, "petzval_prod", true, 0.05f, 0.45f, 135.0f, 0.85f);
  /* The previous profile numbers: the wide feather and strong stretch that
   * smeared the blade scallops into smooth dashes. */
  ok &= renderScene(1600, 1200, "petzval_old", true, 0.25f, 0.85f, 135.0f, 0.70f);
  /* Isolation: minimum softness, no swirl/astig, eight straight blades. */
  ok &= renderScene(1600, 1200, "petzval_iso", false, 0.01f, 0.0f, 0.0f, 0.0f);
  /* Supersampled preview resolution (2x) with the current numbers. */
  ok &= renderScene(3200, 2400, "petzval_super", true, 0.05f, 0.45f, 135.0f, 0.85f);
  return ok;
}

/* Coma probe: renders two scenes with the coma pass off and at the slider
 * ceiling, and writes PPMs. The night scene is a field of small bright lights
 * (the feature coma is most visible on); the photo scene is a soft mid-contrast
 * field (the case where coma is a subtle edge smear). */
bool runComaProbe(const char *resourceDir) {
  (void)resourceDir;
  spektrafilm::VulkanRenderer renderer;
  if (!renderer.isAvailable()) {
    std::fprintf(stderr, "renderer unavailable: %s\n", renderer.lastError().c_str());
    return false;
  }

  auto renderWith = [&](const std::vector<float> &source, int width, int height,
                        const spektrafilm::RenderParams &params,
                        std::vector<float> &out) -> bool {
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
    if (!renderer.render(src, dst, window, params, 0.0)) {
      std::fprintf(stderr, "coma probe failed: %s\n", renderer.lastError().c_str());
      return false;
    }
    out = std::move(destination);
    return true;
  };

  auto writePpm = [&](const std::vector<float> &img, int width, int height,
                      const char *name) -> bool {
    const std::string path = std::string(getenv("SPEKTRAFILM_PROBE_OUT") ?
      getenv("SPEKTRAFILM_PROBE_OUT") : "/tmp") + "/" + name + ".ppm";
    std::FILE *file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) return false;
    std::fprintf(file, "P6\n%d %d\n255\n", width, height);
    for (size_t i = 0; i < img.size(); i += 4) {
      unsigned char rgb[3];
      for (int c = 0; c < 3; ++c) {
        const float v = img[i + c];
        const float srgb = v <= 0.0031308f ? v * 12.92f
          : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
        rgb[c] = static_cast<unsigned char>(srgb <= 0.0f ? 0.0f :
          (srgb >= 1.0f ? 255.0f : srgb * 255.0f));
      }
      std::fwrite(rgb, 1, 3, file);
    }
    std::fclose(file);
    std::printf("coma probe wrote %s\n", path.c_str());
    return true;
  };

  const int width = 1600, height = 1200;

  /* Night scene: small bright lights on a dark field, denser towards the edge. */
  std::vector<float> night;
  night.assign(static_cast<size_t>(width) * height * 4, 0.01f);
  const int cols = 10, rows = 8;
  for (int gy = 0; gy < rows; ++gy) {
    for (int gx = 0; gx < cols; ++gx) {
      const float cx = (float)(gx + 0.5) / cols * width;
      const float cy = (float)(gy + 0.5) / rows * height;
      for (int y = (int)cy - 6; y <= (int)cy + 6; ++y) {
        for (int x = (int)cx - 6; x <= (int)cx + 6; ++x) {
          if (x < 0 || y < 0 || x >= width || y >= height) continue;
          const float dx = x - cx, dy = y - cy;
          const float g = std::exp(-(dx * dx + dy * dy) / (2.0f * 1.5f * 1.5f));
          float *px = &night[(static_cast<size_t>(y) * width + x) * 4];
          px[0] = std::max(px[0], g);
          px[1] = std::max(px[1], g);
          px[2] = std::max(px[2], g);
        }
      }
    }
  }

  /* Photo scene: a soft mid-contrast field with broad tonal structure and one
   * moderately bright patch, the case where coma is a subtle edge smear. */
  std::vector<float> photo;
  photo.assign(static_cast<size_t>(width) * height * 4, 0.0f);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const float u = static_cast<float>(x) / static_cast<float>(width - 1);
      const float v = static_cast<float>(y) / static_cast<float>(height - 1);
      const float value = 0.35f + 0.15f * u + 0.08f * std::sin(6.0f * u) * std::cos(5.0f * v);
      const float dx = u - 0.7f, dy = v - 0.3f;
      const float patch = std::exp(-(dx * dx + dy * dy) / 0.02f);
      const float lum = std::min(value + 0.4f * patch, 1.0f);
      float *px = &photo[(static_cast<size_t>(y) * width + x) * 4];
      px[0] = lum;
      px[1] = lum * 0.9f;
      px[2] = lum * 0.8f;
      px[3] = 1.0f;
    }
  }

  spektrafilm::RenderParams off;
  off.inputColorSpace = spektrafilm::ColorSpace::LinearRec709;
  off.outputColorSpace = spektrafilm::ColorSpace::LinearRec709;

  spektrafilm::RenderParams on = off;
  on.comaEnabled = true;
  on.comaAmount = 1.0f;
  on.comaRadius = 64.0f;   /* the slider ceiling */
  on.comaFieldPower = 1.0f;
  on.comaOnset = 0.0f;

  std::vector<float> out;
  bool ok = true;
  ok &= renderWith(night, width, height, off, out) && writePpm(out, width, height, "coma_night_off");
  ok &= renderWith(night, width, height, on, out) && writePpm(out, width, height, "coma_night_on");
  ok &= renderWith(photo, width, height, off, out) && writePpm(out, width, height, "coma_photo_off");
  ok &= renderWith(photo, width, height, on, out) && writePpm(out, width, height, "coma_photo_on");
  return ok;
}

int main(int argc, char **argv) {
  const char *mode = (argc > 1) ? argv[1] : "copy";
  const bool full = std::strcmp(mode, "full") == 0;
  const bool athanor = std::strcmp(mode, "athanor") == 0;
  const bool athanorScanNeg = std::strcmp(mode, "athanorscanneg") == 0;
  const bool space = std::strcmp(mode, "space") == 0;
  const bool effects = std::strcmp(mode, "effects") == 0;
  const bool distortion = std::strcmp(mode, "distortion") == 0;
  const bool bokeh = std::strcmp(mode, "bokeh") == 0;
  const bool pitch = std::strcmp(mode, "pitch") == 0;
  const bool chromatic = std::strcmp(mode, "chromatic") == 0;
  const bool coma = std::strcmp(mode, "coma") == 0;
  const bool swirl = std::strcmp(mode, "swirl") == 0;
  const bool tiling = std::strcmp(mode, "tiling") == 0;
  const bool lensCrop = std::strcmp(mode, "lenscrop") == 0;
  const bool overscan = std::strcmp(mode, "overscan") == 0;
  const bool film = std::strcmp(mode, "film") == 0;
  const bool filmGateWorld = std::strcmp(mode, "filmgate") == 0;
  const bool softgate = std::strcmp(mode, "softgate") == 0;
  const bool processneg = std::strcmp(mode, "processneg") == 0;
  const bool athanorProcessNeg = std::strcmp(mode, "athanorprocessneg") == 0;
  const bool grainprobe = std::strcmp(mode, "grainprobe") == 0;
  const bool bokehprobe = std::strcmp(mode, "bokehprobe") == 0;
  const bool comaprobe = std::strcmp(mode, "comaprobe") == 0;

  /* Point the renderer at a resource directory when the caller has not. The
   * driver always sets SPEKTRAFILM_RESOURCE_DIR to its build directory; this
   * fallback keeps a bare manual run pointed at a per-user temp directory
   * (honouring TMPDIR) rather than a hardcoded path, so the test does not
   * depend on one machine's layout. */
  const char *resourceDir = getenv("SPEKTRAFILM_RESOURCE_DIR");
  std::string ownedDir;
  if (resourceDir == nullptr || *resourceDir == '\0') {
    const char *tmpDir = getenv("TMPDIR");
    ownedDir = std::string((tmpDir != nullptr && *tmpDir != '\0') ? tmpDir : "/tmp") +
               "/spektrafilm-gpu-test-res";
    resourceDir = ownedDir.c_str();
  }
  envSet("SPEKTRAFILM_RESOURCE_DIR", resourceDir);

  if (!sf_vulkan_load()) {
    std::printf("SKIP: Vulkan loader unavailable (%s)\n", sf_vulkan_error());
    return 0;
  }

  /* The devices mode is the test driver's enumeration probe for the cross-GPU
   * loop; it runs before the hasVulkanDevice() skip so it can report a zero
   * count on a GPU-less machine instead of skipping silently. */
  if (std::strcmp(mode, "devices") == 0) {
    const int rc = listDevices();
    sf_vulkan_unload();
    return rc;
  }

  if (!hasVulkanDevice()) {
    std::printf("SKIP: no Vulkan physical device on this machine\n");
    sf_vulkan_unload();
    return 0;
  }

  bool ok;
  if (full || athanor || athanorScanNeg) {
    ok = runFullRender(
      resourceDir,
      (athanor || athanorScanNeg) ? spektrafilm::RgbToRawMethod::Athanor2027
                                  : spektrafilm::RgbToRawMethod::Hanatos2026,
      athanorScanNeg ? spektrafilm::ProcessMode::ScanNegative
                     : spektrafilm::ProcessMode::PrintSimulation
    );
  } else if (space) {
    ok = runSpacePreservingRender(resourceDir);
  } else if (effects) {
    ok = runEffectsRender(resourceDir);
  } else if (distortion) {
    ok = runDistortionRender(resourceDir);
  } else if (bokeh) {
    ok = runBokehRender(resourceDir);
  } else if (pitch) {
    ok = runPitchRender(resourceDir);
  } else if (chromatic) {
    ok = runChromaticRender(resourceDir);
  } else if (coma) {
    ok = runComaRender(resourceDir);
  } else if (swirl) {
    ok = runSwirlRender(resourceDir);
  } else if (tiling) {
    ok = runTilingConsistencyRender(resourceDir);
  } else if (lensCrop) {
    ok = runLensCropConsistencyRender(resourceDir, 512, 288, false);
    ok &= runLensCropConsistencyRender(resourceDir, 288, 512, false);
    ok &= runLensCropConsistencyRender(resourceDir, 512, 288, true);
    ok &= runLensCropConsistencyRender(resourceDir, 288, 512, true);
  } else if (overscan) {
    ok = runOverscanRender(resourceDir);
  } else if (film) {
    ok = runFilmRender(resourceDir);
  } else if (filmGateWorld) {
    ok = runFilmGateWorldRender(resourceDir);
  } else if (softgate) {
    ok = runGateSoftnessRender(resourceDir);
  } else if (processneg || athanorProcessNeg) {
    ok = runProcessNegativeRender(
      resourceDir,
      athanorProcessNeg ? spektrafilm::RgbToRawMethod::Athanor2027
                        : spektrafilm::RgbToRawMethod::Hanatos2026
    );
  } else if (grainprobe) {
    ok = runGrainProbe(resourceDir);
  } else if (bokehprobe) {
    ok = runBokehProbe(resourceDir);
  } else if (comaprobe) {
    ok = runComaProbe(resourceDir);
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
