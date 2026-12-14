// Included by vk_astc.c. A second device owns every Vulkan handle here.
// Only coherent host bytes cross devices. Uploads are serialized by tex_lock.
enum { AUX_RAW = 1 << 20, AUX_RGBA = 4 << 20, AUX_TABLE = AUX_RAW + AUX_RGBA };
static struct {
    VkDevice dev;
    VkQueue queue;
    VkCommandPool pool;
    VkCommandBuffer cb;
    VkFence fence;
    VkBuffer buf;
    VkDeviceMemory mem;
    uint8_t *map;
    VkDescriptorSetLayout dsl;
    VkPipelineLayout layout;
    VkPipeline pipeline;
    PFN_vkCmdPushDescriptorSetKHR push;
    PFN_vkCmdBindPipeline bind;
    PFN_vkCmdPushConstants constants;
    PFN_vkCmdDispatch dispatch;
    int ready, pending;
    uint32_t output_bytes;
    uint64_t calls, bytes, wait_ns;
} aux;

static void aux_release(void) {
    VkDevice d = aux.dev;
    if (!d) return;
    if (aux.pending) vkDeviceWaitIdle(d);
    vkDestroyCommandPool(d, aux.pool, NULL);
    vkDestroyFence(d, aux.fence, NULL);
    vkDestroyPipeline(d, aux.pipeline, NULL);
    vkDestroyPipelineLayout(d, aux.layout, NULL);
    vkDestroyDescriptorSetLayout(d, aux.dsl, NULL);
    vkDestroyBuffer(d, aux.buf, NULL);
    if (aux.map) vkUnmapMemory(d, aux.mem);
    vkFreeMemory(d, aux.mem, NULL);
    vkDestroyDevice(d, NULL);
    if (aux.calls) rt_log("vk: iGPU ASTC %llu uploads, %.1f MiB returned, %.2f ms total fence wait",
                          (unsigned long long)aux.calls, aux.bytes / 1048576.0, aux.wait_ns / 1e6);
    memset(&aux, 0, sizeof aux);
}

static int aux_open(VkPhysicalDevice phys) {
    VkQueueFamilyProperties families[32];
    uint32_t count = 32, family = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(phys, &count, families);
    while (family < count && !(families[family].queueFlags & VK_QUEUE_COMPUTE_BIT)) family++;
    if (family == count) return 0;
    float priority = 0.5f;
    VkDeviceQueueCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family,
                                  .queueCount = 1, .pQueuePriorities = &priority};
    const char *ext = VK_KHR_PUSH_DESCRIPTOR_EXTENSION_NAME;
    VkDeviceCreateInfo di = {.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1,
                             .pQueueCreateInfos = &qi, .enabledExtensionCount = 1, .ppEnabledExtensionNames = &ext};
    VkDevice d;
    if (vkCreateDevice(phys, &di, NULL, &d) != VK_SUCCESS) return 0;
    aux.dev = d;
    vkGetDeviceQueue(d, family, 0, &aux.queue);
    aux.push = (PFN_vkCmdPushDescriptorSetKHR)vkGetDeviceProcAddr(d, "vkCmdPushDescriptorSetKHR");
    // vk_rec.h routes the renderer's commands through its recording thread.
    // This command buffer belongs to a separate device and stays on this thread.
    aux.bind = (PFN_vkCmdBindPipeline)vkGetDeviceProcAddr(d, "vkCmdBindPipeline");
    aux.constants = (PFN_vkCmdPushConstants)vkGetDeviceProcAddr(d, "vkCmdPushConstants");
    aux.dispatch = (PFN_vkCmdDispatch)vkGetDeviceProcAddr(d, "vkCmdDispatch");
    VkBufferCreateInfo bi = {.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = AUX_TABLE + TAB_SIZE,
                             .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT};
    // Publish only successfully created handles to the common cleanup path.
    VkBuffer buf;
    if (!aux.push || vkCreateBuffer(d, &bi, NULL, &buf) != VK_SUCCESS) goto fail;
    aux.buf = buf;
    VkMemoryRequirements req;
    VkPhysicalDeviceMemoryProperties props;
    vkGetBufferMemoryRequirements(d, aux.buf, &req);
    vkGetPhysicalDeviceMemoryProperties(phys, &props);
    VkMemoryPropertyFlags need = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                 VK_MEMORY_PROPERTY_HOST_CACHED_BIT;
    uint32_t type = 0;
    while (type < props.memoryTypeCount &&
           (!(req.memoryTypeBits & (1u << type)) || (props.memoryTypes[type].propertyFlags & need) != need)) type++;
    VkMemoryAllocateInfo ai = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
                               .memoryTypeIndex = type};
    VkDeviceMemory mem;
    void *map;
    if (type == props.memoryTypeCount || vkAllocateMemory(d, &ai, NULL, &mem) != VK_SUCCESS) goto fail;
    aux.mem = mem;
    if (vkBindBufferMemory(d, aux.buf, mem, 0) != VK_SUCCESS ||
        vkMapMemory(d, mem, 0, VK_WHOLE_SIZE, 0, &map) != VK_SUCCESS) goto fail;
    aux.map = map;
    fill_tables(aux.map + AUX_TABLE);
    VkCommandPoolCreateInfo pi = {.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family};
    VkCommandPool pool;
    if (vkCreateCommandPool(d, &pi, NULL, &pool) != VK_SUCCESS) goto fail;
    aux.pool = pool;
    VkCommandBufferAllocateInfo ci = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                      .commandPool = aux.pool, .commandBufferCount = 1};
    VkFenceCreateInfo fi = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence;
    if (vkAllocateCommandBuffers(d, &ci, &aux.cb) != VK_SUCCESS ||
        vkCreateFence(d, &fi, NULL, &fence) != VK_SUCCESS) goto fail;
    aux.fence = fence;
    if (!decode_pipeline(d, &aux.dsl, &aux.layout, &aux.pipeline)) goto fail;
    aux.ready = 1;
    return 1;
fail:
    aux_release();
    return 0;
}

static void aux_init(VkCtx *c) {
    VkPhysicalDevice devices[16];
    uint32_t n = 16;
    if (c->props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU &&
        vkEnumeratePhysicalDevices(c->instance, &n, devices) == VK_SUCCESS) {
        for (uint32_t i = 0; i < n; ++i) {
            VkPhysicalDeviceProperties p;
            vkGetPhysicalDeviceProperties(devices[i], &p);
            if (devices[i] != c->phys && p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU &&
                p.apiVersion >= VK_API_VERSION_1_1 && aux_open(devices[i])) {
                rt_log("vk: ASTC helper %s, renderer %s", p.deviceName, c->props.deviceName);
                return;
            }
        }
    }
    rt_log("vk: no compatible separate integrated GPU for ASTC, using the renderer");
}

int vk_astc_aux_available(uint32_t w, uint32_t h) {
    return aux.ready && !aux.pending && w <= 1024 && h <= 1024 && w * h >= 256 * 256;
}

int vk_astc_aux_start(const void *raw, uint32_t w, uint32_t h, uint32_t bw, uint32_t bh, int srgb) {
    if (!vk_astc_aux_available(w, h) || bw < 4 || bw > 12 || bh < 4 || bh > 12) return 0;
    uint32_t bx = (w + bw - 1) / bw, by = (h + bh - 1) / bh;
    memcpy(aux.map, raw, bx * by * 16);
    VkCommandBuffer cb = aux.cb;
    VkCommandBufferBeginInfo begin = {.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                       .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    if (vkResetCommandPool(aux.dev, aux.pool, 0) != VK_SUCCESS ||
        vkResetFences(aux.dev, 1, &aux.fence) != VK_SUCCESS || vkBeginCommandBuffer(cb, &begin) != VK_SUCCESS) goto fail;
    VkDescriptorBufferInfo buffers[3] = {{aux.buf, 0, AUX_RAW}, {aux.buf, AUX_RAW, AUX_RGBA},
                                        {aux.buf, AUX_TABLE, TAB_SIZE}};
    VkWriteDescriptorSet writes[3];
    for (unsigned i = 0; i < 3; ++i)
        writes[i] = (VkWriteDescriptorSet){.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = i,
                    .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &buffers[i]};
    aux.bind(cb, VK_PIPELINE_BIND_POINT_COMPUTE, aux.pipeline);
    aux.push(cb, VK_PIPELINE_BIND_POINT_COMPUTE, aux.layout, 0, 3, writes);
    Push pc = {0, 0, w, h, bw, bh, bx, bx * by, srgb != 0};
    aux.constants(cb, aux.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
    uint32_t bpw = bw * bh <= 64 ? 64 / (bw * bh) : 1;
    aux.dispatch(cb, (bx + bpw - 1) / bpw, by, 1);
    VkMemoryBarrier barrier = {.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER,
                               .srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 1, &barrier, 0, NULL, 0, NULL);
    VkSubmitInfo si = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
    if (vkEndCommandBuffer(cb) != VK_SUCCESS || vkQueueSubmit(aux.queue, 1, &si, aux.fence) != VK_SUCCESS) goto fail;
    aux.pending = 1;
    aux.output_bytes = w * h * 4;
    return 1;
fail:
    aux.ready = 0;
    rt_log("vk: iGPU ASTC submit failed, returning to the renderer");
    return 0;
}

static const void *vk_astc_aux_finish(void) {
    if (!aux.pending) return NULL;
    uint64_t start = plat_now_ns();
    if (vkWaitForFences(aux.dev, 1, &aux.fence, VK_TRUE, 50000000) != VK_SUCCESS) {
        aux.ready = 0;
        rt_log("vk: iGPU ASTC completion failed or exceeded 50 ms, returning to the renderer");
        return NULL;
    }
    aux.wait_ns += plat_now_ns() - start;
    aux.pending = 0;
    aux.calls++;
    aux.bytes += aux.output_bytes;
    return aux.map + AUX_RAW;
}
