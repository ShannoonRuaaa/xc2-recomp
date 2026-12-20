// clang -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Iruntime -I"$VMA_INCLUDE" tests/vertex_span.c -o /tmp/span
// Run /tmp/span and /tmp/span dynamic. The mock holds the command buffer state across partial updates.
#include <assert.h>
#include "../runtime/vk_exec_draw.c"

static int dynamic, calls;
static uint32_t start_slot, slots;
static uint64_t generation = 1;
static VkBuffer bound[17];
static VkDeviceSize offsets[17], sizes[17], strides[17];
int vk_mem_census_on, vk_mirror_on;
volatile int vk_capture_on;
int cfg_bool(const char *name) { assert(!strcmp(name, "XC2_VB_SPAN")); return 1; }
void rt_log(const char *fmt, ...) {}
int vk_pipeline_vertex_input_dynamic(void) { return dynamic; }
uint64_t vk_mem_gen(void) { return generation; }
int vk_mem_resolve(uint64_t addr, uint64_t size, VkMemSpan *out) {
    *out = (VkMemSpan){.buffer = (VkBuffer)(uintptr_t)generation, .offset = addr, .avail = 4096};
    return 1;
}
void vk_mem_bound_note(void *pool) { abort(); }
void vk_mem_use(VkMemSpan *sp, uint64_t n) { abort(); }
void vk_mem_count(int cls, int use, uint64_t bytes) { abort(); }
void vk_capture_note(uint64_t addr, uint64_t size) { abort(); }

void rc_vkCmdBindVertexBuffers2(VkCommandBuffer cb, uint32_t first, uint32_t n, const VkBuffer *b,
                                const VkDeviceSize *o, const VkDeviceSize *sz, const VkDeviceSize *st) {
    assert(n && first + n <= 17 && (st == NULL) == dynamic);
    ++calls;
    start_slot = first;
    slots = n;
    memcpy(bound + first, b, n * sizeof *b);
    memcpy(offsets + first, o, n * sizeof *o);
    memcpy(sizes + first, sz, n * sizeof *sz);
    if (st) memcpy(strides + first, st, n * sizeof *st);
}

static VkExec ex;
static void check(uint32_t first, uint32_t count) {
    calls = 0;
    bind_vertex_buffers(&ex);
    assert(calls == !!count && (!count || (start_slot == first && slots == count)));
    assert(!memcmp(bound, B.vb, sizeof bound) && !memcmp(offsets, B.vo, sizeof offsets));
    assert(!memcmp(sizes, B.vsz, sizeof sizes) && (dynamic || !memcmp(strides, B.vstr, sizeof strides)));
}

int main(int argc, char **argv) {
    dynamic = argc > 1;
    Z.zbuf = (VkBuffer)(uintptr_t)99;
    check(0, 17);
    check(0, 0);
    for (int i = 0; i < 16; ++i) {
        ex.vbuf[i].address = 64 + i * 128;
        ex.vbuf[i].size = 128;
        ++vbuf_serial;
        check(i, 1);
    }
    ex.vbuf[5].size = 32;
    ex.vbuf[12].address += 16;
    ++vbuf_serial;
    check(5, 8);
    ex.pipe.vstream[7].stride = 16;
    check(7, dynamic ? 0 : 1);
    ++generation;
    check(0, 16);
    ex.vbuf[15].address = 0;
    ++vbuf_serial;
    check(15, 1);
    vk_exec_draw_new_cb();
    check(0, 17);
    puts("Vertex binding spans passed");
}
