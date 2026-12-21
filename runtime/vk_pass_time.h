// Optional rendering interval samples. Included by vk_sync.c and its CPU fixture.
// Recording is serialized by sub_lock. Only the completion thread consumes samples.
#define PASS_PAIRS 512
typedef struct {
    uint64_t frame, draws;
    uint64_t program;
    unsigned has_program, mixed;
    uint32_t serial, w, h, layers, colors, depth, busy;
} PassSample;
static PassSample *pass_ring, *pass_cur;
static uint32_t pass_next, pass_stride;
static VkQueryPool pass_pool;
static uint32_t pass_width, pass_height;
static VkQueryPool fragment_pool;
int vk_pass_timing;

static void pass_read(void *arg) {
    PassSample *p = arg;
    uint32_t q = 2u * (uint32_t)(p - pass_ring);
    uint64_t v[2];
    VkResult r = vkGetQueryPoolResults(vk_ctx()->device, pass_pool, q, 2, sizeof v, v, sizeof v[0], VK_QUERY_RESULT_64_BIT);
    if (r == VK_SUCCESS) {
        uint64_t ticks = (v[1] - v[0]) & ts_mask;
        if (fragment_pool) {
            uint64_t invocations = 0;
            VkResult status = vkGetQueryPoolResults(vk_ctx()->device, fragment_pool, q / 2, 1, sizeof invocations,
                                                    &invocations, sizeof invocations, VK_QUERY_RESULT_64_BIT);
            if (status == VK_SUCCESS)
                rt_log("vk: pass-fragments frame %llu pass %u invocations %llu", (unsigned long long)p->frame,
                       p->serial, (unsigned long long)invocations);
            else
                rt_log("vk: pass-fragments frame %llu pass %u unavailable (%d)", (unsigned long long)p->frame,
                       p->serial, (int)status);
        }
        if (p->has_program)
            rt_log("vk: pass-program frame %llu pass %u first %llu mixed %u", (unsigned long long)p->frame,
                   p->serial, (unsigned long long)p->program, p->mixed);
        rt_log("vk: pass-time frame %llu pass %u %ux%ux%u colors %u depth %u draws %llu us %.3f",
               (unsigned long long)p->frame, p->serial, p->w, p->h, p->layers, p->colors, p->depth,
               (unsigned long long)p->draws, (double)ticks * ts_period / 1000.0);
    } else {
        rt_log("vk: pass-time frame %llu pass %u unavailable (%d)", (unsigned long long)p->frame, p->serial, (int)r);
    }
    __atomic_store_n(&p->busy, 0, __ATOMIC_RELEASE);
}

static void pass_setup(VkCtx *c, uint32_t stride, uint32_t width, uint32_t height, int fragments) {
    if (!stride || ts_state != 1) return;
    pass_ring = calloc(PASS_PAIRS, sizeof *pass_ring);
    if (!pass_ring) return;
    VkQueryPoolCreateInfo qi = {.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                                .queryType = VK_QUERY_TYPE_TIMESTAMP, .queryCount = 2 * PASS_PAIRS};
    VkQueryPool pool;
    if (vkCreateQueryPool(c->device, &qi, NULL, &pool) != VK_SUCCESS) {
        free(pass_ring);
        pass_ring = NULL;
        rt_log("vk: pass-time query pool unavailable");
        return;
    }
    pass_pool = pool;
    // Optional on devices without pipelineStatisticsQuery. Keep the timestamp
    // ring usable if the extra pool cannot be allocated.
    if (fragments && c->has_pipeline_stats) {
        qi.queryType = VK_QUERY_TYPE_PIPELINE_STATISTICS;
        qi.queryCount = PASS_PAIRS;
        qi.pipelineStatistics = VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT;
        if (vkCreateQueryPool(c->device, &qi, NULL, &pool) == VK_SUCCESS) fragment_pool = pool;
    }
    rt_log("vk: pass fragment counters %s", fragment_pool ? "enabled" : "unavailable");
    pass_width = width;
    pass_height = height;
    rt_log("vk: pass-time filter %ux%u (zero matches any dimension)", width, height);
    pass_stride = stride;
    vk_pass_timing = 1;
    rt_log("vk: pass-time sampling every %u frames (GPU interval includes dependencies)", stride);
}

void vk_pass_time_begin(VkCommandBuffer cb, uint32_t serial, uint32_t w, uint32_t h, uint32_t layers,
                        uint32_t colors, uint32_t depth, uint64_t draws) {
    uint64_t frame = __atomic_load_n(&ts_frame, __ATOMIC_RELAXED);
    if (!pass_stride || frame % pass_stride || (pass_width && w != pass_width) || (pass_height && h != pass_height))
        return;
    uint32_t slot = pass_next++ % PASS_PAIRS;
    PassSample *p = &pass_ring[slot];
    if (__atomic_load_n(&p->busy, __ATOMIC_ACQUIRE)) {
        rt_log("vk: pass-time frame %llu pass %u dropped (ring busy)", (unsigned long long)frame, serial);
        return;
    }
    p->frame = frame, p->serial = serial, p->w = w, p->h = h, p->layers = layers;
    p->colors = colors, p->depth = depth, p->draws = draws;
    p->has_program = p->mixed = 0;
    __atomic_store_n(&p->busy, 1, __ATOMIC_RELEASE);
    pass_cur = p;
    vkCmdResetQueryPool(cb, pass_pool, slot * 2, 2);
    if (fragment_pool) {
        vkCmdResetQueryPool(cb, fragment_pool, slot, 1);
        vkCmdBeginQuery(cb, fragment_pool, slot, 0);
    }
    vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pass_pool, slot * 2);
}

// Capture a serial only, never a pointer into guest state. A mixed pass
// cannot be attributed to the first shader program alone.
void vk_pass_time_draw(uint64_t program) {
    PassSample *p = pass_cur;
    if (!p) return;
    if (!p->has_program) {
        p->program = program;
        p->has_program = 1;
    } else if (p->program != program) p->mixed = 1;
}

void vk_pass_time_end(VkCommandBuffer cb, uint64_t fence, uint64_t draws) {
    PassSample *p = pass_cur;
    if (!p) return;
    pass_cur = NULL;
    p->draws = draws - p->draws;
    vkCmdWriteTimestamp2(cb, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pass_pool, 2u * (uint32_t)(p - pass_ring) + 1);
    if (fragment_pool) vkCmdEndQuery(cb, fragment_pool, (uint32_t)(p - pass_ring));
    vk_completion_add(fence, pass_read, p);
}

// Called after the completion thread has drained all callbacks.
static void pass_shutdown(VkCtx *c) {
    if (c && fragment_pool) vkDestroyQueryPool(c->device, fragment_pool, NULL);
    fragment_pool = VK_NULL_HANDLE;
    if (c && pass_pool) vkDestroyQueryPool(c->device, pass_pool, NULL);
    pass_pool = VK_NULL_HANDLE;
    free(pass_ring);
    pass_ring = pass_cur = NULL;
    pass_next = pass_stride = vk_pass_timing = 0;
}
