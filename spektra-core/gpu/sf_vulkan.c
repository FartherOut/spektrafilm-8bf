/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan.c — dynamic Vulkan loader (see sf_vulkan.h).
 *
 * Opens vulkan-1.dll / libvulkan.so.1 at runtime and resolves the entry points
 * declared in sf_vulkan.h, so the .8bf keeps its KERNEL32/USER32/GDI32-only
 * import table (decision D8). The same approach the retired sf_d3d11.cpp used
 * for D3D11.
 */
#include <stdio.h>
#include <stdarg.h>

#include "sf_vulkan.h"

#ifdef _WIN32
# ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
# endif
# include <windows.h>
#else
# include <dlfcn.h>
#endif

/* ---------------------------------------------------------------------------
 * state
 * ------------------------------------------------------------------------- */

static void *s_lib = NULL;   /* HMODULE / dlhandle */
static int   s_loaded = 0;
static char  s_error[512];

static void sf_vk_set_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_error, sizeof(s_error), fmt, ap);
    va_end(ap);
}

/* ---------------------------------------------------------------------------
 * the entry-point list, defined once and reused for resolve + clear
 *
 * Every entry here is cross-platform: each is exported by every Vulkan loader,
 * so SF_VK_RESOLVE (fatal on a missing name) is safe on all of them. The
 * platform surface-creation function is deliberately absent (see the note at
 * the end of sf_vulkan.h); the platform GUI glue resolves it itself.
 * ------------------------------------------------------------------------- */

#define SF_VK_FUNCS(X) \
    X(vkCreateInstance)                              \
    X(vkDestroyInstance)                             \
    X(vkEnumeratePhysicalDevices)                    \
    X(vkGetPhysicalDeviceProperties)                 \
    X(vkGetPhysicalDeviceQueueFamilyProperties)      \
    X(vkGetPhysicalDeviceMemoryProperties)           \
    X(vkCreateDevice)                                \
    X(vkDestroyDevice)                               \
    X(vkGetDeviceQueue)                              \
    X(vkDeviceWaitIdle)                              \
    X(vkQueueSubmit)                                 \
    X(vkAllocateMemory)                              \
    X(vkFreeMemory)                                  \
    X(vkMapMemory)                                   \
    X(vkUnmapMemory)                                 \
    X(vkFlushMappedMemoryRanges)                     \
    X(vkInvalidateMappedMemoryRanges)                \
    X(vkCreateBuffer)                                \
    X(vkDestroyBuffer)                               \
    X(vkGetBufferMemoryRequirements)                 \
    X(vkBindBufferMemory)                            \
    X(vkCmdCopyBuffer)                               \
    X(vkCreateCommandPool)                           \
    X(vkDestroyCommandPool)                          \
    X(vkAllocateCommandBuffers)                      \
    X(vkFreeCommandBuffers)                          \
    X(vkBeginCommandBuffer)                          \
    X(vkEndCommandBuffer)                            \
    X(vkResetCommandBuffer)                          \
    X(vkCmdBindPipeline)                             \
    X(vkCmdDispatch)                                 \
    X(vkCmdPipelineBarrier)                          \
    X(vkCmdPushConstants)                            \
    X(vkCreateShaderModule)                          \
    X(vkDestroyShaderModule)                         \
    X(vkCreatePipelineLayout)                        \
    X(vkDestroyPipelineLayout)                       \
    X(vkCreateComputePipelines)                      \
    X(vkDestroyPipeline)                             \
    X(vkCreateDescriptorSetLayout)                   \
    X(vkDestroyDescriptorSetLayout)                  \
    X(vkCreateDescriptorPool)                        \
    X(vkDestroyDescriptorPool)                       \
    X(vkAllocateDescriptorSets)                      \
    X(vkUpdateDescriptorSets)                        \
    X(vkCmdBindDescriptorSets)                       \
    X(vkCreateFence)                                 \
    X(vkDestroyFence)                                \
    X(vkResetFences)                                 \
    X(vkWaitForFences)                               \
    X(vkCreateSemaphore)                             \
    X(vkDestroySemaphore)                            \
    X(vkGetPhysicalDeviceSurfaceSupportKHR)          \
    X(vkGetPhysicalDeviceSurfaceCapabilitiesKHR)     \
    X(vkGetPhysicalDeviceSurfaceFormatsKHR)          \
    X(vkGetPhysicalDeviceSurfacePresentModesKHR)     \
    X(vkDestroySurfaceKHR)                           \
    X(vkCreateSwapchainKHR)                          \
    X(vkDestroySwapchainKHR)                         \
    X(vkGetSwapchainImagesKHR)                       \
    X(vkAcquireNextImageKHR)                         \
    X(vkQueuePresentKHR)                             \
    X(vkQueueWaitIdle)                               \
    X(vkCreateRenderPass)                            \
    X(vkDestroyRenderPass)                           \
    X(vkCreateImageView)                             \
    X(vkDestroyImageView)                            \
    X(vkCreateFramebuffer)                           \
    X(vkDestroyFramebuffer)                          \
    X(vkResetCommandPool)                            \
    X(vkCreateImage)                                 \
    X(vkDestroyImage)                                \
    X(vkGetImageMemoryRequirements)                  \
    X(vkBindImageMemory)                             \
    X(vkCmdCopyBufferToImage)                        \
    X(vkCmdBeginRenderPass)                          \
    X(vkCmdEndRenderPass)                            \
    X(vkGetInstanceProcAddr)                         \
    X(vkGetDeviceProcAddr)

/* The header declares each entry point as an extern function-pointer global;
 * these definitions give them storage (this translation unit owns them).
 * sf_vk_resolve_all fills them in at load time. */
#define SF_VK_DEFINE(name) PFN_##name name = NULL;
SF_VK_FUNCS(SF_VK_DEFINE)
#undef SF_VK_DEFINE

/* ---------------------------------------------------------------------------
 * platform library open / symbol lookup
 * ------------------------------------------------------------------------- */

static void *sf_vk_sym(const char *name)
{
#ifdef _WIN32
    return (void *)GetProcAddress((HMODULE)s_lib, name);
#else
    return dlsym(s_lib, name);
#endif
}

static void *sf_vk_open_library(void)
{
#ifdef _WIN32
    HMODULE h = LoadLibraryA("vulkan-1.dll");
    if (!h)
        sf_vk_set_error("LoadLibraryA(\"vulkan-1.dll\") failed (error %lu); "
                        "is a Vulkan runtime installed?",
                        (unsigned long)GetLastError());
    return (void *)h;
#else
    void *h = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_LOCAL);
    if (!h) {
        const char *e = dlerror();
        sf_vk_set_error("dlopen(\"libvulkan.so.1\") failed: %s", e ? e : "unknown");
    }
    return h;
#endif
}

static void sf_vk_close_library(void)
{
    if (!s_lib)
        return;
#ifdef _WIN32
    FreeLibrary((HMODULE)s_lib);
#else
    dlclose(s_lib);
#endif
    s_lib = NULL;
}

/* ---------------------------------------------------------------------------
 * resolve / clear
 * ------------------------------------------------------------------------- */

#define SF_VK_RESOLVE(name)                                                    \
    name = (PFN_##name)(void *)sf_vk_sym(#name);                               \
    if (!name) {                                                               \
        sf_vk_set_error("the Vulkan loader is missing the entry point \"%s\"", \
                        #name);                                                \
        return 0;                                                              \
    }

#define SF_VK_CLEAR(name) name = NULL;

static int sf_vk_resolve_all(void)
{
    SF_VK_FUNCS(SF_VK_RESOLVE)
    return 1;
}

static void sf_vk_clear_all(void)
{
    SF_VK_FUNCS(SF_VK_CLEAR)
}

#undef SF_VK_RESOLVE
#undef SF_VK_CLEAR

/* ---------------------------------------------------------------------------
 * public API
 * ------------------------------------------------------------------------- */

int sf_vulkan_load(void)
{
    if (s_loaded)
        return 1;

    s_error[0] = '\0';

    s_lib = sf_vk_open_library();
    if (!s_lib)
        return 0;

    if (!sf_vk_resolve_all()) {
        sf_vk_close_library();
        return 0;
    }

    s_loaded = 1;
    return 1;
}

void sf_vulkan_unload(void)
{
    if (!s_loaded)
        return;
    s_loaded = 0;
    sf_vk_clear_all();
    sf_vk_close_library();
}

int sf_vulkan_loaded(void)
{
    return s_loaded;
}

const char *sf_vulkan_error(void)
{
    return s_error;
}
