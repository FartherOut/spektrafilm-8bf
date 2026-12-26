/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gpu_resources.cpp — the embedded ResourceProvider for the shipping .8bf.
 *
 * The Vulkan renderer loads its SPIR-V shader modules and float32 LUTs through
 * the ResourceProvider seam (spektra-core/gpu/SpektraResourceProvider.h). The
 * disk provider resolves them against the filesystem; this provider serves the
 * same resources from the plug-in's embedded RCDATA instead, via sf_asset_lookup
 * (hosts/ps8bf/src/assets_win.c). It is installed once at plugin init by
 * sf_gpu_install_resource_provider() and is the only resource path the shipping
 * build uses (docs/VULKAN_GPU_PLAN.md "Resource-provider seam").
 *
 * Resource mapping (renderer request -> embedded asset):
 *   shaders/<Name>.comp.spv          -> gpu/shaders/<Name>.comp.spv
 *   SpektraOutputGamutCompression.f32-> gpu/SpektraOutputGamutCompression.f32
 *   SpektraArctic2026Spectra.f32     -> gpu/SpektraArctic2026Spectra.f32
 *   SpektraAthanor2027Spectra.f32    -> gpu/SpektraAthanor2027Spectra.f32
 *   SpektraHanatos2025Spectra.f32    -> gpu/SpektraHanatos2025Spectra.f32
 *
 * Every resource is a plain gpu/-prefixed embedded asset served by the generic
 * path below. The Hanatos spectra LUT was previously served from the data pack's
 * pack/spectra_lut.f32 asset (decision D4, SFS2 header stripped at read time);
 * that mapping is retired as part of the CPU-path restructuring (item 16). The
 * build-time-generated LUT is bit-identical to the pack's float32 payload
 * (re-verified 2026-12-11), so the switch is output-neutral.
 *
 * Windows-only: sf_asset_lookup is the Win32 RCDATA backend (assets_win.c).
 * The Linux host builds and the headless render test use the disk provider.
 */
#include "SpektraResourceProvider.h"

#include <stdint.h>

#include "assets.h"
#include "sf_gpu_resources.h"

namespace spektrafilm {
namespace {

class EmbeddedResourceProvider : public ResourceProvider {
public:
  bool readSpirv(
    const char *relativePath,
    std::vector<uint32_t> &out,
    std::string &error
  ) override {
    /* The renderer asks for "shaders/<Name>.comp.spv"; the embedded asset is
     * keyed "gpu/shaders/<Name>.comp.spv". */
    const std::string asset = std::string("gpu/") + relativePath;
    size_t len = 0;
    const unsigned char *data = sf_asset_lookup(asset.c_str(), &len);
    if (!data) {
      error = std::string("Embedded Vulkan shader resource not found: ")
            + asset + ".";
      return false;
    }
    if (len == 0 || (len % sizeof(uint32_t)) != 0u) {
      error = "Embedded Vulkan shader resource has an invalid SPIR-V byte size: "
            + asset + ".";
      return false;
    }
    out.assign(reinterpret_cast<const uint32_t *>(data),
               reinterpret_cast<const uint32_t *>(data) + len / sizeof(uint32_t));
    return true;
  }

  bool readFloat(
    const char *relativePath,
    uint32_t expectedElementCount,
    std::vector<float> &out,
    std::string &error
  ) override {
    const std::string asset = std::string("gpu/") + relativePath;
    size_t len = 0;
    const unsigned char *data = sf_asset_lookup(asset.c_str(), &len);
    if (!data) {
      error = std::string("Embedded Vulkan float resource not found: ")
            + asset + ".";
      return false;
    }
    const uint64_t expectedBytes =
      static_cast<uint64_t>(expectedElementCount) * sizeof(float);
    if (len != expectedBytes) {
      error = "Embedded Vulkan float resource has an unexpected byte size: "
            + asset + ".";
      return false;
    }
    out.assign(reinterpret_cast<const float *>(data),
               reinterpret_cast<const float *>(data) + expectedElementCount);
    return true;
  }
};

} // namespace

} // namespace spektrafilm

/* Installs the embedded resource provider for the Vulkan renderer. Called once
 * from DllMain (plugin_main.c) after the RCDATA hinstance is set, before the
 * first render. The provider is a function-local static, so it outlives every
 * renderer that uses it and is destroyed at plugin unload. extern "C" so the C
 * plugin entry can call it. */
extern "C" void sf_gpu_install_resource_provider(void) {
  static spektrafilm::EmbeddedResourceProvider instance;
  spektrafilm::setResourceProvider(&instance);
}
