/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_imgui.cpp — ImGui Vulkan backend integration (phase 3).
 *
 * See sf_vulkan_imgui.h. The backend is compiled with VK_NO_PROTOTYPES, so it
 * resolves its Vulkan entry points through the loader callback supplied here;
 * everything else is filling ImGui_ImplVulkan_InitInfo from the GUI framework's
 * accessors and forwarding shutdown. */

#include "sf_vulkan_imgui.h"

#include "imgui.h"
#include "imgui_impl_vulkan.h"

#include <stdarg.h>
#include <stdio.h>

static char s_error[512];

static void sf_vi_set_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_error, sizeof(s_error), fmt, ap);
    va_end(ap);
}

/* The backend reports Vulkan errors through CheckVkResultFn (it does not abort
 * on its own). Record the first non-success one so a failure inside the backend
 * still surfaces in sf_vulkan_imgui_last_error() instead of passing silently. */
static void sf_vi_check_vk_result(VkResult err)
{
    if (err == VK_SUCCESS || s_error[0] != '\0')
        return;
    sf_vi_set_error("Vulkan call failed inside the ImGui backend (VkResult %d)",
                    (int)err);
}

/* Loader callback for ImGui_ImplVulkan_LoadFunctions. Resolves each entry point
 * through our dynamic loader: vkGetInstanceProcAddr first (the universal entry
 * point; on any conformant loader it returns instance functions and, for device
 * functions, a pointer valid against a device of this instance), then
 * vkGetDeviceProcAddr as a fallback for a loader that only exposes a device
 * function per-device. */
struct sf_vi_loader_ctx {
    VkInstance instance;
    VkDevice   device;
};

static PFN_vkVoidFunction sf_vi_loader(const char *name, void *user_data)
{
    sf_vi_loader_ctx *ctx = (sf_vi_loader_ctx *)user_data;
    PFN_vkVoidFunction p = vkGetInstanceProcAddr(ctx->instance, name);
    if (p == VK_NULL_HANDLE && ctx->device != VK_NULL_HANDLE)
        p = (PFN_vkVoidFunction)vkGetDeviceProcAddr(ctx->device, name);
    return p;
}

int sf_vulkan_imgui_init(sf_vulkan_gui *g)
{
    if (!g) {
        sf_vi_set_error("null GUI framework");
        return 0;
    }

    s_error[0] = '\0';

    sf_vi_loader_ctx ctx;
    ctx.instance = sf_vulkan_gui_instance(g);
    ctx.device   = sf_vulkan_gui_device(g);

    if (!ImGui_ImplVulkan_LoadFunctions(VK_API_VERSION_1_1, sf_vi_loader, &ctx)) {
        sf_vi_set_error("ImGui_ImplVulkan_LoadFunctions failed: a Vulkan entry "
                        "point the ImGui backend needs did not resolve");
        return 0;
    }

    ImGui_ImplVulkan_InitInfo info = {};
    info.ApiVersion         = VK_API_VERSION_1_1; /* matches the instance */
    info.Instance           = sf_vulkan_gui_instance(g);
    info.PhysicalDevice     = sf_vulkan_gui_physical(g);
    info.Device             = sf_vulkan_gui_device(g);
    info.QueueFamily        = sf_vulkan_gui_queue_family(g);
    info.Queue              = sf_vulkan_gui_queue(g);
    info.DescriptorPoolSize = 64; /* font atlas + preview textures; >= 8 min */
    info.MinImageCount      = 2;
    info.ImageCount         = sf_vulkan_gui_image_count(g);
    /* Render through the GUI framework's render pass (not dynamic rendering). */
    info.PipelineInfoMain.RenderPass  = sf_vulkan_gui_render_pass(g);
    info.PipelineInfoMain.Subpass     = 0;
    info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    info.UseDynamicRendering = false;
    info.CheckVkResultFn     = sf_vi_check_vk_result;

    if (!ImGui_ImplVulkan_Init(&info)) {
        if (s_error[0] == '\0')
            sf_vi_set_error("ImGui_ImplVulkan_Init failed");
        return 0;
    }
    return 1;
}

void sf_vulkan_imgui_shutdown(void)
{
    ImGui_ImplVulkan_Shutdown();
}

const char *sf_vulkan_imgui_last_error(void)
{
    return s_error;
}
