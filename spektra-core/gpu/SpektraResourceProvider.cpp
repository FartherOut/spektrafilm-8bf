/* SPDX-License-Identifier: GPL-3.0-or-later */
/* SpektraResourceProvider.cpp — the resource-provider global and setter.
 *
 * Split out of SpektraVulkanRenderer.cpp so the host's embedded provider
 * (hosts/ps8bf/src/sf_gpu_resources.cpp) can link against setResourceProvider()
 * without pulling in the whole renderer. The renderer's translation unit keeps
 * the disk provider and the active-provider lookup; this TU owns the single
 * global pointer and the install function. See docs/VULKAN_GPU_PLAN.md
 * "Resource-provider seam".
 */
#include "SpektraResourceProvider.h"

namespace spektrafilm {

/* The active provider. Null means "use the disk provider"; the host installs
 * its embedded provider once at plugin init via setResourceProvider(). */
ResourceProvider *gResourceProvider = nullptr;

void setResourceProvider(ResourceProvider *provider) {
  gResourceProvider = provider;
}

} // namespace spektrafilm
