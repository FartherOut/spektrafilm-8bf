/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_device.h — the Vulkan device framework (see docs/VULKAN_GPU_PLAN.md,
 * phase 1).
 *
 * Sits on the dynamic loader (sf_vulkan.h) and provides the pieces every GPU
 * render needs, in the order the OFX renderer reaches them:
 *
 *   - a device context: instance, the best compute-capable physical device,
 *     logical device, compute queue and command pool;
 *   - buffers and growable, persistently-mapped scratch buffers;
 *   - descriptor-set layouts / pools / sets (storage buffers);
 *   - compute pipelines built from SPIR-V;
 *   - command-buffer allocation and a submit-and-wait helper.
 *
 * Command *recording* is left to the caller with the raw vkCmd* entry points
 * (the device context hands out the VkCommandBuffer), exactly as the OFX
 * renderer does, so phase 2 can port its recording code unchanged.
 *
 * All functions return 1 on success / 0 on failure; on failure
 * sf_vulkan_device_last_error() explains why. Handles are Vulkan's own; the
 * framework never wraps them in opaque types beyond the device context.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include "sf_vulkan.h" /* pulls in <vulkan/vulkan.h> with VK_NO_PROTOTYPES */

#ifdef __cplusplus
extern "C" {
#endif

/* ---------------------------------------------------------------------------
 * device context
 * ------------------------------------------------------------------------- */

typedef struct sf_vulkan_device sf_vulkan_device;

/* Load Vulkan if needed, create an instance, pick the best compute-capable
 * physical device (SPEKTRAFILM_VULKAN_DEVICE_INDEX forces one), create the
 * logical device, its compute queue and a command pool. NULL on failure. */
sf_vulkan_device *sf_vulkan_device_create(void);
void              sf_vulkan_device_destroy(sf_vulkan_device *d);
int               sf_vulkan_device_wait_idle(sf_vulkan_device *d);

/* Last device-framework error, or "" when none. */
const char *sf_vulkan_device_last_error(void);

/* Accessors. */
VkDevice         sf_vulkan_device_handle(sf_vulkan_device *d);
VkQueue          sf_vulkan_device_queue(sf_vulkan_device *d);
uint32_t         sf_vulkan_device_queue_family(sf_vulkan_device *d);
VkPhysicalDevice sf_vulkan_device_physical(sf_vulkan_device *d);
VkCommandPool    sf_vulkan_device_command_pool(sf_vulkan_device *d);
const VkPhysicalDeviceMemoryProperties *sf_vulkan_device_memory_properties(sf_vulkan_device *d);
/* Human-readable physical-device name (deviceName), for diagnostics. */
const char      *sf_vulkan_device_name(sf_vulkan_device *d);

/* ---------------------------------------------------------------------------
 * buffers
 * ------------------------------------------------------------------------- */

typedef struct sf_vulkan_buffer {
    VkBuffer               buffer;
    VkDeviceMemory         memory;
    void                  *mapped;   /* NULL when not mapped */
    VkDeviceSize           size;     /* requested size */
    VkDeviceSize           allocation; /* actual VkDeviceMemory size */
    VkMemoryPropertyFlags  memory_flags; /* actual property flags of the type */
} sf_vulkan_buffer;

/* Create + bind a buffer. `required`/`preferred` steer the memory-type choice
 * (preferred is a hint; required must be satisfied). `map` persistently maps
 * the whole allocation when 1. */
int  sf_vulkan_buffer_create(sf_vulkan_device *d, sf_vulkan_buffer *b,
                             VkDeviceSize size, VkBufferUsageFlags usage,
                             VkMemoryPropertyFlags required,
                             VkMemoryPropertyFlags preferred, int map);
void sf_vulkan_buffer_destroy(sf_vulkan_device *d, sf_vulkan_buffer *b);

/* Flush / invalidate a mapped, non-coherent allocation (no-ops when the memory
 * is host-coherent or nothing is mapped). `size` bytes, 0 = whole mapping. */
int sf_vulkan_buffer_flush(sf_vulkan_device *d, sf_vulkan_buffer *b, VkDeviceSize size);
int sf_vulkan_buffer_invalidate(sf_vulkan_device *d, sf_vulkan_buffer *b, VkDeviceSize size);

/* ---------------------------------------------------------------------------
 * scratch buffers: grow-on-demand, persistently mapped
 * ------------------------------------------------------------------------- */

typedef struct sf_vulkan_scratch {
    sf_vulkan_buffer      buf;
    VkDeviceSize          capacity; /* current allocation capacity */
    VkBufferUsageFlags    usage;
    VkMemoryPropertyFlags required;
    VkMemoryPropertyFlags preferred;
} sf_vulkan_scratch;

/* Ensure the scratch can hold `size` bytes, recreating it (with the usage and
 * memory flags first given to it) when it is too small. The first call must
 * pass the usage/required/preferred through sf_vulkan_scratch_init. */
int  sf_vulkan_scratch_init(sf_vulkan_scratch *s, VkBufferUsageFlags usage,
                            VkMemoryPropertyFlags required,
                            VkMemoryPropertyFlags preferred);
int  sf_vulkan_scratch_ensure(sf_vulkan_device *d, sf_vulkan_scratch *s, VkDeviceSize size);
void sf_vulkan_scratch_destroy(sf_vulkan_device *d, sf_vulkan_scratch *s);
int  sf_vulkan_scratch_flush(sf_vulkan_device *d, sf_vulkan_scratch *s, VkDeviceSize size);
int  sf_vulkan_scratch_invalidate(sf_vulkan_device *d, sf_vulkan_scratch *s, VkDeviceSize size);

/* ---------------------------------------------------------------------------
 * descriptor sets (storage buffers)
 * ------------------------------------------------------------------------- */

int  sf_vulkan_descriptor_set_layout_create(sf_vulkan_device *d,
                                            const VkDescriptorSetLayoutBinding *bindings,
                                            uint32_t count,
                                            VkDescriptorSetLayout *out);
void sf_vulkan_descriptor_set_layout_destroy(sf_vulkan_device *d,
                                             VkDescriptorSetLayout layout);

int  sf_vulkan_descriptor_pool_create(sf_vulkan_device *d,
                                      const VkDescriptorPoolSize *sizes, uint32_t count,
                                      uint32_t max_sets,
                                      VkDescriptorPool *out);
void sf_vulkan_descriptor_pool_destroy(sf_vulkan_device *d, VkDescriptorPool pool);

int  sf_vulkan_descriptor_set_alloc(sf_vulkan_device *d, VkDescriptorPool pool,
                                    VkDescriptorSetLayout layout,
                                    VkDescriptorSet *out);

/* Write a STORAGE_BUFFER descriptor pointing at [offset, offset+range) of
 * `buffer` (range 0 = whole buffer). */
int  sf_vulkan_descriptor_set_write_buffer(sf_vulkan_device *d, VkDescriptorSet set,
                                           uint32_t binding, VkBuffer buffer,
                                           VkDeviceSize offset, VkDeviceSize range);

/* ---------------------------------------------------------------------------
 * compute pipelines
 * ------------------------------------------------------------------------- */

typedef struct sf_vulkan_pipeline {
    VkPipeline       pipeline;
    VkPipelineLayout layout;
    VkShaderModule   shader;
} sf_vulkan_pipeline;

/* Build a compute pipeline from `spirv_size` bytes of SPIR-V. `set_layouts`
 * (one per descriptor set the shader binds) and `push_ranges` may be NULL/0.
 * The pipeline owns its shader module and layout; destroy with
 * sf_vulkan_pipeline_destroy. */
int  sf_vulkan_pipeline_create(sf_vulkan_device *d, sf_vulkan_pipeline *p,
                               const uint32_t *spirv, size_t spirv_size,
                               const VkDescriptorSetLayout *set_layouts, uint32_t set_count,
                               const VkPushConstantRange *push_ranges, uint32_t push_count);
void sf_vulkan_pipeline_destroy(sf_vulkan_device *d, sf_vulkan_pipeline *p);

/* ---------------------------------------------------------------------------
 * command buffers
 * ------------------------------------------------------------------------- */

typedef struct sf_vulkan_command sf_vulkan_command;

/* Allocate a primary command buffer from the device's pool (reset on alloc).
 * Record into sf_vulkan_command_handle(c) with the raw vkCmd* calls, then
 * sf_vulkan_submit_wait runs it and blocks until the GPU is done. */
int             sf_vulkan_command_alloc(sf_vulkan_device *d, sf_vulkan_command **out);
void            sf_vulkan_command_free(sf_vulkan_device *d, sf_vulkan_command *c);
VkCommandBuffer sf_vulkan_command_handle(sf_vulkan_command *c);

/* Submit `c` to the compute queue and wait for the GPU to finish. */
int sf_vulkan_submit_wait(sf_vulkan_device *d, sf_vulkan_command *c);

#ifdef __cplusplus
}
#endif
