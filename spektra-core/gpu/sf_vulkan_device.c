/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_device.c — the Vulkan device framework (see sf_vulkan_device.h).
 *
 * Models the OFX renderer's setup (upstream/spektrafilm-ofx/src/
 * SpektraVulkanRenderer.cpp): instance at Vulkan 1.1 with no extensions,
 * compute-queue-family selection preferring a dedicated compute family,
 * memory-type choice with a preferred-flags hint, growable persistently
 * mapped scratch buffers, and submit-and-wait command execution.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>

#include "sf_vulkan_device.h"

/* ---------------------------------------------------------------------------
 * error reporting
 * ------------------------------------------------------------------------- */

static char s_error[512];

static void sf_vd_set_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s_error, sizeof(s_error), fmt, ap);
    va_end(ap);
}

const char *sf_vulkan_device_last_error(void)
{
    return s_error;
}

static const char *sf_vd_result_name(VkResult result)
{
    switch (result) {
    case VK_SUCCESS:                     return "VK_SUCCESS";
    case VK_NOT_READY:                   return "VK_NOT_READY";
    case VK_TIMEOUT:                     return "VK_TIMEOUT";
    case VK_EVENT_SET:                   return "VK_EVENT_SET";
    case VK_EVENT_RESET:                 return "VK_EVENT_RESET";
    case VK_INCOMPLETE:                  return "VK_INCOMPLETE";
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
    default:                             return "VK_ERROR_UNKNOWN";
    }
}

/* ---------------------------------------------------------------------------
 * device-selection helpers (ported from the OFX renderer)
 * ------------------------------------------------------------------------- */

#define SF_VD_MAX_DEVICES        16
#define SF_VD_MAX_QUEUE_FAMILIES 16

static int sf_vd_device_type_score(VkPhysicalDeviceType type)
{
    switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:   return 4000;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU: return 3000;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:    return 2000;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:            return 1000;
    default:                                     return 0;
    }
}

/* Prefer a dedicated compute family (no graphics bit); otherwise fall back to
 * the first compute-capable family. Mirrors chooseComputeQueueFamily. */
static int sf_vd_choose_compute_queue_family(VkPhysicalDevice candidate,
                                             uint32_t *out_family,
                                             int *out_dedicated)
{
    uint32_t count = SF_VD_MAX_QUEUE_FAMILIES;
    VkQueueFamilyProperties families[SF_VD_MAX_QUEUE_FAMILIES];
    vkGetPhysicalDeviceQueueFamilyProperties(candidate, &count, families);
    if (count == 0 || count > SF_VD_MAX_QUEUE_FAMILIES)
        return 0;

    uint32_t fallback = UINT32_MAX;
    for (uint32_t i = 0; i < count; ++i) {
        VkQueueFlags flags = families[i].queueFlags;
        if (families[i].queueCount == 0 || (flags & VK_QUEUE_COMPUTE_BIT) == 0)
            continue;
        if ((flags & VK_QUEUE_GRAPHICS_BIT) == 0) {
            *out_family = i;
            *out_dedicated = 1;
            return 1;
        }
        if (fallback == UINT32_MAX)
            fallback = i;
    }

    if (fallback != UINT32_MAX) {
        *out_family = fallback;
        *out_dedicated = 0;
        return 1;
    }
    return 0;
}

/* Pick a memory type satisfying `required`; prefer one that also carries
 * `preferred`. Returns UINT32_MAX when nothing matches. Mirrors
 * findMemoryTypeIndex. */
static uint32_t sf_vd_find_memory_type(const VkPhysicalDeviceMemoryProperties *props,
                                       uint32_t type_bits,
                                       VkMemoryPropertyFlags required,
                                       VkMemoryPropertyFlags preferred)
{
    uint32_t fallback = UINT32_MAX;
    uint32_t count = props->memoryTypeCount;
    for (uint32_t i = 0; i < count; ++i) {
        if ((type_bits & (1u << i)) == 0)
            continue;
        VkMemoryPropertyFlags flags = props->memoryTypes[i].propertyFlags;
        if ((flags & required) != required)
            continue;
        if ((flags & preferred) == preferred)
            return i;
        if (fallback == UINT32_MAX)
            fallback = i;
    }
    return fallback;
}

/* ---------------------------------------------------------------------------
 * device context
 * ------------------------------------------------------------------------- */

struct sf_vulkan_device {
    VkInstance                        instance;
    VkPhysicalDevice                  physical;
    VkPhysicalDeviceProperties        physical_props;
    VkPhysicalDeviceMemoryProperties  memory_props;
    VkDevice                          device;
    VkQueue                           queue;
    uint32_t                          queue_family;
    VkCommandPool                     command_pool;
    char                              name[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
};

sf_vulkan_device *sf_vulkan_device_create(void)
{
    s_error[0] = '\0';

    if (!sf_vulkan_load()) {
        sf_vd_set_error("the Vulkan loader failed to start: %s", sf_vulkan_error());
        return NULL;
    }

    sf_vulkan_device *d = (sf_vulkan_device *)calloc(1, sizeof(*d));
    if (!d) {
        sf_vd_set_error("out of host memory");
        return NULL;
    }

    /* instance: Vulkan 1.1, no extensions, no layers (as the OFX renderer). */
    VkApplicationInfo app = {0};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.pApplicationName = "spektrafilm";
    app.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
    app.pEngineName = "spektrafilm";
    app.engineVersion = VK_MAKE_VERSION(1, 0, 0);
    app.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo instance_info = {0};
    instance_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instance_info.pApplicationInfo = &app;

    VkResult r = vkCreateInstance(&instance_info, NULL, &d->instance);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateInstance failed with %s", sf_vd_result_name(r));
        free(d);
        return NULL;
    }

    /* physical device selection */
    VkPhysicalDevice devices[SF_VD_MAX_DEVICES];
    uint32_t device_count = SF_VD_MAX_DEVICES;
    r = vkEnumeratePhysicalDevices(d->instance, &device_count, devices);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkEnumeratePhysicalDevices failed with %s", sf_vd_result_name(r));
        goto fail;
    }
    if (device_count == 0) {
        sf_vd_set_error("no Vulkan physical device is available");
        goto fail;
    }
    if (device_count > SF_VD_MAX_DEVICES)
        device_count = SF_VD_MAX_DEVICES;

    VkPhysicalDevice chosen = VK_NULL_HANDLE;
    uint32_t chosen_family = 0;

    const char *requested = getenv("SPEKTRAFILM_VULKAN_DEVICE_INDEX");
    if (requested && requested[0]) {
        char *end = NULL;
        unsigned long idx = strtoul(requested, &end, 10);
        if (!end || *end != '\0' || idx >= device_count) {
            sf_vd_set_error("SPEKTRAFILM_VULKAN_DEVICE_INDEX does not identify "
                            "an available Vulkan physical device");
            goto fail;
        }
        chosen = devices[idx];
        int dedicated = 0;
        if (!sf_vd_choose_compute_queue_family(chosen, &chosen_family, &dedicated)) {
            sf_vd_set_error("the requested Vulkan physical device does not expose "
                            "a compute-capable queue family");
            goto fail;
        }
    } else {
        int best_score = INT_MIN;
        for (uint32_t i = 0; i < device_count; ++i) {
            uint32_t family = 0;
            int dedicated = 0;
            if (!sf_vd_choose_compute_queue_family(devices[i], &family, &dedicated))
                continue;
            VkPhysicalDeviceProperties props = {0};
            vkGetPhysicalDeviceProperties(devices[i], &props);
            int score = sf_vd_device_type_score(props.deviceType) + (dedicated ? 100 : 0);
            if (score > best_score) {
                best_score = score;
                chosen = devices[i];
                chosen_family = family;
            }
        }
        if (chosen == VK_NULL_HANDLE) {
            sf_vd_set_error("no Vulkan compute-capable queue family is available");
            goto fail;
        }
    }

    d->physical = chosen;
    d->queue_family = chosen_family;
    vkGetPhysicalDeviceProperties(chosen, &d->physical_props);
    vkGetPhysicalDeviceMemoryProperties(chosen, &d->memory_props);
    snprintf(d->name, sizeof(d->name), "%s", d->physical_props.deviceName);

    /* logical device: one compute queue. */
    float priority = 1.0f;
    VkDeviceQueueCreateInfo queue_info = {0};
    queue_info.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
    queue_info.queueFamilyIndex = chosen_family;
    queue_info.queueCount = 1;
    queue_info.pQueuePriorities = &priority;

    VkDeviceCreateInfo device_info = {0};
    device_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
    device_info.queueCreateInfoCount = 1;
    device_info.pQueueCreateInfos = &queue_info;

    r = vkCreateDevice(chosen, &device_info, NULL, &d->device);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateDevice failed with %s", sf_vd_result_name(r));
        goto fail;
    }

    vkGetDeviceQueue(d->device, chosen_family, 0, &d->queue);

    /* command pool */
    VkCommandPoolCreateInfo pool_info = {0};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = chosen_family;
    r = vkCreateCommandPool(d->device, &pool_info, NULL, &d->command_pool);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateCommandPool failed with %s", sf_vd_result_name(r));
        goto fail;
    }

    return d;

fail:
    if (d->command_pool != VK_NULL_HANDLE)
        vkDestroyCommandPool(d->device, d->command_pool, NULL);
    if (d->device != VK_NULL_HANDLE)
        vkDestroyDevice(d->device, NULL);
    if (d->instance != VK_NULL_HANDLE)
        vkDestroyInstance(d->instance, NULL);
    free(d);
    return NULL;
}

void sf_vulkan_device_destroy(sf_vulkan_device *d)
{
    if (!d)
        return;
    if (d->command_pool != VK_NULL_HANDLE)
        vkDestroyCommandPool(d->device, d->command_pool, NULL);
    if (d->device != VK_NULL_HANDLE)
        vkDestroyDevice(d->device, NULL);
    if (d->instance != VK_NULL_HANDLE)
        vkDestroyInstance(d->instance, NULL);
    free(d);
}

int sf_vulkan_device_wait_idle(sf_vulkan_device *d)
{
    VkResult r = vkDeviceWaitIdle(d->device);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkDeviceWaitIdle failed with %s", sf_vd_result_name(r));
        return 0;
    }
    return 1;
}

VkDevice         sf_vulkan_device_handle(sf_vulkan_device *d)          { return d->device; }
VkQueue          sf_vulkan_device_queue(sf_vulkan_device *d)           { return d->queue; }
uint32_t         sf_vulkan_device_queue_family(sf_vulkan_device *d)    { return d->queue_family; }
VkPhysicalDevice sf_vulkan_device_physical(sf_vulkan_device *d)        { return d->physical; }
VkCommandPool    sf_vulkan_device_command_pool(sf_vulkan_device *d)    { return d->command_pool; }

const VkPhysicalDeviceMemoryProperties *sf_vulkan_device_memory_properties(sf_vulkan_device *d)
{
    return &d->memory_props;
}

const char *sf_vulkan_device_name(sf_vulkan_device *d)
{
    return d->name;
}

/* ---------------------------------------------------------------------------
 * buffers
 * ------------------------------------------------------------------------- */

int sf_vulkan_buffer_create(sf_vulkan_device *d, sf_vulkan_buffer *b,
                            VkDeviceSize size, VkBufferUsageFlags usage,
                            VkMemoryPropertyFlags required,
                            VkMemoryPropertyFlags preferred, int map)
{
    memset(b, 0, sizeof(*b));
    s_error[0] = '\0';

    VkBufferCreateInfo buffer_info = {0};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = size;
    buffer_info.usage = usage;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult r = vkCreateBuffer(d->device, &buffer_info, NULL, &b->buffer);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateBuffer failed with %s", sf_vd_result_name(r));
        return 0;
    }

    VkMemoryRequirements requirements = {0};
    vkGetBufferMemoryRequirements(d->device, b->buffer, &requirements);

    uint32_t type_index = sf_vd_find_memory_type(&d->memory_props,
                                                 requirements.memoryTypeBits,
                                                 required, preferred);
    if (type_index == UINT32_MAX) {
        sf_vd_set_error("unable to find a compatible Vulkan memory type");
        vkDestroyBuffer(d->device, b->buffer, NULL);
        b->buffer = VK_NULL_HANDLE;
        return 0;
    }

    VkMemoryAllocateInfo alloc_info = {0};
    alloc_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    alloc_info.allocationSize = requirements.size;
    alloc_info.memoryTypeIndex = type_index;

    r = vkAllocateMemory(d->device, &alloc_info, NULL, &b->memory);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkAllocateMemory failed with %s", sf_vd_result_name(r));
        vkDestroyBuffer(d->device, b->buffer, NULL);
        b->buffer = VK_NULL_HANDLE;
        return 0;
    }

    r = vkBindBufferMemory(d->device, b->buffer, b->memory, 0);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkBindBufferMemory failed with %s", sf_vd_result_name(r));
        vkFreeMemory(d->device, b->memory, NULL);
        vkDestroyBuffer(d->device, b->buffer, NULL);
        b->buffer = VK_NULL_HANDLE;
        b->memory = VK_NULL_HANDLE;
        return 0;
    }

    b->size = size;
    b->allocation = requirements.size;
    b->memory_flags = d->memory_props.memoryTypes[type_index].propertyFlags;

    if (map) {
        r = vkMapMemory(d->device, b->memory, 0, requirements.size, 0, &b->mapped);
        if (r != VK_SUCCESS) {
            sf_vd_set_error("vkMapMemory failed with %s", sf_vd_result_name(r));
            vkFreeMemory(d->device, b->memory, NULL);
            vkDestroyBuffer(d->device, b->buffer, NULL);
            b->buffer = VK_NULL_HANDLE;
            b->memory = VK_NULL_HANDLE;
            return 0;
        }
    }

    return 1;
}

void sf_vulkan_buffer_destroy(sf_vulkan_device *d, sf_vulkan_buffer *b)
{
    if (b->mapped) {
        vkUnmapMemory(d->device, b->memory);
        b->mapped = NULL;
    }
    if (b->buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(d->device, b->buffer, NULL);
        b->buffer = VK_NULL_HANDLE;
    }
    if (b->memory != VK_NULL_HANDLE) {
        vkFreeMemory(d->device, b->memory, NULL);
        b->memory = VK_NULL_HANDLE;
    }
    b->size = 0;
    b->allocation = 0;
    b->memory_flags = 0;
}

int sf_vulkan_buffer_flush(sf_vulkan_device *d, sf_vulkan_buffer *b, VkDeviceSize size)
{
    if (!b->mapped)
        return 1;
    if (b->memory_flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
        return 1;

    VkMappedMemoryRange range = {0};
    range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    range.memory = b->memory;
    range.offset = 0;
    range.size = size ? size : VK_WHOLE_SIZE;

    VkResult r = vkFlushMappedMemoryRanges(d->device, 1, &range);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkFlushMappedMemoryRanges failed with %s", sf_vd_result_name(r));
        return 0;
    }
    return 1;
}

int sf_vulkan_buffer_invalidate(sf_vulkan_device *d, sf_vulkan_buffer *b, VkDeviceSize size)
{
    if (!b->mapped)
        return 1;
    if (b->memory_flags & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)
        return 1;

    VkMappedMemoryRange range = {0};
    range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
    range.memory = b->memory;
    range.offset = 0;
    range.size = size ? size : VK_WHOLE_SIZE;

    VkResult r = vkInvalidateMappedMemoryRanges(d->device, 1, &range);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkInvalidateMappedMemoryRanges failed with %s", sf_vd_result_name(r));
        return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------------------
 * scratch buffers
 * ------------------------------------------------------------------------- */

int sf_vulkan_scratch_init(sf_vulkan_scratch *s, VkBufferUsageFlags usage,
                           VkMemoryPropertyFlags required,
                           VkMemoryPropertyFlags preferred)
{
    memset(s, 0, sizeof(*s));
    s->usage = usage;
    s->required = required;
    s->preferred = preferred;
    return 1;
}

int sf_vulkan_scratch_ensure(sf_vulkan_device *d, sf_vulkan_scratch *s, VkDeviceSize size)
{
    if (s->buf.buffer != VK_NULL_HANDLE &&
        s->buf.memory != VK_NULL_HANDLE &&
        s->capacity >= size &&
        (s->buf.memory_flags & s->required) == s->required) {
        return 1;
    }

    sf_vulkan_scratch_destroy(d, s);

    if (!sf_vulkan_buffer_create(d, &s->buf, size, s->usage,
                                 s->required, s->preferred, 1)) {
        return 0;
    }
    s->capacity = s->buf.allocation;
    return 1;
}

void sf_vulkan_scratch_destroy(sf_vulkan_device *d, sf_vulkan_scratch *s)
{
    sf_vulkan_buffer_destroy(d, &s->buf);
    s->capacity = 0;
}

int sf_vulkan_scratch_flush(sf_vulkan_device *d, sf_vulkan_scratch *s, VkDeviceSize size)
{
    return sf_vulkan_buffer_flush(d, &s->buf, size);
}

int sf_vulkan_scratch_invalidate(sf_vulkan_device *d, sf_vulkan_scratch *s, VkDeviceSize size)
{
    return sf_vulkan_buffer_invalidate(d, &s->buf, size);
}

/* ---------------------------------------------------------------------------
 * descriptor sets (storage buffers)
 * ------------------------------------------------------------------------- */

int sf_vulkan_descriptor_set_layout_create(sf_vulkan_device *d,
                                           const VkDescriptorSetLayoutBinding *bindings,
                                           uint32_t count,
                                           VkDescriptorSetLayout *out)
{
    VkDescriptorSetLayoutCreateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    info.bindingCount = count;
    info.pBindings = bindings;

    VkResult r = vkCreateDescriptorSetLayout(d->device, &info, NULL, out);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateDescriptorSetLayout failed with %s", sf_vd_result_name(r));
        return 0;
    }
    return 1;
}

void sf_vulkan_descriptor_set_layout_destroy(sf_vulkan_device *d,
                                             VkDescriptorSetLayout layout)
{
    if (layout != VK_NULL_HANDLE)
        vkDestroyDescriptorSetLayout(d->device, layout, NULL);
}

int sf_vulkan_descriptor_pool_create(sf_vulkan_device *d,
                                     const VkDescriptorPoolSize *sizes, uint32_t count,
                                     uint32_t max_sets,
                                     VkDescriptorPool *out)
{
    VkDescriptorPoolCreateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    info.maxSets = max_sets;
    info.poolSizeCount = count;
    info.pPoolSizes = sizes;

    VkResult r = vkCreateDescriptorPool(d->device, &info, NULL, out);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateDescriptorPool failed with %s", sf_vd_result_name(r));
        return 0;
    }
    return 1;
}

void sf_vulkan_descriptor_pool_destroy(sf_vulkan_device *d, VkDescriptorPool pool)
{
    if (pool != VK_NULL_HANDLE)
        vkDestroyDescriptorPool(d->device, pool, NULL);
}

int sf_vulkan_descriptor_set_alloc(sf_vulkan_device *d, VkDescriptorPool pool,
                                   VkDescriptorSetLayout layout,
                                   VkDescriptorSet *out)
{
    VkDescriptorSetAllocateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    info.descriptorPool = pool;
    info.descriptorSetCount = 1;
    info.pSetLayouts = &layout;

    VkResult r = vkAllocateDescriptorSets(d->device, &info, out);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkAllocateDescriptorSets failed with %s", sf_vd_result_name(r));
        return 0;
    }
    return 1;
}

int sf_vulkan_descriptor_set_write_buffer(sf_vulkan_device *d, VkDescriptorSet set,
                                          uint32_t binding, VkBuffer buffer,
                                          VkDeviceSize offset, VkDeviceSize range)
{
    VkDescriptorBufferInfo buffer_info = {0};
    buffer_info.buffer = buffer;
    buffer_info.offset = offset;
    buffer_info.range = range ? range : VK_WHOLE_SIZE;

    VkWriteDescriptorSet write = {0};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set;
    write.dstBinding = binding;
    write.dstArrayElement = 0;
    write.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    write.descriptorCount = 1;
    write.pBufferInfo = &buffer_info;

    vkUpdateDescriptorSets(d->device, 1, &write, 0, NULL);
    return 1;
}

/* ---------------------------------------------------------------------------
 * compute pipelines
 * ------------------------------------------------------------------------- */

int sf_vulkan_pipeline_create(sf_vulkan_device *d, sf_vulkan_pipeline *p,
                              const uint32_t *spirv, size_t spirv_size,
                              const VkDescriptorSetLayout *set_layouts, uint32_t set_count,
                              const VkPushConstantRange *push_ranges, uint32_t push_count)
{
    memset(p, 0, sizeof(*p));
    s_error[0] = '\0';

    VkShaderModuleCreateInfo shader_info = {0};
    shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shader_info.codeSize = spirv_size;
    shader_info.pCode = spirv;

    VkResult r = vkCreateShaderModule(d->device, &shader_info, NULL, &p->shader);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateShaderModule failed with %s", sf_vd_result_name(r));
        return 0;
    }

    VkPipelineLayoutCreateInfo layout_info = {0};
    layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout_info.setLayoutCount = set_count;
    layout_info.pSetLayouts = set_layouts;
    layout_info.pushConstantRangeCount = push_count;
    layout_info.pPushConstantRanges = push_ranges;

    r = vkCreatePipelineLayout(d->device, &layout_info, NULL, &p->layout);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreatePipelineLayout failed with %s", sf_vd_result_name(r));
        vkDestroyShaderModule(d->device, p->shader, NULL);
        p->shader = VK_NULL_HANDLE;
        return 0;
    }

    VkPipelineShaderStageCreateInfo stage = {0};
    stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    stage.module = p->shader;
    stage.pName = "main";

    VkComputePipelineCreateInfo pipeline_info = {0};
    pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipeline_info.stage = stage;
    pipeline_info.layout = p->layout;

    r = vkCreateComputePipelines(d->device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, &p->pipeline);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateComputePipelines failed with %s", sf_vd_result_name(r));
        vkDestroyPipelineLayout(d->device, p->layout, NULL);
        vkDestroyShaderModule(d->device, p->shader, NULL);
        p->layout = VK_NULL_HANDLE;
        p->shader = VK_NULL_HANDLE;
        return 0;
    }

    return 1;
}

void sf_vulkan_pipeline_destroy(sf_vulkan_device *d, sf_vulkan_pipeline *p)
{
    if (p->pipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(d->device, p->pipeline, NULL);
        p->pipeline = VK_NULL_HANDLE;
    }
    if (p->layout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(d->device, p->layout, NULL);
        p->layout = VK_NULL_HANDLE;
    }
    if (p->shader != VK_NULL_HANDLE) {
        vkDestroyShaderModule(d->device, p->shader, NULL);
        p->shader = VK_NULL_HANDLE;
    }
}

/* ---------------------------------------------------------------------------
 * command buffers
 * ------------------------------------------------------------------------- */

struct sf_vulkan_command {
    VkCommandBuffer buffer;
    VkFence         fence;
};

int sf_vulkan_command_alloc(sf_vulkan_device *d, sf_vulkan_command **out)
{
    s_error[0] = '\0';

    sf_vulkan_command *c = (sf_vulkan_command *)calloc(1, sizeof(*c));
    if (!c) {
        sf_vd_set_error("out of host memory");
        return 0;
    }

    VkCommandBufferAllocateInfo info = {0};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    info.commandPool = d->command_pool;
    info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    info.commandBufferCount = 1;

    VkResult r = vkAllocateCommandBuffers(d->device, &info, &c->buffer);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkAllocateCommandBuffers failed with %s", sf_vd_result_name(r));
        free(c);
        return 0;
    }

    VkFenceCreateInfo fence_info = {0};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    r = vkCreateFence(d->device, &fence_info, NULL, &c->fence);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkCreateFence failed with %s", sf_vd_result_name(r));
        vkFreeCommandBuffers(d->device, d->command_pool, 1, &c->buffer);
        free(c);
        return 0;
    }

    *out = c;
    return 1;
}

void sf_vulkan_command_free(sf_vulkan_device *d, sf_vulkan_command *c)
{
    if (!c)
        return;
    if (c->fence != VK_NULL_HANDLE)
        vkDestroyFence(d->device, c->fence, NULL);
    if (c->buffer != VK_NULL_HANDLE)
        vkFreeCommandBuffers(d->device, d->command_pool, 1, &c->buffer);
    free(c);
}

VkCommandBuffer sf_vulkan_command_handle(sf_vulkan_command *c)
{
    return c->buffer;
}

int sf_vulkan_submit_wait(sf_vulkan_device *d, sf_vulkan_command *c)
{
    s_error[0] = '\0';

    VkResult r = vkResetFences(d->device, 1, &c->fence);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkResetFences failed with %s", sf_vd_result_name(r));
        return 0;
    }

    VkSubmitInfo submit = {0};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submit.commandBufferCount = 1;
    submit.pCommandBuffers = &c->buffer;

    r = vkQueueSubmit(d->queue, 1, &submit, c->fence);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkQueueSubmit failed with %s", sf_vd_result_name(r));
        return 0;
    }

    r = vkWaitForFences(d->device, 1, &c->fence, VK_TRUE, UINT64_MAX);
    if (r != VK_SUCCESS) {
        sf_vd_set_error("vkWaitForFences failed with %s", sf_vd_result_name(r));
        return 0;
    }

    return 1;
}



