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
 *   SpektraHanatos2025Spectra.f32    -> pack/spectra_lut.f32, SFS2 header
 *                                       stripped at read time.
 *
 * The spectra LUT is NOT embedded a second time. Per decision D4 the pack's
 * spectra asset is bit-identical to the generator's SpektraHanatos2025Spectra
 * .f32 (re-verified 2026-12-07), so reusing it saves ~11.9 MB in the binary.
 * The pack asset carries an SFS2 header (32-byte header + a 22-byte id
 * section); the float32 payload starts at offset 32 + id_len. gen_assets.py
 * re-encodes the payload to float32 (dtype 0), so the payload is exactly the
 * bytes the renderer expects once the header is skipped.
 *
 * Windows-only: sf_asset_lookup is the Win32 RCDATA backend (assets_win.c).
 * The Linux host builds and the headless render test use the disk provider.
 */
#include "SpektraResourceProvider.h"

#include <stdint.h>
#include <string.h>

#include "assets.h"
#include "sf_gpu_resources.h"

namespace spektrafilm {
namespace {

/* Reads a little-endian uint32 from a byte buffer (the SFS2 header is
 * little-endian; the shipping target is x64 Windows, but reading the bytes
 * explicitly keeps the strip correct and self-documenting). */
uint32_t read_u32_le(const unsigned char *p) {
  return static_cast<uint32_t>(p[0])
       | (static_cast<uint32_t>(p[1]) << 8)
       | (static_cast<uint32_t>(p[2]) << 16)
       | (static_cast<uint32_t>(p[3]) << 24);
}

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
    /* The spectra LUT is served from the pack asset with its SFS2 header
     * stripped; everything else is a plain gpu/-prefixed embedded resource. */
    if (strcmp(relativePath, "SpektraHanatos2025Spectra.f32") == 0) {
      return readSpectraLut(expectedElementCount, out, error);
    }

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

private:
  /* Loads pack/spectra_lut.f32, validates the SFS2 header, and returns the
   * float32 payload with the header (32 bytes + id_len) skipped. */
  bool readSpectraLut(uint32_t expectedElementCount,
                      std::vector<float> &out,
                      std::string &error) {
    size_t len = 0;
    const unsigned char *data = sf_asset_lookup("pack/spectra_lut.f32", &len);
    if (!data) {
      error = "Embedded spectra LUT asset not found: pack/spectra_lut.f32.";
      return false;
    }
    if (len < 32 || memcmp(data, "SFS2", 4) != 0) {
      error = "Embedded spectra LUT asset has no SFS2 header.";
      return false;
    }
    /* Header: "SFS2" + <iiiiiiI> = hdr_version, d0, d1, d2, dtype, hash,
     * id_len. dtype must be 0 (float32): gen_assets.py re-encodes the pack's
     * float16 payload to float32 at embed time. */
    const uint32_t dtype = read_u32_le(data + 20);
    const uint32_t id_len = read_u32_le(data + 28);
    if (dtype != 0u) {
      error = "Embedded spectra LUT asset is not float32 (dtype != 0).";
      return false;
    }
    const uint64_t payloadOffset = 32ull + id_len;
    if (len < payloadOffset) {
      error = "Embedded spectra LUT asset header runs past the end of the asset.";
      return false;
    }
    const uint64_t payloadBytes = len - payloadOffset;
    const uint64_t expectedBytes =
      static_cast<uint64_t>(expectedElementCount) * sizeof(float);
    if (payloadBytes != expectedBytes) {
      error = "Embedded spectra LUT payload size does not match the renderer's "
              "expected element count.";
      return false;
    }
    const float *payload = reinterpret_cast<const float *>(data + payloadOffset);
    out.assign(payload, payload + expectedElementCount);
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
