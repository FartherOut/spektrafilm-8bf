/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan.h — dynamic Vulkan loader for the spektrafilm GPU framework.
 *
 * The shipping .8bf must import only KERNEL32 / USER32 / GDI32 (decision D8),
 * so the Vulkan API is never linked: vulkan-1.dll (Windows) or libvulkan.so.1
 * (Linux) is opened at runtime and the entry points are resolved by name, the
 * same way the retired D3D11 stack (sf_d3d11.cpp) reached D3D11. The Khronos
 * headers are vendored under spektra-core/third_party/vulkan-headers
 * (decision D5).
 *
 * Mechanism: VK_NO_PROTOTYPES makes vulkan_core.h omit the vk* function
 * prototypes but keep the PFN_vk* typedefs. This header then declares each
 * entry point we use as an extern function-pointer global of that PFN type,
 * sf_vulkan.c defines the globals and fills them in, and every other
 * translation unit calls vkFoo(...) exactly as it would against a linked
 * loader. That keeps the renderer sources (phase 2, ported from the OFX
 * renderer) calling vk* directly, so the dynamic-loading adaptation stays
 * isolated here and upstream merges stay bounded.
 *
 * Include this header — never <vulkan/vulkan.h> directly — so VK_NO_PROTOTYPES
 * is always set before the Vulkan headers are seen. The build also passes
 * -DVK_NO_PROTOTYPES as a backstop.
 */
#pragma once

#ifndef VK_NO_PROTOTYPES
#define VK_NO_PROTOTYPES
#endif

#include <vulkan/vulkan.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * Loader lifecycle
 * ------------------------------------------------------------------------- */

/* Open the Vulkan loader library and resolve every entry point below.
 * Idempotent: a second call with the library already open returns 1 without
 * re-resolving. Returns 1 on success, 0 on failure (see sf_vulkan_error). */
int  sf_vulkan_load(void);

/* Close the library and clear the entry points. Safe to call when not loaded.
 * The caller must have destroyed every instance/device first. */
void sf_vulkan_unload(void);

/* 1 once sf_vulkan_load has succeeded, else 0. */
int  sf_vulkan_loaded(void);

/* Last loader error, or "" when none. Thread-local in practice: the loader is
 * initialised once, at plug-in start. */
const char *sf_vulkan_error(void);

/* ---------------------------------------------------------------------------
 * Entry points
 *
 * Defined here as extern function-pointer globals (VK_NO_PROTOTYPES), filled
 * in by sf_vulkan.c. Grouped in the order the framework reaches them.
 * ------------------------------------------------------------------------- */

/* instance */
extern PFN_vkCreateInstance                 vkCreateInstance;
extern PFN_vkDestroyInstance                vkDestroyInstance;
extern PFN_vkEnumeratePhysicalDevices       vkEnumeratePhysicalDevices;
extern PFN_vkGetPhysicalDeviceProperties    vkGetPhysicalDeviceProperties;
extern PFN_vkGetPhysicalDeviceQueueFamilyProperties vkGetPhysicalDeviceQueueFamilyProperties;
extern PFN_vkGetPhysicalDeviceMemoryProperties      vkGetPhysicalDeviceMemoryProperties;

/* device + queue */
extern PFN_vkCreateDevice    vkCreateDevice;
extern PFN_vkDestroyDevice   vkDestroyDevice;
extern PFN_vkGetDeviceQueue  vkGetDeviceQueue;
extern PFN_vkDeviceWaitIdle  vkDeviceWaitIdle;
extern PFN_vkQueueSubmit     vkQueueSubmit;

/* memory */
extern PFN_vkAllocateMemory              vkAllocateMemory;
extern PFN_vkFreeMemory                  vkFreeMemory;
extern PFN_vkMapMemory                   vkMapMemory;
extern PFN_vkUnmapMemory                 vkUnmapMemory;
extern PFN_vkFlushMappedMemoryRanges     vkFlushMappedMemoryRanges;
extern PFN_vkInvalidateMappedMemoryRanges vkInvalidateMappedMemoryRanges;

/* buffer */
extern PFN_vkCreateBuffer                                    vkCreateBuffer;
extern PFN_vkDestroyBuffer                                   vkDestroyBuffer;
extern PFN_vkGetBufferMemoryRequirements                     vkGetBufferMemoryRequirements;
extern PFN_vkBindBufferMemory                                vkBindBufferMemory;
extern PFN_vkCmdCopyBuffer                                   vkCmdCopyBuffer;

/* command buffer */
extern PFN_vkCreateCommandPool    vkCreateCommandPool;
extern PFN_vkDestroyCommandPool   vkDestroyCommandPool;
extern PFN_vkAllocateCommandBuffers vkAllocateCommandBuffers;
extern PFN_vkFreeCommandBuffers   vkFreeCommandBuffers;
extern PFN_vkBeginCommandBuffer   vkBeginCommandBuffer;
extern PFN_vkEndCommandBuffer     vkEndCommandBuffer;
extern PFN_vkResetCommandBuffer   vkResetCommandBuffer;
extern PFN_vkCmdBindPipeline      vkCmdBindPipeline;
extern PFN_vkCmdDispatch          vkCmdDispatch;
extern PFN_vkCmdPipelineBarrier   vkCmdPipelineBarrier;
extern PFN_vkCmdPushConstants     vkCmdPushConstants;

/* pipeline */
extern PFN_vkCreateShaderModule     vkCreateShaderModule;
extern PFN_vkDestroyShaderModule    vkDestroyShaderModule;
extern PFN_vkCreatePipelineLayout   vkCreatePipelineLayout;
extern PFN_vkDestroyPipelineLayout  vkDestroyPipelineLayout;
extern PFN_vkCreateComputePipelines vkCreateComputePipelines;
extern PFN_vkDestroyPipeline        vkDestroyPipeline;

/* descriptor set */
extern PFN_vkCreateDescriptorSetLayout   vkCreateDescriptorSetLayout;
extern PFN_vkDestroyDescriptorSetLayout  vkDestroyDescriptorSetLayout;
extern PFN_vkCreateDescriptorPool        vkCreateDescriptorPool;
extern PFN_vkDestroyDescriptorPool       vkDestroyDescriptorPool;
extern PFN_vkAllocateDescriptorSets      vkAllocateDescriptorSets;
extern PFN_vkUpdateDescriptorSets        vkUpdateDescriptorSets;
extern PFN_vkCmdBindDescriptorSets       vkCmdBindDescriptorSets;

/* synchronisation */
extern PFN_vkCreateFence  vkCreateFence;
extern PFN_vkDestroyFence vkDestroyFence;
extern PFN_vkResetFences  vkResetFences;
extern PFN_vkWaitForFences vkWaitForFences;
extern PFN_vkCreateSemaphore vkCreateSemaphore;
extern PFN_vkDestroySemaphore vkDestroySemaphore;

/* surface + swapchain + present (phase 3, the Vulkan GUI). These are the
 * VK_KHR_surface / VK_KHR_swapchain entry points the dialog needs; the
 * simulation path never touches them. Every loader exports the whole set on
 * every platform, so they resolve unconditionally. The one exception is the
 * surface-creation function, which is platform-specific (below). */
extern PFN_vkGetPhysicalDeviceSurfaceSupportKHR     vkGetPhysicalDeviceSurfaceSupportKHR;
extern PFN_vkGetPhysicalDeviceSurfaceCapabilitiesKHR vkGetPhysicalDeviceSurfaceCapabilitiesKHR;
extern PFN_vkGetPhysicalDeviceSurfaceFormatsKHR     vkGetPhysicalDeviceSurfaceFormatsKHR;
extern PFN_vkGetPhysicalDeviceSurfacePresentModesKHR vkGetPhysicalDeviceSurfacePresentModesKHR;
extern PFN_vkDestroySurfaceKHR                      vkDestroySurfaceKHR;
extern PFN_vkCreateSwapchainKHR                     vkCreateSwapchainKHR;
extern PFN_vkDestroySwapchainKHR                    vkDestroySwapchainKHR;
extern PFN_vkGetSwapchainImagesKHR                  vkGetSwapchainImagesKHR;
extern PFN_vkAcquireNextImageKHR                    vkAcquireNextImageKHR;
extern PFN_vkQueuePresentKHR                        vkQueuePresentKHR;
extern PFN_vkQueueWaitIdle                          vkQueueWaitIdle;
extern PFN_vkCreateRenderPass                       vkCreateRenderPass;
extern PFN_vkDestroyRenderPass                      vkDestroyRenderPass;
extern PFN_vkCreateImageView                        vkCreateImageView;
extern PFN_vkDestroyImageView                       vkDestroyImageView;
extern PFN_vkCreateFramebuffer                      vkCreateFramebuffer;
extern PFN_vkDestroyFramebuffer                     vkDestroyFramebuffer;
extern PFN_vkResetCommandPool                       vkResetCommandPool;

/* image (the preview texture: a staging buffer is copied into it) */
extern PFN_vkCreateImage                    vkCreateImage;
extern PFN_vkDestroyImage                   vkDestroyImage;
extern PFN_vkGetImageMemoryRequirements     vkGetImageMemoryRequirements;
extern PFN_vkBindImageMemory                vkBindImageMemory;
extern PFN_vkCmdCopyBufferToImage           vkCmdCopyBufferToImage;
extern PFN_vkCmdBeginRenderPass             vkCmdBeginRenderPass;
extern PFN_vkCmdEndRenderPass               vkCmdEndRenderPass;

/* function resolution (the two entry points the loader always exports; used to
 * reach instance/device functions and to feed ImGui_ImplVulkan_LoadFunctions) */
extern PFN_vkGetInstanceProcAddr vkGetInstanceProcAddr;
extern PFN_vkGetDeviceProcAddr   vkGetDeviceProcAddr;

/* NOTE: the platform surface-creation entry point (vkCreateWin32SurfaceKHR on
 * Windows, vkCreateXlibSurfaceKHR on Linux) is deliberately NOT listed here.
 * Its PFN typedef and Vk*SurfaceCreateInfoKHR struct live in the platform
 * header (vulkan_win32.h / vulkan_xlib.h), which drags <windows.h> /
 * <X11/Xlib.h> into every translation unit that includes this header. The
 * surface is created by the platform-specific GUI glue instead (hosts/ps8bf for
 * win32, the Linux GUI smoke test for xlib), which includes the platform header
 * itself and resolves the function through vkGetInstanceProcAddr. Everything
 * above is cross-platform and resolves on every loader. */

#ifdef __cplusplus
}
#endif
