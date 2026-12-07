/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SpektraResourceProvider.h — the renderer's resource-loading seam.
 *
 * The Vulkan renderer loads its SPIR-V shader modules and float32 LUT
 * resources through a ResourceProvider. The disk provider (the default)
 * resolves resources against the filesystem, exactly as upstream does; the
 * shipping plug-in installs an embedded provider that serves them from RCDATA
 * instead. This keeps the renderer's disk-loading code isolated from the
 * host's resource strategy, so upstream renderer updates remain bounded
 * merges (docs/VULKAN_GPU_PLAN.md, "Resource-provider seam").
 *
 * C++ only: the interface uses std::vector/std::string, so it is included
 * from C++ translation units (the renderer and the host's embedded provider),
 * not from the C filter loop.
 */
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace spektrafilm {

/* Reads the renderer's resources by their relative resource name. Both
 * methods return false and set error on failure; out is left untouched. */
class ResourceProvider {
public:
  virtual ~ResourceProvider() = default;

  /* Reads a SPIR-V shader module. relativePath is the renderer's resource
   * name, e.g. "shaders/SpektraCopy.comp.spv". */
  virtual bool readSpirv(
    const char *relativePath,
    std::vector<uint32_t> &out,
    std::string &error
  ) = 0;

  /* Reads a float32 LUT resource of exactly expectedElementCount elements. */
  virtual bool readFloat(
    const char *relativePath,
    uint32_t expectedElementCount,
    std::vector<float> &out,
    std::string &error
  ) = 0;
};

/* The default disk-backed provider. Resolves relativePath against
 * SPEKTRAFILM_RESOURCE_DIR, then the module's Resources directory, then the
 * module directory, then the current directory, in that order. */
ResourceProvider &diskResourceProvider();

/* Installs provider for subsequent renderer resource loads. Passing null
 * restores the disk provider. The renderer does not take ownership; the
 * provider must outlive every renderer that uses it. Call before the first
 * render; the pointer is never mutated afterwards. */
void setResourceProvider(ResourceProvider *provider);

/* Internal: the active provider pointer, owned by SpektraResourceProvider.cpp.
 * Null means "use the disk provider". The renderer's active-provider lookup
 * reads this; hosts do not touch it directly. */
extern ResourceProvider *gResourceProvider;

} // namespace spektrafilm
