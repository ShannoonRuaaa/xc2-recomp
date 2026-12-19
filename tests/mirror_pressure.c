// Exercise pool refusal accounting without a Vulkan device.
#include <assert.h>
#include "../runtime/vk_memory.c"

GfxStats gfx_counters;
static VkCtx ctx;
VkCtx *vk_ctx(void) { return &ctx; }
void rt_log(const char *fmt, ...) { (void)fmt; }

static uint64_t tick, available;
static int queries;
uint64_t plat_now_ns(void) { return tick * 1000000; }
uint64_t mem_heap_uncommitted(void) { return 8192; }
uint64_t plat_available_ram(uint64_t pending) { assert(pending == 8192); ++queries; return available; }

static void test_reserve(void) {
    assert(mirror_ram_fits(0, UINT64_MAX) && !queries);
    available = 4096;
    assert(mirror_ram_fits(1024, 3072) && queries == 1);
    assert(!mirror_ram_fits(1024, 3073));
    mirror_ram_charge(1024, 2048);
    assert(mirror_ram_fits(1024, 1024));
    assert(!mirror_ram_fits(1024, 1025));
    tick = 249;
    assert(!mirror_ram_fits(1024, 2048) && queries == 1);
    tick = 250;
    assert(mirror_ram_fits(1024, 2048) && queries == 2);
    tick = 500;
    available = 0;
    assert(!mirror_ram_fits(1, UINT64_MAX));
    tick = 750;
    available = UINT64_MAX;
    assert(mirror_ram_fits(1024, 2048));
    mirror_ram_charge(1024, 2048);
    assert(ram_remaining == UINT64_MAX);
    puts("RAM reserve: burst accounting, sample expiry and missing measurements passed");
}

int main(void) {
    test_reserve();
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
