/* SPDX-License-Identifier: GPL-3.0-or-later */
/* vk_smoke.c — headless Vulkan compute smoke test (Phase 1 of the GPU plan).
 *
 * Proves the framework end to end on a real ICD: load the Vulkan loader, pick
 * a compute device, build a compute pipeline from embedded SPIR-V, dispatch it
 * against a storage buffer, and read the result back. The shader (see
 * smoke.comp) writes 42 + gl_GlobalInvocationID.x, so a dispatch of one
 * workgroup must leave 42 in the buffer.
 *
 * Exit codes:
 *   0  the compute path works, or no Vulkan runtime/device is present (SKIP)
 *   1  Vulkan is present but the compute path failed (FAIL)
 *
 * The SKIP case keeps the Linux gate green on machines without a Vulkan ICD;
 * any real failure still fails the gate.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sf_vulkan_device.h"

/* SPIR-V generated from smoke.comp with: glslc -O -o smoke.spv smoke.comp
 * (149 words / 596 bytes). Keep in sync with smoke.comp. */
static const uint32_t k_smoke_spirv[] = {
    0x07230203, 0x00010000, 0x000d000b, 0x00000019, 0x00000000, 0x00020011, 0x00000001, 0x0006000b,
    0x00000001, 0x4c534c47, 0x6474732e, 0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001,
    0x0006000f, 0x00000005, 0x00000004, 0x6e69616d, 0x00000000, 0x0000000f, 0x00060010, 0x00000004,
    0x00000011, 0x00000001, 0x00000001, 0x00000001, 0x00030047, 0x00000007, 0x00000003, 0x00050048,
    0x00000007, 0x00000000, 0x00000023, 0x00000000, 0x00040047, 0x00000009, 0x00000021, 0x00000000,
    0x00040047, 0x00000009, 0x00000022, 0x00000000, 0x00040047, 0x0000000f, 0x0000000b, 0x0000001c,
    0x00040047, 0x00000018, 0x0000000b, 0x00000019, 0x00020013, 0x00000002, 0x00030021, 0x00000003,
    0x00000002, 0x00040015, 0x00000006, 0x00000020, 0x00000000, 0x0003001e, 0x00000007, 0x00000006,
    0x00040020, 0x00000008, 0x00000002, 0x00000007, 0x0004003b, 0x00000008, 0x00000009, 0x00000002,
    0x00040015, 0x0000000a, 0x00000020, 0x00000001, 0x0004002b, 0x0000000a, 0x0000000b, 0x00000000,
    0x0004002b, 0x00000006, 0x0000000c, 0x0000002a, 0x00040017, 0x0000000d, 0x00000006, 0x00000003,
    0x00040020, 0x0000000e, 0x00000001, 0x0000000d, 0x0004003b, 0x0000000e, 0x0000000f, 0x00000001,
    0x0004002b, 0x00000006, 0x00000010, 0x00000000, 0x00040020, 0x00000011, 0x00000001, 0x00000006,
    0x00040020, 0x00000015, 0x00000002, 0x00000006, 0x0004002b, 0x00000006, 0x00000017, 0x00000001,
    0x0006002c, 0x0000000d, 0x00000018, 0x00000017, 0x00000017, 0x00000017, 0x00050036, 0x00000002,
    0x00000004, 0x00000000, 0x00000003, 0x000200f8, 0x00000005, 0x00050041, 0x00000011, 0x00000012,
    0x0000000f, 0x00000010, 0x0004003d, 0x00000006, 0x00000013, 0x00000012, 0x00050080, 0x00000006,
    0x00000014, 0x0000000c, 0x00000013, 0x00050041, 0x00000015, 0x00000016, 0x00000009, 0x0000000b,
    0x0003003e, 0x00000016, 0x00000014, 0x000100fd, 0x00010038
};
#define K_SMOKE_SPIRV_WORDS (sizeof(k_smoke_spirv) / sizeof(k_smoke_spirv[0]))

#define SMOKE_EXPECTED 42u

int main(void)
{
    /* All resources declared and zeroed up front so the cleanup path is safe
     * no matter which step fails. */
    int failed = 0;
    sf_vulkan_device *d = NULL;
    VkDescriptorSetLayout set_layout = VK_NULL_HANDLE;
    VkDescriptorPool pool = VK_NULL_HANDLE;
    sf_vulkan_pipeline pipe;
    sf_vulkan_buffer buf;
    VkDescriptorSet set = VK_NULL_HANDLE;
    sf_vulkan_command *cmd = NULL;

    memset(&pipe, 0, sizeof(pipe));
    memset(&buf, 0, sizeof(buf));

    /* 1. loader */
    if (!sf_vulkan_load()) {
        printf("SKIP: Vulkan loader unavailable (%s)\n", sf_vulkan_error());
        return 0;
    }

    /* 2. device */
    d = sf_vulkan_device_create();
    if (!d) {
        printf("SKIP: no Vulkan compute device (%s)\n", sf_vulkan_device_last_error());
        sf_vulkan_unload();
        return 0;
    }
    printf("device: %s\n", sf_vulkan_device_name(d));

    /* 3. descriptor set layout: one storage-buffer binding at set 0 / binding 0 */
    {
        VkDescriptorSetLayoutBinding binding = {0};
        binding.binding = 0;
        binding.descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        binding.descriptorCount = 1;
        binding.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;

        if (!sf_vulkan_descriptor_set_layout_create(d, &binding, 1, &set_layout)) {
            printf("FAIL: descriptor set layout: %s\n", sf_vulkan_device_last_error());
            failed = 1;
            goto cleanup;
        }
    }

    /* 4. descriptor pool: one storage-buffer descriptor, one set */
    {
        VkDescriptorPoolSize pool_size = {0};
        pool_size.type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        pool_size.descriptorCount = 1;

        if (!sf_vulkan_descriptor_pool_create(d, &pool_size, 1, 1, &pool)) {
            printf("FAIL: descriptor pool: %s\n", sf_vulkan_device_last_error());
            failed = 1;
            goto cleanup;
        }
    }

    /* 5. pipeline layout + compute pipeline */
    if (!sf_vulkan_pipeline_create(d, &pipe, k_smoke_spirv,
                                   K_SMOKE_SPIRV_WORDS * sizeof(uint32_t),
                                   &set_layout, 1, NULL, 0)) {
        printf("FAIL: compute pipeline: %s\n", sf_vulkan_device_last_error());
        failed = 1;
        goto cleanup;
    }

    /* 6. storage buffer: device-local, host-visible, persistently mapped */
    {
        const VkDeviceSize buf_size = 256;
        if (!sf_vulkan_buffer_create(d, &buf, buf_size,
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                                     VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT |
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                                     VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 1)) {
            printf("FAIL: storage buffer: %s\n", sf_vulkan_device_last_error());
            failed = 1;
            goto cleanup;
        }

        /* initialise to a sentinel so a value of 42 can only come from the shader */
        memset(buf.mapped, 0, buf_size);
        if (!sf_vulkan_buffer_flush(d, &buf, 0)) {
            printf("FAIL: flush initial buffer: %s\n", sf_vulkan_device_last_error());
            failed = 1;
            goto cleanup;
        }
    }

    /* 7. descriptor set pointing at the buffer */
    if (!sf_vulkan_descriptor_set_alloc(d, pool, set_layout, &set)) {
        printf("FAIL: descriptor set alloc: %s\n", sf_vulkan_device_last_error());
        failed = 1;
        goto cleanup;
    }
    if (!sf_vulkan_descriptor_set_write_buffer(d, set, 0, buf.buffer, 0, 0)) {
        printf("FAIL: descriptor set write: %s\n", sf_vulkan_device_last_error());
        failed = 1;
        goto cleanup;
    }

    /* 8. record: bind pipeline + descriptor set, dispatch one workgroup,
     *    barrier the shader write into the host-read domain. */
    if (!sf_vulkan_command_alloc(d, &cmd)) {
        printf("FAIL: command alloc: %s\n", sf_vulkan_device_last_error());
        failed = 1;
        goto cleanup;
    }

    {
        VkCommandBuffer cb = sf_vulkan_command_handle(cmd);
        VkCommandBufferBeginInfo begin = {0};
        begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        if (vkBeginCommandBuffer(cb, &begin) != VK_SUCCESS) {
            printf("FAIL: vkBeginCommandBuffer\n");
            failed = 1;
            goto cleanup;
        }

        vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe.pipeline);
        vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_COMPUTE, pipe.layout,
                                0, 1, &set, 0, NULL);
        vkCmdDispatch(cb, 1, 1, 1);

        VkMemoryBarrier barrier = {0};
        barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_HOST_READ_BIT;
        vkCmdPipelineBarrier(cb,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_HOST_BIT,
                             0, 1, &barrier, 0, NULL, 0, NULL);

        if (vkEndCommandBuffer(cb) != VK_SUCCESS) {
            printf("FAIL: vkEndCommandBuffer\n");
            failed = 1;
            goto cleanup;
        }
    }

    /* 9. submit and wait */
    if (!sf_vulkan_submit_wait(d, cmd)) {
        printf("FAIL: submit/wait: %s\n", sf_vulkan_device_last_error());
        failed = 1;
        goto cleanup;
    }

    /* 10. read back (invalidate for non-coherent memory; no-op when coherent) */
    if (!sf_vulkan_buffer_invalidate(d, &buf, 0)) {
        printf("FAIL: invalidate: %s\n", sf_vulkan_device_last_error());
        failed = 1;
        goto cleanup;
    }

    {
        uint32_t value = 0;
        memcpy(&value, buf.mapped, sizeof(value));
        if (value != SMOKE_EXPECTED) {
            printf("FAIL: shader wrote %u, expected %u\n", value, SMOKE_EXPECTED);
            failed = 1;
            goto cleanup;
        }
        printf("OK: compute pipeline dispatched and wrote %u\n", value);
    }

cleanup:
    if (cmd)
        sf_vulkan_command_free(d, cmd);
    sf_vulkan_buffer_destroy(d, &buf);
    sf_vulkan_pipeline_destroy(d, &pipe);
    if (pool != VK_NULL_HANDLE)
        sf_vulkan_descriptor_pool_destroy(d, pool);
    if (set_layout != VK_NULL_HANDLE)
        sf_vulkan_descriptor_set_layout_destroy(d, set_layout);
    sf_vulkan_device_destroy(d);
    sf_vulkan_unload();

    if (failed) {
        printf("smoke test FAILED\n");
        return 1;
    }
    return 0;
}
