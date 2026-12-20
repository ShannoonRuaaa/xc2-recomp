// clang -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Iruntime -I"$VMA_INCLUDE" tests/vertex_span.c -o /tmp/span
// Run /tmp/span {static,dynamic} with and without a second argument "used". The mock holds the command buffer state across partial updates.
#include <assert.h>
#include "../runtime/vk_exec_draw.c"

static int dynamic, calls, filtered, resolves;
static uint32_t locations;
uint32_t gfx_shader_inputs(const GfxShader *s, GfxShaderIo io[32]) { return locations; }
static uint32_t start_slot, slots;
static uint64_t generation = 1;
static VkBuffer bound[17];
static VkDeviceSize offsets[17], sizes[17], strides[17];
int vk_mem_census_on, vk_mirror_on;
volatile int vk_capture_on;
int cfg_bool(const char *name) {
    if (!strcmp(name, "XC2_VB_USED")) return filtered;
    assert(!strcmp(name, "XC2_VB_SPAN"));
    return 1;
}
void rt_log(const char *fmt, ...) {}
int vk_pipeline_vertex_input_dynamic(void) { return dynamic; }
uint64_t vk_mem_gen(void) { return generation; }
int vk_mem_resolve(uint64_t addr, uint64_t size, VkMemSpan *out) {
    ++resolves;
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
    B.streams = vertex_streams(&ex.pipe);
    bind_vertex_buffers(&ex);
    assert(calls == !!count && (!count || (start_slot == first && slots == count)));
    assert(!memcmp(bound, B.vb, sizeof bound) && !memcmp(offsets, B.vo, sizeof offsets));
    assert(!memcmp(sizes, B.vsz, sizeof sizes) && (dynamic || !memcmp(strides, B.vstr, sizeof strides)));
}

int main(int argc, char **argv) {
    dynamic = argc > 1 && !strcmp(argv[1], "dynamic");
    filtered = argc > 2;
    Z.zbuf = (VkBuffer)(uintptr_t)99;
    if (filtered) {
        ex.pipe.vs = (void *)&locations;
        for (int i = 0; i < 16; ++i) {
            ex.vbuf[i].address = 64 + i * 128;
            ex.vbuf[i].size = 128;
            va_st va = {.fmt = 1, .stream = 15 - i};
            memcpy(&ex.pipe.vattr[i], &va, sizeof va);
        }
        locations = 1u | (1u << 31);
        check(0, 17);
        assert(resolves == 1 && offsets[15] == ex.vbuf[15].address);
        ex.vbuf[0].address += 32;
        ++vbuf_serial;
        check(0, 0);
        assert(resolves == 1);
        locations = 1u << 15;
        check(0, 16);
        assert(resolves == 2 && offsets[0] == ex.vbuf[0].address && bound[15] == Z.zbuf);
        ++generation;
        check(0, 1);
        assert(resolves == 3);
        ex.pipe.vattr[15] = 0;
        check(0, 1);
        assert(resolves == 3 && bound[0] == Z.zbuf);
        locations = 1;
        check(15, 1);
        assert(resolves == 4 && offsets[15] == ex.vbuf[15].address);
        vk_exec_draw_new_cb();
        check(0, 17);
        assert(resolves == 5);
        // Every possible mask, with locations reversed relative to stream indices.
        va_st last = {.fmt = 1, .stream = 0};
        memcpy(&ex.pipe.vattr[15], &last, sizeof last);
        for (locations = 0; locations < 65536; ++locations) {
            B.streams = vertex_streams(&ex.pipe);
            bind_vertex_buffers(&ex);
            for (int i = 0; i < 16; ++i) {
                if (locations & (1u << (15 - i))) {
                    assert(offsets[i] == ex.vbuf[i].address && sizes[i] == 128);
                    assert(bound[i] == (VkBuffer)(uintptr_t)generation);
                } else assert(bound[i] == Z.zbuf);
            }
            assert(bound[16] == Z.zbuf);
        }
        puts("Vertex stream filtering passed");
        return 0;
    }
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
