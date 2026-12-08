/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_gui.c — the Vulkan GUI framework (see sf_vulkan_gui.h).
 *
 * The windowed counterpart of sf_vulkan_device.c. Where that file models the
 * OFX renderer's compute setup, this models a swapchain-backed dialog: an
 * instance with the surface extensions, a graphics+present queue, the swapchain
 * and its render pass / framebuffers, and an acquire -> render-pass -> submit
 * -> present loop with the usual fence + acquire-semaphore synchronisation.
 *
 * The platform surface is created by the caller's callback (the platform
 * surface-creation entry point is not in the shared loader; see sf_vulkan.h),
 * so this file includes no platform header and stays host-agnostic.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>

#include "sf_vulkan_gui.h"

/* ---------------------------------------------------------------------------
 * error reporting
 * ------------------------------------------------------------------------- */

static char s_error[512];

static void sf_vg_set_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_error, sizeof(s_error), fmt, ap);
    va_end(ap);
}

const char *sf_vulkan_gui_last_error(void)
{
    return s_error;
}

static const char *sf_vg_result_name(VkResult result)
{
    switch (result) {
    case VK_SUCCESS:                     return "VK_SUCCESS";
    case VK_NOT_READY:                   return "VK_NOT_READY";
    case VK_TIMEOUT:                     return "VK_TIMEOUT";
    case VK_EVENT_SET:                   return "VK_EVENT_SET";
    case VK_EVENT_RESET:                 return "VK_EVENT_RESET";
    case VK_INCOMPLETE:                  return "VK_INCOMPLETE";
    case VK_SUBOPTIMAL_KHR:              return "VK_SUBOPTIMAL_KHR";
    case VK_ERROR_OUT_OF_HOST_MEMORY:    return "VK_ERROR_OUT_OF_HOST_MEMORY";
    case VK_ERROR_OUT_OF_DEVICE_MEMORY:  return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
    case VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
    case VK_ERROR_DEVICE_LOST:           return "VK_ERROR_DEVICE_LOST";
    case VK_ERROR_MEMORY_MAP_FAILED:     return "VK_ERROR_MEMORY_MAP_FAILED";
    case VK_ERROR_LAYER_NOT_PRESENT:     return "VK_ERROR_LAYER_NOT_PRESENT";
    case VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
    case VK_ERROR_FEATURE_NOT_PRESENT:   return "VK_ERROR_FEATURE_NOT_PRESENT";
    case VK_ERROR_INCOMPATIBLE_DRIVER:   return "VK_ERROR_INCOMPATIBLE_DRIVER";
    case VK_ERROR_TOO_MANY_OBJECTS:      return "VK_ERROR_TOO_MANY_OBJECTS";
    case VK_ERROR_FORMAT_NOT_SUPPORTED:  return "VK_ERROR_FORMAT_NOT_SUPPORTED";
    case VK_ERROR_FRAGMENTED_POOL:       return "VK_ERROR_FRAGMENTED_POOL";
    case VK_ERROR_SURFACE_LOST_KHR:      return "VK_ERROR_SURFACE_LOST_KHR";
    case VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
    case VK_ERROR_OUT_OF_DATE_KHR:       return "VK_ERROR_OUT_OF_DATE_KHR";
    case VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT:
        return "VK_ERROR_FULL_SCREEN_EXCLUSIVE_MODE_LOST_EXT";
    default:                             return "VK_ERROR_UNKNOWN";
    }
}

/* ---------------------------------------------------------------------------
 * selection helpers
 * ------------------------------------------------------------------------- */

#define SF_VG_MAX_DEVICES        16
#define SF_VG_MAX_QUEUE_FAMILIES 16
#define SF_VG_MAX_FORMATS        16

static uint32_t sf_vg_clamp(uint32_t value, uint32_t low, uint32_t high)
{
    if (value < low)
        return low;
    if (value > high)
        return high;
    return value;
}

/* The swapchain extent for a requested window size. A surface with a fixed
 * extent (currentExtent neither 0 nor UINT32_MAX) dictates it; otherwise the
 * request is clamped to the surface's min/max image extent. */
static VkExtent2D sf_vg_choose_extent(const VkSurfaceCapabilitiesKHR *caps,
                                      int width, int height)
{
    VkExtent2D e;
    uint32_t cw = caps->currentExtent.width;
    uint32_t ch = caps->currentExtent.height;

    if (cw != 0 && ch != 0 && cw != UINT32_MAX && ch != UINT32_MAX) {
        e = caps->currentExtent;
        return e;
    }

    e.width  = sf_vg_clamp((uint32_t)(width  > 0 ? width  : 1),
                           caps->minImageExtent.width,
                           caps->maxImageExtent.width);
    e.height = sf_vg_clamp((uint32_t)(height > 0 ? height : 1),
                           caps->minImageExtent.height,
                           caps->maxImageExtent.height);
    return e;
}

/* Pick the swapchain colour format. Prefer a UNORM BGRA8/RGBA8 format: the
 * ImGui Vulkan backend writes display-space values with no sRGB conversion
 * (its font atlas is UNORM and its fragment shader does not convert), so an
 * sRGB swapchain would double-encode the UI and make it too bright. UNORM
 * also matches the D3D11 dialog's DXGI_FORMAT_R8G8B8A8_UNORM reference path.
 * Only if no UNORM format is offered do we fall back to sRGB, then to
 * whatever the surface offers first that is not VK_FORMAT_UNDEFINED. */
static VkFormat sf_vg_choose_format(VkPhysicalDevice physical, VkSurfaceKHR surface)
{
    uint32_t count = SF_VG_MAX_FORMATS;
    VkSurfaceFormatKHR formats[SF_VG_MAX_FORMATS];
    VkFormat fallback = VK_FORMAT_UNDEFINED;

    vkGetPhysicalDeviceSurfaceFormatsKHR(physical, surface, &count, formats);
    if (count == 0)
        return VK_FORMAT_UNDEFINED;
    if (count > SF_VG_MAX_FORMATS)
        count = SF_VG_MAX_FORMATS;

    for (uint32_t i = 0; i < count; ++i) {
        if (formats[i].format == VK_FORMAT_B8G8R8A8_UNORM)
            return formats[i].format;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (formats[i].format == VK_FORMAT_R8G8B8A8_UNORM)
            return formats[i].format;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (formats[i].format == VK_FORMAT_B8G8R8A8_SRGB)
            return formats[i].format;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (formats[i].format == VK_FORMAT_R8G8B8A8_SRGB)
            return formats[i].format;
    }
    for (uint32_t i = 0; i < count; ++i) {
        if (formats[i].format != VK_FORMAT_UNDEFINED) {
            fallback = formats[i].format;
            break;
        }
    }
    return fallback;
}

/* Pick a queue family that supports both graphics and presentation to the
 * surface. Returns 1 on success (sets *out_family), 0 on failure. */
static int sf_vg_choose_queue_family(VkPhysicalDevice physical, VkSurfaceKHR surface,
                                     uint32_t *out_family)
{
    uint32_t count = SF_VG_MAX_QUEUE_FAMILIES;
    VkQueueFamilyProperties families[SF_VG_MAX_QUEUE_FAMILIES];
    vkGetPhysicalDeviceQueueFamilyProperties(physical, &count, families);
    if (count == 0 || count > SF_VG_MAX_QUEUE_FAMILIES)
        return 0;

    for (uint32_t i = 0; i < count; ++i) {
        if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) == 0)
            continue;
        VkBool32 present = VK_FALSE;
        vkGetPhysicalDeviceSurfaceSupportKHR(physical, i, surface, &present);
        if (present) {
            *out_family = i;
            return 1;
        }
    }
    return 0;
}

/* ---------------------------------------------------------------------------
 * GUI context
 * ------------------------------------------------------------------------- */

struct sf_vulkan_gui {
    VkInstance              instance;
    VkSurfaceKHR            surface;
    VkPhysicalDevice        physical;
    VkPhysicalDeviceProperties physical_props;
    VkDevice                device;
    VkQueue                 queue;
    uint32_t                queue_family;
    VkCommandPool           command_pool;

    VkSwapchainKHR          swapchain;
    VkFormat                surface_format;
    VkExtent2D              extent;
    uint32_t                image_count;
    VkImageView            *image_views;   /* image_count entries */
    VkFramebuffer          *framebuffers;  /* image_count entries */

    VkRenderPass            render_pass;
    VkCommandBuffer         command_buffer;
    VkFence                 in_flight_fence;
    VkSemaphore             acquire_semaphore;
    uint32_t                current_image;

    int                     width;
    int                     height;
    char                    name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
};

static void sf_vg_destroy_framebuffers(sf_vulkan_gui *g)
{
    if (g->framebuffers) {
        for (uint32_t i = 0; i < g->image_count; ++i) {
            if (g->framebuffers[i] != VK_NULL_HANDLE)
                vkDestroyFramebuffer(g->device, g->framebuffers[i], NULL);
        }
        free(g->framebuffers);
        g->framebuffers = NULL;
    }
}

static void sf_vg_destroy_image_views(sf_vulkan_gui *g)
{
    if (g->image_views) {
        for (uint32_t i = 0; i < g->image_count; ++i) {
            if (g->image_views[i] != VK_NULL_HANDLE)
                vkDestroyImageView(g->device, g->image_views[i], NULL);
        }
        free(g->image_views);
        g->image_views = NULL;
    }
}

/* Create the swapchain, its image views and the framebuffers for `extent`. The
 * render pass is created separately (it does not depend on the swapchain).
 *
 * The replacement resources are built entirely into the out parameters; the
 * context's existing swapchain / image views / framebuffers are left untouched,
 * so a failure here can never leave the context without a swapchain (the bug
 * behind the freeze-on-maximise: the old code tore the swapchain down first and
 * then failed to build the replacement, leaving a NULL swapchain for the next
 * acquire). `old_swapchain` is handed to the driver as a recreation hint
 * (VK_NULL_HANDLE for the first swapchain). Returns 1 on success; on failure any
 * partially created resources are destroyed and 0 is returned. */
static int sf_vg_create_swapchain(sf_vulkan_gui *g, VkExtent2D extent,
                                  VkSwapchainKHR old_swapchain,
                                  VkSwapchainKHR *out_swapchain,
                                  VkImageView **out_image_views,
                                  VkFramebuffer **out_framebuffers,
                                  uint32_t *out_image_count)
{
    s_error[0] = '\0';

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    VkImageView *image_views = NULL;
    VkFramebuffer *framebuffers = NULL;
    uint32_t image_count = 0;

    VkSurfaceCapabilitiesKHR caps = {0};
    VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g->physical, g->surface, &caps);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed with %s",
                        sf_vg_result_name(r));
        return 0;
    }

    /* Image count: at least 2 (the ImGui backend requires it), clamped to the
     * surface's maximum when it reports one. */
    uint32_t want = caps.minImageCount;
    if (want < 2)
        want = 2;
    if (caps.maxImageCount != 0 && want > caps.maxImageCount)
        want = caps.maxImageCount;

    VkSwapchainCreateInfoKHR swap_info = {0};
    swap_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swap_info.surface = g->surface;
    swap_info.minImageCount = want;
    swap_info.imageFormat = g->surface_format;
    swap_info.imageColorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;
    swap_info.imageExtent = extent;
    swap_info.imageArrayLayers = 1;
    swap_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
    swap_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swap_info.queueFamilyIndexCount = 0;
    swap_info.pQueueFamilyIndices = NULL;
    swap_info.preTransform = caps.currentTransform;
    swap_info.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swap_info.presentMode = VK_PRESENT_MODE_FIFO_KHR;
    swap_info.clipped = VK_TRUE;
    swap_info.oldSwapchain = old_swapchain;

    r = vkCreateSwapchainKHR(g->device, &swap_info, NULL, &swapchain);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateSwapchainKHR failed with %s", sf_vg_result_name(r));
        return 0;
    }

    r = vkGetSwapchainImagesKHR(g->device, swapchain, &image_count, NULL);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkGetSwapchainImagesKHR failed with %s", sf_vg_result_name(r));
        vkDestroySwapchainKHR(g->device, swapchain, NULL);
        return 0;
    }

    VkImage images[16];
    if (image_count > 16) {
        sf_vg_set_error("the swapchain reported %u images; this framework supports up to 16",
                        image_count);
        vkDestroySwapchainKHR(g->device, swapchain, NULL);
        return 0;
    }
    r = vkGetSwapchainImagesKHR(g->device, swapchain, &image_count, images);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkGetSwapchainImagesKHR failed with %s", sf_vg_result_name(r));
        vkDestroySwapchainKHR(g->device, swapchain, NULL);
        return 0;
    }

    image_views = (VkImageView *)calloc(image_count, sizeof(VkImageView));
    framebuffers = (VkFramebuffer *)calloc(image_count, sizeof(VkFramebuffer));
    if (!image_views || !framebuffers) {
        sf_vg_set_error("out of host memory");
        goto fail;
    }

    for (uint32_t i = 0; i < image_count; ++i) {
        VkImageViewCreateInfo view_info = {0};
        view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        view_info.image = images[i];
        view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view_info.format = g->surface_format;
        view_info.components = (VkComponentMapping){
            VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY,
            VK_COMPONENT_SWIZZLE_IDENTITY, VK_COMPONENT_SWIZZLE_IDENTITY};
        view_info.subresourceRange = (VkImageSubresourceRange){
            VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        r = vkCreateImageView(g->device, &view_info, NULL, &image_views[i]);
        if (r != VK_SUCCESS) {
            sf_vg_set_error("vkCreateImageView failed with %s", sf_vg_result_name(r));
            goto fail;
        }

        VkFramebufferCreateInfo fb_info = {0};
        fb_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fb_info.renderPass = g->render_pass;
        fb_info.attachmentCount = 1;
        fb_info.pAttachments = &image_views[i];
        fb_info.width = extent.width;
        fb_info.height = extent.height;
        fb_info.layers = 1;

        r = vkCreateFramebuffer(g->device, &fb_info, NULL, &framebuffers[i]);
        if (r != VK_SUCCESS) {
            sf_vg_set_error("vkCreateFramebuffer failed with %s", sf_vg_result_name(r));
            goto fail;
        }
    }

    *out_swapchain = swapchain;
    *out_image_views = image_views;
    *out_framebuffers = framebuffers;
    *out_image_count = image_count;
    return 1;

fail:
    /* Tear down whatever was built so far; calloc zeroed the arrays, so the
     * not-yet-created entries are VK_NULL_HANDLE and are skipped. */
    if (framebuffers) {
        for (uint32_t i = 0; i < image_count; ++i)
            if (framebuffers[i] != VK_NULL_HANDLE)
                vkDestroyFramebuffer(g->device, framebuffers[i], NULL);
        free(framebuffers);
    }
    if (image_views) {
        for (uint32_t i = 0; i < image_count; ++i)
            if (image_views[i] != VK_NULL_HANDLE)
                vkDestroyImageView(g->device, image_views[i], NULL);
        free(image_views);
    }
    vkDestroySwapchainKHR(g->device, swapchain, NULL);
    return 0;
}

/* Create the render pass: one colour attachment, the swapchain format, no
 * depth/stencil. Returns 1 on success. */
static int sf_vg_create_render_pass(sf_vulkan_gui *g)
{
    VkAttachmentDescription colour = {0};
    colour.format = g->surface_format;
    colour.samples = VK_SAMPLE_COUNT_1_BIT;
    colour.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    colour.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    colour.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    colour.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    colour.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    colour.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

    VkAttachmentReference colour_ref = {0};
    colour_ref.attachment = 0;
    colour_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass = {0};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &colour_ref;

    VkSubpassDependency dependency = {0};
    dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
    dependency.dstSubpass = 0;
    dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.srcAccessMask = 0;
    dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    VkRenderPassCreateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    info.attachmentCount = 1;
    info.pAttachments = &colour;
    info.subpassCount = 1;
    info.pSubpasses = &subpass;
    info.dependencyCount = 1;
    info.pDependencies = &dependency;

    VkResult r = vkCreateRenderPass(g->device, &info, NULL, &g->render_pass);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateRenderPass failed with %s", sf_vg_result_name(r));
        return 0;
    }
    return 1;
}

/* Create the command pool (graphics+present family) and one command buffer.
 * Returns 1 on success. */
static int sf_vg_create_command_pool(sf_vulkan_gui *g)
{
    VkCommandPoolCreateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    info.queueFamilyIndex = g->queue_family;
    info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkResult r = vkCreateCommandPool(g->device, &info, NULL, &g->command_pool);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateCommandPool failed with %s", sf_vg_result_name(r));
        return 0;
    }

    VkCommandBufferAllocateInfo alloc = {0};
    alloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    alloc.commandPool = g->command_pool;
    alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    alloc.commandBufferCount = 1;

    r = vkAllocateCommandBuffers(g->device, &alloc, &g->command_buffer);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkAllocateCommandBuffers failed with %s", sf_vg_result_name(r));
        return 0;
    }
    return 1;
}

sf_vulkan_gui *sf_vulkan_gui_create(const char *surface_ext,
                                    sf_vulkan_gui_create_surface_fn create_surface,
                                    void *platform_data,
                                    int width, int height)
{
    s_error[0] = '\0';

    if (!surface_ext || !surface_ext[0] || !create_surface) {
        sf_vg_set_error("sf_vulkan_gui_create needs a surface extension and a surface-creation callback");
        return NULL;
    }

    sf_vulkan_gui *g = (sf_vulkan_gui *)calloc(1, sizeof(sf_vulkan_gui));
    if (!g) {
        sf_vg_set_error("out of host memory");
        return NULL;
    }

    /* --- loader + instance ------------------------------------------------ */
    if (!sf_vulkan_load()) {
        sf_vg_set_error("the Vulkan loader could not be opened: %s", sf_vulkan_error());
        free(g);
        return NULL;
    }

    const char *instance_exts[2];
    instance_exts[0] = VK_KHR_SURFACE_EXTENSION_NAME;
    instance_exts[1] = surface_ext;

    VkApplicationInfo app = {0};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "spektrafilm";
    app.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    info.pApplicationInfo = &app;
    info.enabledExtensionCount = 2;
    info.ppEnabledExtensionNames = instance_exts;

    VkResult r = vkCreateInstance(&info, NULL, &g->instance);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateInstance failed with %s", sf_vg_result_name(r));
        free(g);
        return NULL;
    }

    /* --- platform surface ------------------------------------------------- */
    r = create_surface(g->instance, platform_data, &g->surface);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("the platform surface could not be created (%s)", sf_vg_result_name(r));
        vkDestroyInstance(g->instance, NULL);
        free(g);
        return NULL;
    }

    /* --- physical device + queue family ----------------------------------- */
    uint32_t device_count = SF_VG_MAX_DEVICES;
    VkPhysicalDevice devices[SF_VG_MAX_DEVICES];
    r = vkEnumeratePhysicalDevices(g->instance, &device_count, devices);
    if (r != VK_SUCCESS || device_count == 0) {
        sf_vg_set_error("no Vulkan physical device is available");
        vkDestroySurfaceKHR(g->instance, g->surface, NULL);
        vkDestroyInstance(g->instance, NULL);
        free(g);
        return NULL;
    }
    if (device_count > SF_VG_MAX_DEVICES)
        device_count = SF_VG_MAX_DEVICES;

    /* Prefer a discrete GPU that can present to the surface; fall back to the
     * first device that can. */
    g->physical = VK_NULL_HANDLE;
    VkPhysicalDevice fallback = VK_NULL_HANDLE;
    for (uint32_t i = 0; i < device_count; ++i) {
        uint32_t family = 0;
        if (!sf_vg_choose_queue_family(devices[i], g->surface, &family))
            continue;
        if (fallback == VK_NULL_HANDLE)
            fallback = devices[i];
        VkPhysicalDeviceProperties props = {0};
        vkGetPhysicalDeviceProperties(devices[i], &props);
        if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            g->physical = devices[i];
            break;
        }
    }
    if (g->physical == VK_NULL_HANDLE)
        g->physical = fallback;
    if (g->physical == VK_NULL_HANDLE) {
        sf_vg_set_error("no physical device supports graphics and presentation to the surface");
        vkDestroySurfaceKHR(g->instance, g->surface, NULL);
        vkDestroyInstance(g->instance, NULL);
        free(g);
        return NULL;
    }

    vkGetPhysicalDeviceProperties(g->physical, &g->physical_props);
    strncpy(g->name, g->physical_props.deviceName, sizeof(g->name) - 1);
    g->name[sizeof(g->name) - 1] = '\0';
    if (!sf_vg_choose_queue_family(g->physical, g->surface, &g->queue_family)) {
        sf_vg_set_error("the chosen device has no graphics+present queue family");
        vkDestroySurfaceKHR(g->instance, g->surface, NULL);
        vkDestroyInstance(g->instance, NULL);
        free(g);
        return NULL;
    }

    /* --- logical device with the swapchain extension ---------------------- */
    const char *device_exts[1];
    device_exts[0] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;

    float queue_priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info = {0};
    queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueFamilyIndex = g->queue_family;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &queue_priority;

    VkDeviceCreateInfo dev_info = {0};
    dev_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    dev_info.queueCreateInfoCount = 1;
    dev_info.pQueueCreateInfos = &queue_info;
    dev_info.enabledExtensionCount = 1;
    dev_info.ppEnabledExtensionNames = device_exts;

    r = vkCreateDevice(g->physical, &dev_info, NULL, &g->device);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateDevice failed with %s", sf_vg_result_name(r));
        vkDestroySurfaceKHR(g->instance, g->surface, NULL);
        vkDestroyInstance(g->instance, NULL);
        free(g);
        return NULL;
    }

    vkGetDeviceQueue(g->device, g->queue_family, 0, &g->queue);

    /* --- surface format, render pass, swapchain, command pool ------------- */
    g->surface_format = sf_vg_choose_format(g->physical, g->surface);
    if (g->surface_format == VK_FORMAT_UNDEFINED) {
        sf_vg_set_error("the surface offers no usable format");
        sf_vulkan_gui_destroy(g);
        return NULL;
    }

    if (!sf_vg_create_render_pass(g)) {
        sf_vulkan_gui_destroy(g);
        return NULL;
    }

    VkSurfaceCapabilitiesKHR caps = {0};
    r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g->physical, g->surface, &caps);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed with %s",
                        sf_vg_result_name(r));
        sf_vulkan_gui_destroy(g);
        return NULL;
    }

    VkExtent2D extent = sf_vg_choose_extent(&caps, width, height);
    if (!sf_vg_create_swapchain(g, extent, VK_NULL_HANDLE,
                                &g->swapchain, &g->image_views,
                                &g->framebuffers, &g->image_count)) {
        sf_vulkan_gui_destroy(g);
        return NULL;
    }
    g->extent = extent;

    if (!sf_vg_create_command_pool(g)) {
        sf_vulkan_gui_destroy(g);
        return NULL;
    }

    /* --- synchronisation -------------------------------------------------- */
    VkFenceCreateInfo fence_info = {0};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    r = vkCreateFence(g->device, &fence_info, NULL, &g->in_flight_fence);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateFence failed with %s", sf_vg_result_name(r));
        sf_vulkan_gui_destroy(g);
        return NULL;
    }

    VkSemaphoreCreateInfo sem_info = {0};
    sem_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    r = vkCreateSemaphore(g->device, &sem_info, NULL, &g->acquire_semaphore);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkCreateSemaphore failed with %s", sf_vg_result_name(r));
        sf_vulkan_gui_destroy(g);
        return NULL;
    }

    g->width = width;
    g->height = height;
    return g;
}

void sf_vulkan_gui_destroy(sf_vulkan_gui *g)
{
    if (!g)
        return;

    if (g->device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(g->device);

        sf_vg_destroy_framebuffers(g);
        sf_vg_destroy_image_views(g);

        if (g->swapchain != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(g->device, g->swapchain, NULL);
            g->swapchain = VK_NULL_HANDLE;
        }
        if (g->render_pass != VK_NULL_HANDLE) {
            vkDestroyRenderPass(g->device, g->render_pass, NULL);
            g->render_pass = VK_NULL_HANDLE;
        }
        if (g->command_pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(g->device, g->command_pool, NULL);
            g->command_pool = VK_NULL_HANDLE;
        }
        if (g->in_flight_fence != VK_NULL_HANDLE) {
            vkDestroyFence(g->device, g->in_flight_fence, NULL);
            g->in_flight_fence = VK_NULL_HANDLE;
        }
        if (g->acquire_semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(g->device, g->acquire_semaphore, NULL);
            g->acquire_semaphore = VK_NULL_HANDLE;
        }
        vkDestroyDevice(g->device, NULL);
        g->device = VK_NULL_HANDLE;
    }

    if (g->surface != VK_NULL_HANDLE) {
        vkDestroySurfaceKHR(g->instance, g->surface, NULL);
        g->surface = VK_NULL_HANDLE;
    }
    if (g->instance != VK_NULL_HANDLE) {
        vkDestroyInstance(g->instance, NULL);
        g->instance = VK_NULL_HANDLE;
    }

    free(g);
}

int sf_vulkan_gui_resize(sf_vulkan_gui *g, int width, int height)
{
    if (!g)
        return 0;
    s_error[0] = '\0';

    VkSurfaceCapabilitiesKHR caps = {0};
    VkResult r = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g->physical, g->surface, &caps);
    if (r != VK_SUCCESS) {
        sf_vg_set_error("vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed with %s",
                        sf_vg_result_name(r));
        return 0;
    }

    VkExtent2D extent = sf_vg_choose_extent(&caps, width, height);
    if (extent.width == g->extent.width && extent.height == g->extent.height)
        return 1; /* nothing to do */

    /* Build the replacement swapchain first, with the current one as the
     * recreation hint. If this fails, the old swapchain, image views and
     * framebuffers are all still intact, so the next frame keeps presenting
     * instead of acquiring from a NULL swapchain (the freeze-on-maximise). */
    VkSwapchainKHR new_swapchain = VK_NULL_HANDLE;
    VkImageView *new_image_views = NULL;
    VkFramebuffer *new_framebuffers = NULL;
    uint32_t new_image_count = 0;
    if (!sf_vg_create_swapchain(g, extent, g->swapchain,
                                &new_swapchain, &new_image_views,
                                &new_framebuffers, &new_image_count))
        return 0;

    /* The replacement is ready: retire the old resources, then commit. */
    vkDeviceWaitIdle(g->device);
    sf_vg_destroy_framebuffers(g);
    sf_vg_destroy_image_views(g);
    if (g->swapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(g->device, g->swapchain, NULL);
        g->swapchain = VK_NULL_HANDLE;
    }

    g->swapchain = new_swapchain;
    g->image_views = new_image_views;
    g->framebuffers = new_framebuffers;
    g->image_count = new_image_count;
    g->extent = extent;
    g->width = width;
    g->height = height;
    return 1;
}

/* ---------------------------------------------------------------------------
 * accessors
 * ------------------------------------------------------------------------- */

VkInstance       sf_vulkan_gui_instance(sf_vulkan_gui *g)      { return g ? g->instance : VK_NULL_HANDLE; }
VkPhysicalDevice sf_vulkan_gui_physical(sf_vulkan_gui *g)      { return g ? g->physical : VK_NULL_HANDLE; }
VkDevice         sf_vulkan_gui_device(sf_vulkan_gui *g)        { return g ? g->device : VK_NULL_HANDLE; }
VkQueue          sf_vulkan_gui_queue(sf_vulkan_gui *g)         { return g ? g->queue : VK_NULL_HANDLE; }
uint32_t         sf_vulkan_gui_queue_family(sf_vulkan_gui *g)  { return g ? g->queue_family : 0; }
VkRenderPass     sf_vulkan_gui_render_pass(sf_vulkan_gui *g)   { return g ? g->render_pass : VK_NULL_HANDLE; }
VkSurfaceKHR     sf_vulkan_gui_surface(sf_vulkan_gui *g)       { return g ? g->surface : VK_NULL_HANDLE; }
uint32_t         sf_vulkan_gui_image_count(sf_vulkan_gui *g)   { return g ? g->image_count : 0; }
VkFormat         sf_vulkan_gui_surface_format(sf_vulkan_gui *g){ return g ? g->surface_format : VK_FORMAT_UNDEFINED; }
VkExtent2D       sf_vulkan_gui_extent(sf_vulkan_gui *g)
{
    VkExtent2D e = {0, 0};
    if (g)
        e = g->extent;
    return e;
}
const char      *sf_vulkan_gui_device_name(sf_vulkan_gui *g)   { return g ? g->name : ""; }

/* ---------------------------------------------------------------------------
 * frame loop
 * ------------------------------------------------------------------------- */

int sf_vulkan_gui_begin_frame(sf_vulkan_gui *g, float r, float g_, float b, float a)
{
    if (!g)
        return 0;
    s_error[0] = '\0';

    /* Wait for the previous frame to finish before reusing its resources. */
    VkResult vr = vkWaitForFences(g->device, 1, &g->in_flight_fence, VK_TRUE, UINT64_MAX);
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkWaitForFences failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    uint32_t image_index = 0;
    vr = vkAcquireNextImageKHR(g->device, g->swapchain, UINT64_MAX,
                               g->acquire_semaphore, VK_NULL_HANDLE, &image_index);
    if (vr == VK_ERROR_OUT_OF_DATE_KHR) {
        /* The window changed size under us; the caller should resize and retry. */
        sf_vg_set_error("the swapchain is out of date; call sf_vulkan_gui_resize");
        return 0;
    }
    if (vr != VK_SUCCESS && vr != VK_SUBOPTIMAL_KHR) {
        sf_vg_set_error("vkAcquireNextImageKHR failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    vr = vkResetCommandBuffer(g->command_buffer, 0);
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkResetCommandBuffer failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    VkCommandBufferBeginInfo begin = {0};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vr = vkBeginCommandBuffer(g->command_buffer, &begin);
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkBeginCommandBuffer failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    VkClearValue clear = {0};
    clear.color = (VkClearColorValue){ { r, g_, b, a } };

    VkRenderPassBeginInfo rp_begin = {0};
    rp_begin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp_begin.renderPass = g->render_pass;
    rp_begin.framebuffer = g->framebuffers[image_index];
    rp_begin.renderArea = (VkRect2D){ { 0, 0 }, g->extent };
    rp_begin.clearValueCount = 1;
    rp_begin.pClearValues = &clear;

    vkCmdBeginRenderPass(g->command_buffer, &rp_begin, VK_SUBPASS_CONTENTS_INLINE);

    /* Remember which image this frame is rendering into for end_frame. */
    g->current_image = image_index;
    return 1;
}

VkCommandBuffer sf_vulkan_gui_command_buffer(sf_vulkan_gui *g)
{
    return g ? g->command_buffer : VK_NULL_HANDLE;
}

int sf_vulkan_gui_end_frame(sf_vulkan_gui *g)
{
    if (!g)
        return 0;
    s_error[0] = '\0';

    vkCmdEndRenderPass(g->command_buffer);

    VkResult vr = vkEndCommandBuffer(g->command_buffer);
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkEndCommandBuffer failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSubmitInfo submit = {0};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.waitSemaphoreCount = 1;
    submit.pWaitSemaphores = &g->acquire_semaphore;
    submit.pWaitDstStageMask = &wait_stage;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &g->command_buffer;
    submit.signalSemaphoreCount = 0;
    submit.pSignalSemaphores = NULL;

    /* begin_frame waited on this fence and it is now signalled; reset it so the
     * submit below does not hand the driver an already-signalled fence, which is
     * undefined behaviour and a freeze candidate on some drivers. */
    vr = vkResetFences(g->device, 1, &g->in_flight_fence);
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkResetFences failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    vr = vkQueueSubmit(g->queue, 1, &submit, g->in_flight_fence);
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkQueueSubmit failed with %s", sf_vg_result_name(vr));
        return 0;
    }

    VkPresentInfoKHR present = {0};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 0;
    present.pWaitSemaphores = NULL;
    present.swapchainCount = 1;
    present.pSwapchains = &g->swapchain;
    present.pImageIndices = &g->current_image;
    present.pResults = NULL;

    vr = vkQueuePresentKHR(g->queue, &present);
    if (vr == VK_ERROR_OUT_OF_DATE_KHR || vr == VK_SUBOPTIMAL_KHR) {
        /* Presented, but the swapchain no longer matches the window; the caller
         * should resize. Not a hard failure. */
        return 1;
    }
    if (vr != VK_SUCCESS) {
        sf_vg_set_error("vkQueuePresentKHR failed with %s", sf_vg_result_name(vr));
        return 0;
    }
    return 1;
}
