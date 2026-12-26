/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_asset — read-only embedded asset store for the plugin builds.
 *
 * The Vulkan renderer's resource provider (hosts/ps8bf/src/sf_gpu_resources.cpp)
 * resolves embedded resources (the SPIR-V shader modules, the output-gamut LUT
 * and the three spectra LUTs) through sf_asset_lookup, which walks the generated
 * resource table (spektra-core/gpu/tools/gen_gpu_assets.py) and returns the
 * embedded bytes. The data-pack lookup table this header once described is
 * retired with the CPU render path (item 16); sf_assets/sf_assets_n remain as
 * an empty table so the portability shim's contract still holds.
 */
#pragma once

#include <stddef.h>

/* Consumed from C++ as well as C (the embedded Vulkan resource provider,
 * hosts/ps8bf/src/sf_gpu_resources.cpp, calls sf_asset_lookup), so the
 * declarations carry C linkage; a no-op for the C translation units. */
#ifdef __cplusplus
extern "C" {
#endif

typedef struct sf_asset_t
{
  const char *path;         /* normalised relative path, e.g. "gpu/shaders/SpektraCopy.comp.spv" */
  const unsigned char *data;
  size_t len;
} sf_asset_t;

extern const sf_asset_t sf_assets[];
extern const int sf_assets_n;

/* Exact-match lookup on a normalised path ("gpu/shaders/<Name>.comp.spv").
 * Returns the data pointer and length, or NULL when the path is not embedded. */
const unsigned char *sf_asset_lookup(const char *path, size_t *len);

#ifdef __cplusplus
}
#endif