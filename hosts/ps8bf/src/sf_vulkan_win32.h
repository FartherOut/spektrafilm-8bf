/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_win32.h — Win32 surface glue for the Vulkan GUI framework
 * (docs/VULKAN_GPU_PLAN.md, phase 3).
 *
 * The GUI framework (spektra-core/gpu/sf_vulkan_gui.h) is host-agnostic: it
 * builds the instance, swapchain and present loop, but leaves the platform
 * surface to a caller-supplied callback, because the surface-creation entry
 * point (vkCreateWin32SurfaceKHR) and its create-info struct live in the
 * platform header, which would drag <windows.h> into every translation unit.
 * This is that callback for Windows.
 *
 * It resolves vkCreateWin32SurfaceKHR through the instance's
 * vkGetInstanceProcAddr (the shared loader does not list it, see sf_vulkan.h)
 * and creates the surface on the window this glue is pointed at. */
#pragma once

#include <windows.h>

#include "sf_vulkan_gui.h" /* pulls in <vulkan/vulkan.h> with VK_NO_PROTOTYPES */

#ifdef __cplusplus
extern "C" {
#endif

/* The platform data for sf_vulkan_gui_create: the window and its instance. */
typedef struct sf_vulkan_win32_window
{
  HWND hwnd;
  HINSTANCE hinstance;
} sf_vulkan_win32_window;

/* The sf_vulkan_gui_create_surface_fn callback for a Win32 window. Resolves
 * vkCreateWin32SurfaceKHR through the instance and creates the surface on
 * platform_data (a sf_vulkan_win32_window). Returns the VkResult of the
 * create call, or VK_ERROR_EXTENSION_NOT_PRESENT when the entry point does not
 * resolve. */
VkResult sf_vulkan_win32_create_surface(VkInstance instance,
                                        void *platform_data,
                                        VkSurfaceKHR *out_surface);

#ifdef __cplusplus
}
#endif
