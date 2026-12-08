/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_imgui.h — ImGui Vulkan backend integration (docs/VULKAN_GPU_PLAN.md,
 * phase 3).
 *
 * The bridge between the host-agnostic GUI framework (spektra-core/gpu/
 * sf_vulkan_gui.h) and the vendored Dear ImGui Vulkan renderer backend
 * (third_party/imgui/backends/imgui_impl_vulkan). The backend is compiled with
 * VK_NO_PROTOTYPES, so it resolves its ~72 Vulkan entry points through a
 * caller-supplied loader callback instead of linked prototypes; this module
 * supplies that callback (via our dynamic loader's vkGetInstanceProcAddr) and
 * fills the backend's init struct from the GUI framework's accessors.
 *
 * Usage (the parameter dialog):
 *
 *   ImGui::CreateContext();            // ImGui core first
 *   ... style, font ...
 *   sf_vulkan_gui *g = sf_vulkan_gui_create(...);
 *   if (!sf_vulkan_imgui_init(g))      // LoadFunctions + ImGui_ImplVulkan_Init
 *       ... report sf_vulkan_imgui_last_error() ...
 *
 *   per frame:
 *     ImGui_ImplVulkan_NewFrame();     // renderer (no-op today)
 *     ImGui_ImplWin32_NewFrame();      // platform input (Windows)
 *     ImGui::NewFrame(); build UI; ImGui::Render();
 *     sf_vulkan_gui_begin_frame(g, ...);
 *     ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(),
 *                                     sf_vulkan_gui_command_buffer(g));
 *     sf_vulkan_gui_end_frame(g);
 *
 *   sf_vulkan_imgui_shutdown();
 *
 * The preview image is bound separately with ImGui_ImplVulkan_AddTexture (the
 * dialog owns the Vulkan image); this module does not manage textures.
 *
 * All functions return 1 on success / 0 on failure; on failure
 * sf_vulkan_imgui_last_error() explains why. */
#pragma once

#include "sf_vulkan_gui.h" /* pulls in <vulkan/vulkan.h> with VK_NO_PROTOTYPES */

#ifdef __cplusplus
extern "C" {
#endif

/* Load the ImGui Vulkan backend's function table through our dynamic loader and
 * initialise it against the GUI framework. Call after ImGui::CreateContext()
 * and before the first frame. Returns 1 on success; 0 on failure (see
 * sf_vulkan_imgui_last_error). */
int  sf_vulkan_imgui_init(sf_vulkan_gui *g);

/* Shut the backend down (ImGui_ImplVulkan_Shutdown). Safe to call when the
 * backend was never initialised. */
void sf_vulkan_imgui_shutdown(void);

/* Last error, or "" when none. Records the first Vulkan error the backend
 * reports through its CheckVkResultFn hook (if any), so a silent failure inside
 * the backend still surfaces here. */
const char *sf_vulkan_imgui_last_error(void);

#ifdef __cplusplus
}
#endif
