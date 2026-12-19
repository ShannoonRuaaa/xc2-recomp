// Exercise pool refusal accounting without a Vulkan device.
#include <assert.h>
#include "../runtime/vk_memory.c"

GfxStats gfx_counters;
static VkCtx ctx;
VkCtx *vk_ctx(void) { return &ctx; }
void rt_log(const char *fmt, ...) { (void)fmt; }

int main(void) {
    PoolRec pool = {.import_lo = 4096, .import_hi = 8192};
    mirror_retry = 1;
    ctx.budget_cap = 1u << 20;
    ctx.budget_frames = 5;
    refuse(&pool, MR_BUDGET, "cap", 1);
    assert(pool.mstate == MS_REFUSED && pool.retry_frame == 5);
    gfx_counters.frames = 5;
    for (unsigned i = 1; i <= 9; ++i) {
        refuse(&pool, MR_BUDGET, "cap", 1);
        assert(pool.retry_frame == gfx_counters.frames + (30u << (i < 6 ? i : 6)));
        assert(retry_count == 1 && m_refused_n[MR_BUDGET] == 1 && m_refused_bytes[MR_BUDGET] == 4096);
        gfx_counters.frames = pool.retry_frame;
    }
    refuse(&pool, MR_ALLOC, "OOM", 1);
    assert(!m_refused_n[MR_BUDGET] && !m_refused_bytes[MR_BUDGET]);
    assert(retry_count == 1 && m_refused_n[MR_ALLOC] == 1 && m_refused_bytes[MR_ALLOC] == 4096);
    retry_remove(&pool);
    assert(!pool.retry_reason && !retry_count && !m_refused_n[MR_ALLOC] && !m_refused_bytes[MR_ALLOC]);

    refuse(&pool, MR_BUDGET, "cap", 1);
    refuse(&pool, MR_OVERLAP, "overlap", 0);
    assert(!retry_count && !pool.retry_reason && !m_refused_n[MR_BUDGET] && m_refused_n[MR_OVERLAP] == 1);
    mirror_retry = 0;
    PoolRec disabled = {0};
    refuse(&disabled, MR_ALLOC, "OOM", 1);
    assert(!retry_count && !disabled.retry_reason && m_refused_n[MR_ALLOC] == 1);
    return 0;
}
