/* SPDX-License-Identifier: GPL-3.0-or-later */
/* sf_vulkan_tex.cpp — Vulkan preview texture (phase 3). See sf_vulkan_tex.h.
 *
 * The upload path mirrors the ImGui Vulkan backend's font-atlas upload
 * (imgui_impl_vulkan.cpp): a host-visible staging buffer is filled on the CPU,
 * copied into the GPU-local image with vkCmdCopyBufferToImage between pipeline
 * barriers, and submitted on a one-time command buffer with vkQueueWaitIdle.
 * The synchronous wait matches the D3D11 path's UpdateSubresource.
 *
 * On a size change the image is reallocated (as sf_d3d11's sf_tex does) and the
 * descriptor set is freed back to the ImGui backend's pool with
 * ImGui_ImplVulkan_RemoveTexture before a fresh one is registered, so a window
 * resize drag cannot exhaust the pool. The free happens after the upload's
 * vkQueueWaitIdle, so the previous frame (which still referenced the old image
 * view) has completed and the descriptor set is no longer in use. */

#include "sf_vulkan_tex.h"

#include "imgui_impl_vulkan.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char s_error[512];

static void sf_vt_set_error(const char *fmt, ...)
{
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(s_error, sizeof(s_error), fmt, ap);
  va_end(ap);
}

struct sf_vulkan_tex
{
  sf_vulkan_gui *g;
  VkDevice device;
  VkQueue queue;
  uint32_t queue_family;

  VkImage image;
  VkDeviceMemory image_memory;
  VkImageView image_view;
  VkDescriptorSet descriptor_set; /* NULL until the first successful update */

  VkBuffer staging;
  VkDeviceMemory staging_memory;
  VkDeviceSize staging_size;

  VkCommandPool upload_pool;
  VkCommandBuffer upload_cmd;

  int w, h;
  int uploaded; /* 1 once the first upload has left the image readable */
};

static void sf_vt_destroy_image(sf_vulkan_tex *t);

/* Find a memory type index whose property flags include all of `props`, within
 * `type_bits`. Returns UINT32_MAX when none matches. */
static uint32_t sf_vt_find_memory_type(VkPhysicalDevice physical,
                                       uint32_t type_bits, VkMemoryPropertyFlags props)
{
  VkPhysicalDeviceMemoryProperties mem;
  vkGetPhysicalDeviceMemoryProperties(physical, &mem);
  for (uint32_t i = 0; i < mem.memoryTypeCount; ++i) {
    if ((type_bits & (1u << i)) &&
        (mem.memoryTypes[i].propertyFlags & props) == props)
      return i;
  }
  return UINT32_MAX;
}

/* Allocate memory for an object's requirements requiring `props`. `is_image`
 * picks vkGetImageMemoryRequirements vs vkGetBufferMemoryRequirements. Returns
 * 1 on success (sets *out_memory). */
static int sf_vt_alloc_memory(sf_vulkan_tex *t, int is_image, void *object,
                              VkMemoryPropertyFlags props, VkDeviceMemory *out_memory)
{
  VkMemoryRequirements req;
  if (is_image)
    vkGetImageMemoryRequirements(t->device, (VkImage)object, &req);
  else
    vkGetBufferMemoryRequirements(t->device, (VkBuffer)object, &req);

  uint32_t type = sf_vt_find_memory_type(sf_vulkan_gui_physical(t->g),
                                         req.memoryTypeBits, props);
  if (type == UINT32_MAX) {
    sf_vt_set_error("no Vulkan memory type matches the required properties");
    return 0;
  }

  VkMemoryAllocateInfo alloc = {};
  alloc.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
  alloc.allocationSize = req.size;
  alloc.memoryTypeIndex = type;
  VkResult r = vkAllocateMemory(t->device, &alloc, NULL, out_memory);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkAllocateMemory failed (%d)", (int)r);
    return 0;
  }
  return 1;
}

/* Create the image + memory + image view for w*h. Destroys any previous image.
 * Returns 1 on success. */
static int sf_vt_create_image(sf_vulkan_tex *t, int w, int h)
{
  sf_vt_destroy_image(t); /* no-op when there is nothing to destroy */

  VkImageCreateInfo info = {};
  info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
  info.imageType = VK_IMAGE_TYPE_2D;
  info.format = VK_FORMAT_R8G8B8A8_UNORM;
  info.extent = { (uint32_t)w, (uint32_t)h, 1 };
  info.mipLevels = 1;
  info.arrayLayers = 1;
  info.samples = VK_SAMPLE_COUNT_1_BIT;
  info.tiling = VK_IMAGE_TILING_OPTIMAL;
  info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
  info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

  VkResult r = vkCreateImage(t->device, &info, NULL, &t->image);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkCreateImage failed (%d)", (int)r);
    return 0;
  }

  if (!sf_vt_alloc_memory(t, 1, t->image, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &t->image_memory)) {
    vkDestroyImage(t->device, t->image, NULL);
    t->image = VK_NULL_HANDLE;
    return 0;
  }
  r = vkBindImageMemory(t->device, t->image, t->image_memory, 0);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkBindImageMemory failed (%d)", (int)r);
    vkFreeMemory(t->device, t->image_memory, NULL);
    t->image_memory = VK_NULL_HANDLE;
    vkDestroyImage(t->device, t->image, NULL);
    t->image = VK_NULL_HANDLE;
    return 0;
  }

  VkImageViewCreateInfo view = {};
  view.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
  view.image = t->image;
  view.viewType = VK_IMAGE_VIEW_TYPE_2D;
  view.format = VK_FORMAT_R8G8B8A8_UNORM;
  view.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  view.subresourceRange.levelCount = 1;
  view.subresourceRange.layerCount = 1;
  r = vkCreateImageView(t->device, &view, NULL, &t->image_view);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkCreateImageView failed (%d)", (int)r);
    vkFreeMemory(t->device, t->image_memory, NULL);
    t->image_memory = VK_NULL_HANDLE;
    vkDestroyImage(t->device, t->image, NULL);
    t->image = VK_NULL_HANDLE;
    return 0;
  }

  t->w = w;
  t->h = h;
  return 1;
}

static void sf_vt_destroy_image(sf_vulkan_tex *t)
{
  if (t->image_view) {
    vkDestroyImageView(t->device, t->image_view, NULL);
    t->image_view = VK_NULL_HANDLE;
  }
  if (t->image) {
    vkDestroyImage(t->device, t->image, NULL);
    t->image = VK_NULL_HANDLE;
  }
  if (t->image_memory) {
    vkFreeMemory(t->device, t->image_memory, NULL);
    t->image_memory = VK_NULL_HANDLE;
  }
  t->w = 0;
  t->h = 0;
}

/* Create or grow the staging buffer to at least `size` bytes. Returns 1 on
 * success. */
static int sf_vt_ensure_staging(sf_vulkan_tex *t, VkDeviceSize size)
{
  if (t->staging && t->staging_size >= size)
    return 1;

  if (t->staging) {
    vkDestroyBuffer(t->device, t->staging, NULL);
    t->staging = VK_NULL_HANDLE;
  }
  if (t->staging_memory) {
    vkFreeMemory(t->device, t->staging_memory, NULL);
    t->staging_memory = VK_NULL_HANDLE;
  }

  VkBufferCreateInfo info = {};
  info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  info.size = size;
  info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
  info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
  VkResult r = vkCreateBuffer(t->device, &info, NULL, &t->staging);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkCreateBuffer failed (%d)", (int)r);
    return 0;
  }

  /* Prefer host-coherent staging memory, but fall back to plain host-visible.
   * The ImGui backend's font atlas (which uploads successfully on the same
   * device) asks for host-visible only and flushes explicitly; this upload
   * already calls vkFlushMappedMemoryRanges, so a host-visible-only buffer is
   * safe. Requiring the combined type here would fail on a device that exposes
   * no host-visible+coherent type while the backend's own atlas still works. */
  if (!sf_vt_alloc_memory(t, 0, t->staging,
                          VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                          VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                          &t->staging_memory)) {
    s_error[0] = '\0'; /* the coherent attempt failed; retry host-visible only */
    if (!sf_vt_alloc_memory(t, 0, t->staging,
                            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT,
                            &t->staging_memory)) {
      vkDestroyBuffer(t->device, t->staging, NULL);
      t->staging = VK_NULL_HANDLE;
      return 0;
    }
  }
  r = vkBindBufferMemory(t->device, t->staging, t->staging_memory, 0);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkBindBufferMemory failed (%d)", (int)r);
    vkFreeMemory(t->device, t->staging_memory, NULL);
    t->staging_memory = VK_NULL_HANDLE;
    vkDestroyBuffer(t->device, t->staging, NULL);
    t->staging = VK_NULL_HANDLE;
    return 0;
  }

  t->staging_size = size;
  return 1;
}

sf_vulkan_tex *sf_vulkan_tex_create(sf_vulkan_gui *g)
{
  if (!g) {
    sf_vt_set_error("null GUI framework");
    return NULL;
  }
  s_error[0] = '\0';

  sf_vulkan_tex *t = (sf_vulkan_tex *)calloc(1, sizeof(sf_vulkan_tex));
  if (!t) {
    sf_vt_set_error("out of host memory");
    return NULL;
  }

  t->g = g;
  t->device = sf_vulkan_gui_device(g);
  t->queue = sf_vulkan_gui_queue(g);
  t->queue_family = sf_vulkan_gui_queue_family(g);

  /* A dedicated command pool for the staging-buffer copies, kept across uploads
   * (reset each time), exactly as the ImGui backend keeps its TexCommandPool. */
  VkCommandPoolCreateInfo pool = {};
  pool.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
  pool.queueFamilyIndex = t->queue_family;
  pool.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
  VkResult r = vkCreateCommandPool(t->device, &pool, NULL, &t->upload_pool);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkCreateCommandPool failed (%d)", (int)r);
    free(t);
    return NULL;
  }

  VkCommandBufferAllocateInfo cmd = {};
  cmd.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
  cmd.commandPool = t->upload_pool;
  cmd.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
  cmd.commandBufferCount = 1;
  r = vkAllocateCommandBuffers(t->device, &cmd, &t->upload_cmd);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkAllocateCommandBuffers failed (%d)", (int)r);
    vkDestroyCommandPool(t->device, t->upload_pool, NULL);
    free(t);
    return NULL;
  }

  return t;
}

int sf_vulkan_tex_update(sf_vulkan_tex *t, int w, int h, const unsigned char *rgba)
{
  if (!t || !t->device)
    return 0;
  if (w <= 0 || h <= 0 || !rgba)
    return 0;

  const VkDeviceSize pitch = (VkDeviceSize)w * 4u;
  const VkDeviceSize size = pitch * (VkDeviceSize)h;

  /* (Re)create the image when the size changed. */
  if (!t->image || t->w != w || t->h != h) {
    if (!sf_vt_create_image(t, w, h))
      return 0;
    t->uploaded = 0;
  }

  if (!sf_vt_ensure_staging(t, size))
    return 0;

  /* Fill the staging buffer. */
  void *map = NULL;
  VkResult r = vkMapMemory(t->device, t->staging_memory, 0, size, 0, &map);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkMapMemory failed (%d)", (int)r);
    return 0;
  }
  memcpy(map, rgba, (size_t)size);
  VkMappedMemoryRange range = {};
  range.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE;
  range.memory = t->staging_memory;
  range.size = size;
  vkFlushMappedMemoryRanges(t->device, 1, &range);
  vkUnmapMemory(t->device, t->staging_memory);

  /* Record the copy: barrier the staging buffer for transfer read, transition
   * the image to transfer dst, copy, transition back to shader read. */
  r = vkResetCommandPool(t->device, t->upload_pool, 0);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkResetCommandPool failed (%d)", (int)r);
    return 0;
  }
  VkCommandBufferBeginInfo begin = {};
  begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  r = vkBeginCommandBuffer(t->upload_cmd, &begin);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkBeginCommandBuffer failed (%d)", (int)r);
    return 0;
  }

  VkBufferMemoryBarrier upload_barrier = {};
  upload_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
  upload_barrier.srcAccessMask = VK_ACCESS_HOST_WRITE_BIT;
  upload_barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
  upload_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  upload_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  upload_barrier.buffer = t->staging;
  upload_barrier.offset = 0;
  upload_barrier.size = size;

  VkImageMemoryBarrier copy_barrier = {};
  copy_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  copy_barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  copy_barrier.oldLayout = t->uploaded ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
                                       : VK_IMAGE_LAYOUT_UNDEFINED;
  copy_barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  copy_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  copy_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  copy_barrier.image = t->image;
  copy_barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  copy_barrier.subresourceRange.levelCount = 1;
  copy_barrier.subresourceRange.layerCount = 1;

  vkCmdPipelineBarrier(t->upload_cmd,
                       VK_PIPELINE_STAGE_HOST_BIT | VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                       VK_PIPELINE_STAGE_TRANSFER_BIT, 0,
                       0, NULL, 1, &upload_barrier, 1, &copy_barrier);

  VkBufferImageCopy region = {};
  region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  region.imageSubresource.layerCount = 1;
  region.imageExtent = { (uint32_t)w, (uint32_t)h, 1 };

  vkCmdCopyBufferToImage(t->upload_cmd, t->staging, t->image,
                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

  VkImageMemoryBarrier use_barrier = {};
  use_barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
  use_barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
  use_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
  use_barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
  use_barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
  use_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  use_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  use_barrier.image = t->image;
  use_barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
  use_barrier.subresourceRange.levelCount = 1;
  use_barrier.subresourceRange.layerCount = 1;

  vkCmdPipelineBarrier(t->upload_cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                       VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0,
                       0, NULL, 0, NULL, 1, &use_barrier);

  r = vkEndCommandBuffer(t->upload_cmd);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkEndCommandBuffer failed (%d)", (int)r);
    return 0;
  }

  VkSubmitInfo submit = {};
  submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
  submit.commandBufferCount = 1;
  submit.pCommandBuffers = &t->upload_cmd;
  r = vkQueueSubmit(t->queue, 1, &submit, VK_NULL_HANDLE);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkQueueSubmit failed (%d)", (int)r);
    return 0;
  }
  r = vkQueueWaitIdle(t->queue);
  if (r != VK_SUCCESS) {
    sf_vt_set_error("vkQueueWaitIdle failed (%d)", (int)r);
    return 0;
  }

  /* Register the descriptor set now that the image is readable. On a size
   * change the previous set referenced the old image view: free it back to the
   * pool first (the wait above guarantees the previous frame is done), then
   * register a fresh one for the new image view. */
  if (t->descriptor_set) {
    ImGui_ImplVulkan_RemoveTexture(t->descriptor_set);
    t->descriptor_set = VK_NULL_HANDLE;
  }
  t->descriptor_set = ImGui_ImplVulkan_AddTexture(t->image_view,
                                                  VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
  if (t->descriptor_set == VK_NULL_HANDLE) {
    sf_vt_set_error("ImGui_ImplVulkan_AddTexture failed");
    return 0;
  }

  t->uploaded = 1;
  return 1;
}

void sf_vulkan_tex_destroy(sf_vulkan_tex *t)
{
  if (!t)
    return;
  if (t->descriptor_set) {
    ImGui_ImplVulkan_RemoveTexture(t->descriptor_set);
    t->descriptor_set = VK_NULL_HANDLE;
  }
  sf_vt_destroy_image(t);
  if (t->staging) {
    vkDestroyBuffer(t->device, t->staging, NULL);
    t->staging = VK_NULL_HANDLE;
  }
  if (t->staging_memory) {
    vkFreeMemory(t->device, t->staging_memory, NULL);
    t->staging_memory = VK_NULL_HANDLE;
  }
  if (t->upload_cmd) {
    vkFreeCommandBuffers(t->device, t->upload_pool, 1, &t->upload_cmd);
    t->upload_cmd = VK_NULL_HANDLE;
  }
  if (t->upload_pool) {
    vkDestroyCommandPool(t->device, t->upload_pool, NULL);
    t->upload_pool = VK_NULL_HANDLE;
  }
  free(t);
}

void *sf_vulkan_tex_srv(sf_vulkan_tex *t)
{
  return t ? (void *)t->descriptor_set : NULL;
}

const char *sf_vulkan_tex_last_error(void)
{
  return s_error;
}
