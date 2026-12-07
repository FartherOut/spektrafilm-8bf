/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_gpu_resources.h — the embedded Vulkan resource provider's entry point.
 *
 * The shipping .8bf serves the Vulkan renderer's SPIR-V shader modules and
 * float32 LUTs from embedded RCDATA instead of the filesystem. The provider
 * (src/sf_gpu_resources.cpp) implements the ResourceProvider seam
 * (spektra-core/gpu/SpektraResourceProvider.h) over sf_asset_lookup and is
 * installed once at plugin load. See docs/VULKAN_GPU_PLAN.md
 * "Resource-provider seam". */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Installs the embedded resource provider for the Vulkan renderer. Called once
 * from DllMain (after the RCDATA hinstance is set), before the first render.
 * Inert until the renderer joins the build at the phase 4 cutover: nothing
 * reads the provider pointer until then. */
void sf_gpu_install_resource_provider(void);

#ifdef __cplusplus
}
#endif
