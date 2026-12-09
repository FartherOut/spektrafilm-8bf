/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_tex.h — Vulkan preview texture for the parameter dialog
 * (docs/VULKAN_GPU_PLAN.md, phase 3).
 *
 * An RGBA8 UNORM image the dialog renders the preview into and draws with
 * ImGui::Image. It hands ImGui a descriptor set, registered with the ImGui
 * Vulkan backend through ImGui_ImplVulkan_AddTexture (so the backend must be
 * initialised first).
 *
 * The image is GPU-local (DEVICE_LOCAL where available) for good sampling;
 * uploads go through a host-visible staging buffer copied into it with
 * vkCmdCopyBufferToImage, the same pattern the ImGui backend uses for its font
 * atlas. The upload is synchronous (vkQueueWaitIdle).
 *
 * All functions return 1 on success / 0 on failure; on failure
 * sf_vulkan_tex_last_error() explains why. */
#pragma once

#include "sf_vulkan_gui.h" /* pulls in <vulkan/vulkan.h> with VK_NO_PROTOTYPES */

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sf_vulkan_tex sf_vulkan_tex;

/* Create an (initially empty) preview texture on the GUI framework's device.
 * The ImGui Vulkan backend must already be initialised (the descriptor set is
 * registered through ImGui_ImplVulkan_AddTexture). Returns NULL on failure
 * (see sf_vulkan_tex_last_error). */
sf_vulkan_tex *sf_vulkan_tex_create(sf_vulkan_gui *g);

/* Upload w*h RGBA8 pixels (top-down). (Re)allocates the image if the size
 * changed. Returns 1 on success. */
int sf_vulkan_tex_update(sf_vulkan_tex *t, int w, int h,
                         const unsigned char *rgba);

void sf_vulkan_tex_destroy(sf_vulkan_tex *t);

/* The ImGui texture identifier for ImGui::Image: a VkDescriptorSet cast to
 * void* (ImTextureID is ImU64, so it fits). NULL until the first successful
 * update. */
void *sf_vulkan_tex_srv(sf_vulkan_tex *t);

/* Last error, or "" when none. */
const char *sf_vulkan_tex_last_error(void);

#ifdef __cplusplus
}
#endif
