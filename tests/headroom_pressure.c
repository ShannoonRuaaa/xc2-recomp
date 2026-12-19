#include <assert.h>
#include <stdio.h>
#include "../runtime/vk_headroom.c"
#include "../runtime/vk_block.h"

uint32_t mem_trim_pending;
GfxStats gfx_counters;
static VmaBudget measured;
static uint64_t available;
static unsigned samples;
uint64_t mem_heap_uncommitted(void) { return 8192; }
uint64_t plat_available_ram(uint64_t pending) { assert(pending == 8192); ++samples; return available; }
void vmaGetHeapBudgets(VmaAllocator a, VmaBudget *out) {
    (void)a;
    out[0] = measured;
}

static void test_budget(void) {
    VkCtx ctx = {0};
    const uint64_t mib = 1ull << 20;
    uint32_t n;
    assert(vk_budget_number(NULL, &n) && !n);
    assert(vk_budget_number("", &n) && !n);
    assert(vk_budget_number("0", &n) && !n);
    assert(vk_budget_number("4294967295", &n) && n == UINT32_MAX);
    assert(!vk_budget_number("4294967296", &n));
    assert(!vk_budget_number("-1", &n));
    assert(!vk_budget_number("1024MiB", &n));
    assert(!vk_budget_number("0.5", &n));
    ctx.mem_props.memoryHeaps[0].flags = VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
    measured.budget = 4096 * mib;
    measured.usage = 800 * mib;
    assert(room(&ctx, 0, 64 * mib));
    assert(!samples);
    ctx.ram_reserve = 512 * mib;
    available = 576 * mib;
    assert(room(&ctx, 0, 64 * mib));
    --available;
    assert(!room(&ctx, 0, 64 * mib));
    available = UINT64_MAX;
    assert(room(&ctx, 0, 64 * mib));
    ctx.ram_reserve = 0;
    ctx.budget_cap = 1024 * mib;
    assert(!vk_policy_budget(&ctx, 0));
    assert(vk_policy_budget(&ctx, 512 * mib) == 512 * mib);
    assert(vk_policy_budget(&ctx, measured.budget) == 1024 * mib);
    assert(!room(&ctx, 0, 64 * mib));
    ctx.mem_props.memoryHeaps[0].flags = 0;
    assert(room(&ctx, 0, 64 * mib));
    ctx.mem_props.memoryHeaps[0].flags = VK_MEMORY_HEAP_DEVICE_LOCAL_BIT;
    gfx_counters.frames = 999;
    assert(!room(&ctx, 0, 64 * mib));
    ctx.budget_frames = 1000;
    assert(!room(&ctx, 0, 64 * mib));
    uint64_t cap = vk_policy_budget(&ctx, measured.budget);
    assert(!vk_mirror_over_budget(measured.usage, 96 * mib, cap));
    assert(vk_mirror_over_budget(measured.usage, 96 * mib + 1, cap));
    assert(vk_mirror_over_budget(UINT64_MAX, 1, cap));
    gfx_counters.frames++;
    assert(room(&ctx, 0, 64 * mib));
    assert(vk_policy_budget(&ctx, measured.budget) == measured.budget);
    assert(!vk_mirror_over_budget(measured.usage, 128 * mib, vk_policy_budget(&ctx, measured.budget)));
    assert(measured.budget == 4096 * mib && measured.usage == 800 * mib);
    gfx_counters.frames = 0;
    puts("VRAM simulation: bounds, device locality, mirror margin and frame expiry passed");
}
static uint64_t ms;
static unsigned freed;
uint64_t plat_now_ns(void) { return ms * 1000000; }
void vmaFreeMemory(VmaAllocator allocator, VmaAllocation allocation) {
    assert(allocation && allocator);
    ++freed;
}

int main(void) {
    test_budget();
    static VkCtx ctx;
    ctx.mem_props.memoryHeaps[0].size = 4ull << 30;
    assert(!vk_large_heap_block(NULL, 0) && !vk_large_heap_block("0", 0));
    assert(block_size(&ctx, 0) == (256ull << 20));
    assert(vk_large_heap_block("0", 1) == VK_COMPACT_BLOCK_BYTES);
    assert(vk_large_heap_block("-1", 1) == VK_COMPACT_BLOCK_BYTES);
    assert(!vk_large_heap_block("1025", 0) && !vk_large_heap_block("64x", 0));
    assert(!vk_large_heap_block("4294967360", 0));
    assert(!block_mib(NULL) && !block_mib("") && !block_mib("0") && !block_mib("-1"));
    assert(!block_mib("1025") && !block_mib("1.5") && !block_mib("1e2"));
    assert(vk_large_heap_block("1e2", 1) == VK_COMPACT_BLOCK_BYTES);
    for (int i = 1; i <= 1024; ++i) {
        char text[12];
        snprintf(text, sizeof text, "%d", i);
        assert(block_mib(text) == i);
        assert(vk_large_heap_block(text, 1) == (VkDeviceSize)i << 20);
    }
    assert(vk_large_heap_block("1024", 0) == (1024ull << 20));
    ctx.vma_block = vk_large_heap_block("64", 1);
    assert(block_size(&ctx, 0) == (64ull << 20));
    ctx.mem_props.memoryHeaps[0].size = 1ull << 30;
    assert(block_size(&ctx, 0) == (128ull << 20));
    ctx.vma = (VmaAllocator)&ctx;
    uint64_t resume = 0;
    H.anchor[0] = (VmaAllocation)&H.anchor[0];
    H.anchor[63] = (VmaAllocation)&H.anchor[63];
    assert(!pressure_pause(&ctx, &resume) && !freed);
    mem_request_trim();
    mem_request_trim();
    assert(pressure_pause(&ctx, &resume) && freed == 2 && !H.anchor[0] && !H.anchor[63]);
    assert(mem_take_trim(TRIM_TEXTURES));
    ms = 4999;
    assert(pressure_pause(&ctx, &resume));
    mem_request_trim();
    assert(pressure_pause(&ctx, &resume) && freed == 2);
    ms = 5000;
    assert(pressure_pause(&ctx, &resume));
    ms = 9999;
    assert(!pressure_pause(&ctx, &resume) && !resume);
    puts("headroom pressure: coalescing, release, cooldown and resume passed");
}
