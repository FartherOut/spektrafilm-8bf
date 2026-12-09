/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_gui.h — the Vulkan GUI framework (see docs/VULKAN_GPU_PLAN.md,
 * phase 3).
 *
 * The windowed counterpart of sf_vulkan_device.h: where the device framework
 * gives the simulation its compute queue, this gives the parameter dialog its
 * presentation path. It owns everything a swapchain-backed dialog needs, in the
 * order the retired D3D11 wrapper (hosts/ps8bf/src/sf_d3d11.cpp) reached them:
 *
 *   - an instance with the surface extensions, the platform surface (created by
 *     the caller's callback, see below), the best graphics+present physical
 *     device, the logical device with VK_KHR_swapchain, and its queue;
 *   - the swapchain, its image views, the render pass and the framebuffers;
 *   - a command buffer and the synchronisation (fence + acquire semaphore) for
 *     an acquire -> render-pass -> submit -> present loop.
 *
 * The API mirrors the retired sf_d3d11's create/resize/begin/present shape, but
 * Vulkan is explicit about the render pass, so the frame loop is split into
 * sf_vulkan_gui_begin_frame (acquire + begin the render pass) and
 * sf_vulkan_gui_end_frame (end + submit + present), with the command buffer
 * handed to the caller in between for the ImGui backend to record into.
 *
 * Platform surface creation is deliberately NOT done here. The platform
 * surface-creation entry point (vkCreateWin32SurfaceKHR / vkCreateXlibSurfaceKHR)
 * and its create-info struct live in the platform header, which would drag
 * <windows.h> / <X11/Xlib.h> into every translation unit; the shared loader
 * (sf_vulkan.h) therefore does not resolve it. The caller supplies a callback
 * that creates the surface on the instance this framework builds (resolving the
 * entry point through vkGetInstanceProcAddr), so this file stays host-agnostic
 * and the platform glue stays in hosts/ps8bf (Windows) and the Linux GUI smoke
 * test (X11).
 *
 * All functions return 1 on success / 0 on failure; on failure
 * sf_vulkan_gui_last_error() explains why. Handles are Vulkan's own.
 */
#pragma once

#include "sf_vulkan.h" /* pulls in <vulkan/vulkan.h> with VK_NO_PROTOTYPES */

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * platform surface creation
 * ------------------------------------------------------------------------- */

/* Creates the platform surface on `instance` and returns it in *out_surface.
 * `platform_data` is the caller's window handle (an HWND on Windows, a struct
 * holding a Display* + Window on Linux). The callback resolves the platform
 * surface-creation entry point itself, e.g.:
 *
 *   PFN_vkCreateWin32SurfaceKHR pfn = (PFN_vkCreateWin32SurfaceKHR)
 *       vkGetInstanceProcAddr(instance, "vkCreateWin32SurfaceKHR");
 *
 * and returns its VkResult. VK_ERROR_EXTENSION_NOT_PRESENT (or any failure)
 * makes sf_vulkan_gui_create fail. */
typedef VkResult (*sf_vulkan_gui_create_surface_fn)(VkInstance instance,
                                                    void *platform_data,
                                                    VkSurfaceKHR *out_surface);

/* ---------------------------------------------------------------------------
 * GUI context
 * ------------------------------------------------------------------------- */

typedef struct sf_vulkan_gui sf_vulkan_gui;

/* Build the whole presentation path. `surface_ext` is the platform surface
 * extension the instance must enable (VK_KHR_WIN32_SURFACE_EXTENSION_NAME on
 * Windows, VK_KHR_XLIB_SURFACE_EXTENSION_NAME on Linux); VK_KHR_surface is
 * enabled alongside it. `create_surface` / `platform_data` create the surface
 * (see above). `width`/`height` seed the swapchain extent, clamped to the
 * surface's capabilities. NULL on failure (see sf_vulkan_gui_last_error). */
sf_vulkan_gui *sf_vulkan_gui_create(const char *surface_ext,
                                    sf_vulkan_gui_create_surface_fn create_surface,
                                    void *platform_data,
                                    int width, int height);
void           sf_vulkan_gui_destroy(sf_vulkan_gui *g);

/* Recreate the swapchain, image views and framebuffers for a new extent (window
 * resize). The render pass and the device are unchanged. Returns 1 on success. */
int sf_vulkan_gui_resize(sf_vulkan_gui *g, int width, int height);

/* Last GUI-framework error, or "" when none. */
const char *sf_vulkan_gui_last_error(void);

/* ---------------------------------------------------------------------------
 * accessors (the ImGui Vulkan backend's init reads these)
 * ------------------------------------------------------------------------- */

VkInstance       sf_vulkan_gui_instance(sf_vulkan_gui *g);
VkPhysicalDevice sf_vulkan_gui_physical(sf_vulkan_gui *g);
VkDevice         sf_vulkan_gui_device(sf_vulkan_gui *g);
VkQueue          sf_vulkan_gui_queue(sf_vulkan_gui *g);
uint32_t         sf_vulkan_gui_queue_family(sf_vulkan_gui *g);
VkRenderPass     sf_vulkan_gui_render_pass(sf_vulkan_gui *g);
VkSurfaceKHR     sf_vulkan_gui_surface(sf_vulkan_gui *g);
uint32_t         sf_vulkan_gui_image_count(sf_vulkan_gui *g);
VkFormat         sf_vulkan_gui_surface_format(sf_vulkan_gui *g);
VkExtent2D       sf_vulkan_gui_extent(sf_vulkan_gui *g);
/* Human-readable physical-device name, for diagnostics. */
const char      *sf_vulkan_gui_device_name(sf_vulkan_gui *g);

/* ---------------------------------------------------------------------------
 * frame loop
 * ------------------------------------------------------------------------- */

/* Acquire the next swapchain image (waiting for the previous frame's fence),
 * reset and begin the command buffer, and begin the render pass clearing to
 * (r, g, b, a). Returns 1 on success. The caller records into
 * sf_vulkan_gui_command_buffer(g) — the ImGui backend's RenderDrawData goes
 * here — then calls sf_vulkan_gui_end_frame. */
int             sf_vulkan_gui_begin_frame(sf_vulkan_gui *g,
                                          float r, float g_, float b, float a);
/* The command buffer for the frame begun by sf_vulkan_gui_begin_frame. */
VkCommandBuffer sf_vulkan_gui_command_buffer(sf_vulkan_gui *g);
/* End the render pass and the command buffer, submit (waiting on the acquire
 * semaphore, signalling the in-flight fence) and present. Returns 1 on
 * success. */
int             sf_vulkan_gui_end_frame(sf_vulkan_gui *g);

#ifdef __cplusplus
}
#endif
