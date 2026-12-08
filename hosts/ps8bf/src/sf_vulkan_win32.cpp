/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_win32.cpp — Win32 surface glue (phase 3). See sf_vulkan_win32.h.
 *
 * VK_USE_PLATFORM_WIN32_KHR must be defined before the Vulkan headers are seen
 * so vulkan.h pulls in vulkan_win32.h (the VkWin32SurfaceCreateInfoKHR struct
 * and the PFN_vkCreateWin32SurfaceKHR typedef). The shared loader does not
 * resolve the surface-creation entry point (sf_vulkan.h), so this TU resolves
 * it through the instance's vkGetInstanceProcAddr, exactly as the Linux GUI
 * smoke test does for vkCreateXlibSurfaceKHR. */
#define VK_USE_PLATFORM_WIN32_KHR 1

#include "sf_vulkan_win32.h"

VkResult sf_vulkan_win32_create_surface(VkInstance instance,
                                        void *platform_data,
                                        VkSurfaceKHR *out_surface)
{
  const sf_vulkan_win32_window *w = (const sf_vulkan_win32_window *)platform_data;

  if (!instance || !w || !w->hwnd || !out_surface)
    return VK_ERROR_INITIALIZATION_FAILED;

  PFN_vkCreateWin32SurfaceKHR pfn = (PFN_vkCreateWin32SurfaceKHR)
      vkGetInstanceProcAddr(instance, "vkCreateWin32SurfaceKHR");
  if (!pfn)
    return VK_ERROR_EXTENSION_NOT_PRESENT;

  VkWin32SurfaceCreateInfoKHR info = {};
  info.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
  info.hinstance = w->hinstance;
  info.hwnd = w->hwnd;

  return pfn(instance, &info, NULL, out_surface);
}
