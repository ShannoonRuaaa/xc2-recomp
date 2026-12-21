// Drive the production sampling ring with delayed completions and a wrapping GPU clock.
#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../runtime/vk.h"
#include "../runtime/host.h"

static VkCtx ctx;
static uint64_t ts_frame, ts_mask = 255;
static int ts_state, fail_create, fail_read;
static double ts_period = 2.0;
static unsigned creates, destroys, resets, writes, queued, reads;

static int fail_stats, active_slot = -1, stats_reads;
static char line[512];
static void *pending[1024];
static void (*callback)(void *);

VkCtx *vk_ctx(void) { return &ctx; }
void rt_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof line, fmt, args);
    va_end(args);
}
void vk_completion_add(uint64_t fence, void (*fn)(void *), void *arg) {
    assert(fence == 99 && queued < 1024);
    pending[queued++] = arg;
    callback = fn;
}
static VkResult create_pool(const VkQueryPoolCreateInfo *info, VkQueryPool *pool) {
    if (info->queryType == VK_QUERY_TYPE_PIPELINE_STATISTICS) {
        assert(info->queryCount == 512 && info->pipelineStatistics == VK_QUERY_PIPELINE_STATISTIC_FRAGMENT_SHADER_INVOCATIONS_BIT);
        if (fail_stats) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
        *pool = (VkQueryPool)(uintptr_t)2;
        return VK_SUCCESS;
    }
    assert(info->queryType == VK_QUERY_TYPE_TIMESTAMP && info->queryCount == 1024);
    ++creates;
    if (fail_create) return VK_ERROR_OUT_OF_DEVICE_MEMORY;
    *pool = (VkQueryPool)(uintptr_t)1;
    return VK_SUCCESS;
}
static void reset_pair(uint32_t first, uint32_t count) {
    if (count == 1) { assert(first < 512 && active_slot == -1); return; }
    assert(first < 1024 && !(first & 1) && count == 2);
    resets++;
}
static void stamp(uint32_t q) {
    assert(q < 1024 && (q & 1) == (writes & 1));
    ++writes;
}
static VkResult read_pair(uint32_t q, uint32_t n, uint64_t *out, VkQueryResultFlags flags) {
    if (n == 1) {
        assert(q < 512 && flags == VK_QUERY_RESULT_64_BIT);
        stats_reads++;
        *out = 123;
        return fail_stats ? VK_NOT_READY : VK_SUCCESS;
    }
    assert(q < 1024 && !(q & 1) && n == 2 && flags == VK_QUERY_RESULT_64_BIT);
    ++reads;
    out[0] = 254;
    out[1] = 3;
    return fail_read ? VK_NOT_READY : VK_SUCCESS;
}
#undef vkCmdResetQueryPool
#undef vkCmdBeginQuery
#undef vkCmdEndQuery
#define vkCmdBeginQuery(cb,p,q,f) do { assert(active_slot == -1 && (q) < 512 && !(f)); active_slot = (int)(q); } while (0)
#define vkCmdEndQuery(cb,p,q) do { assert(active_slot == (int)(q)); active_slot = -1; } while (0)
#undef vkCmdWriteTimestamp2
#define vkCmdResetQueryPool(cb,p,q,n) reset_pair(q,n)
#define vkCmdWriteTimestamp2(cb,s,p,q) stamp(q)
#define vkCreateQueryPool(d,i,a,p) create_pool(i,p)
#define vkDestroyQueryPool(d,p,a) (++destroys)
#define vkGetQueryPoolResults(d,p,q,n,z,out,stride,f) read_pair(q,n,out,f)
#include "../runtime/vk_pass_time.h"

static void sample(unsigned serial) {
    vk_pass_time_begin(NULL, serial, 480, 544, 1, 2, 0, 50);
    if (pass_cur) assert(!pass_cur->has_program && !pass_cur->mixed);
    vk_pass_time_draw(0);
    vk_pass_time_draw(0);
    if (pass_cur) assert(pass_cur->has_program && !pass_cur->mixed);
    vk_pass_time_draw(UINT64_MAX);
    vk_pass_time_draw(0);
    if (pass_cur) assert(pass_cur->mixed && pass_cur->program == 0);
    vk_pass_time_end(NULL, 99, 55);
    assert(!pass_cur);
}

int main(void) {
    pass_setup(&ctx, 30, 0, 0, 1); // unavailable timestamps
    ts_state = 1;
    pass_setup(&ctx, 0, 0, 0, 0);
    assert(!pass_ring && !vk_pass_timing && !creates);
    fail_create = 1;
    pass_setup(&ctx, 30, 0, 0, 1);
    assert(!pass_ring && !vk_pass_timing && creates == 1);
    fail_create = 0;
    pass_setup(&ctx, 30, 0, 0, 1);
    assert(vk_pass_timing && pass_ring);
    ts_frame = 29;
    sample(1);
    assert(!resets && !writes && !queued);
    ts_frame = 30;
    pass_width = 1920;
    sample(2);
    pass_width = 480;
    pass_height = 1080;
    sample(3);
    assert(!resets && !writes && !queued);
    pass_height = 544;
    for (unsigned i = 0; i < PASS_PAIRS; i++) sample(i);
    sample(1001);
    assert(strstr(line, "dropped") && queued == PASS_PAIRS && !reads);
    assert(resets == PASS_PAIRS && writes == 2 * PASS_PAIRS);
    callback(pending[0]);
    assert(strstr(line, "frame 30 pass 0 480x544x1 colors 2 depth 0 draws 5 us 0.010"));
    fail_read = 1;
    callback(pending[1]);
    assert(strstr(line, "unavailable") && !pass_ring[1].busy);
    fail_read = 0;
    sample(1002);
    assert(pending[PASS_PAIRS] == pending[1]);
    for (unsigned i = 2; i < queued; i++) callback(pending[i]);
    assert(reads == queued);
    pass_shutdown(&ctx);
    assert(!pass_ring && !vk_pass_timing && destroys == 1);
    ctx.has_pipeline_stats = 1;
    fail_stats = 1;
    pass_setup(&ctx, 30, 0, 0, 1);
    assert(vk_pass_timing && !fragment_pool);
    pass_shutdown(&ctx);
    fail_stats = 0;
    pass_setup(&ctx, 30, 0, 0, 1);
    assert(fragment_pool);
    sample(1003);
    sample(1004);
    assert(active_slot == -1 && !stats_reads);
    callback(pending[queued - 1]);
    fail_stats = 1;
    callback(pending[queued - 2]);
    assert(stats_reads == 2 && strstr(line, "pass 1003") && !pass_ring[0].busy && !pass_ring[1].busy);
    pass_shutdown(&ctx);
    assert(!fragment_pool && destroys == 4);
    puts("Pass timing: stride, delayed reads, exhaustion, wrap, failures and reuse passed");
}
