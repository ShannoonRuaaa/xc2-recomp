// Linux with VMA on the include path. The fixture includes the recorder directly.
// clang -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Iruntime tests/recorder_batch.c
//     runtime/platform/{linux,common}.c -pthread -ldl -lvulkan -lm -o /tmp/recorder_batch
// timeout 20 /tmp/recorder_batch
// The real recorder consumes mocked draws. No device, surface or game required.
#include <assert.h>
#include "../runtime/vk_rec.c"

VkCaps vk_caps;
unsigned rt_trace;
static int block;
static uint32_t consumed;
static VkCommandBuffer part;
const char *cfg_get(const char *name) { return !strcmp(name, "XC2_REC_PUB") ? "ab" : NULL; }
int rt_ab(void) { return block; }
int rt_knob(const char *name, const char *def) { return atoi(def); }
void rt_log(const char *fmt, ...) {}
void rt_fatal(const char *fmt, ...) { abort(); }
void vk_device_fault_report(VkResult result) { abort(); }
void vk_crumb(VkCommandBuffer cb, int kind, uint64_t n) { abort(); }

VKAPI_ATTR void VKAPI_CALL vkCmdDraw(VkCommandBuffer cb, uint32_t n, uint32_t inst, uint32_t first, uint32_t base) {
    assert(cb == part && n == consumed && inst == 1 && first == 2 && base == 3);
    ++consumed;
}

int main(void) {
    assert(!parse_batch(NULL) && !parse_batch("") && !parse_batch("0"));
    assert(!parse_batch("-1") && !parse_batch("1ms") && !parse_batch("4294967360"));
    assert(parse_batch("2097152") == RING_WORDS && !parse_batch("2097153"));
    assert(parse_batch("64") == 64 && parse_batch("8192") == 8192);
    uint32_t sent = 0;
    for (block = 0; block < 2; ++block) {
        part = (VkCommandBuffer)(uintptr_t)(block + 1);
        rec_begin(part);
        assert(rec_live && Q.batch == (block ? 8192 : 64));
        uint64_t start = Q.put_h;
        while (Q.put_h - start < Q.batch) {
            assert(__atomic_load_n(&Q.head, __ATOMIC_ACQUIRE) == start);
            rc_vkCmdDraw(part, sent++, 1, 2, 3);
        }
        assert(__atomic_load_n(&Q.head, __ATOMIC_ACQUIRE) == Q.put_h);
        rc_vkCmdDraw(part, sent++, 1, 2, 3);
        rec_drain();
        assert(consumed == sent);
        rec_end();
    }
    // Three words per draw cannot tile the ring. A maximum batch needs to
    // publish even a short run before waiting for space at a wrap.
    batch_ab = 0;
    batch_words = RING_WORDS;
    part = (VkCommandBuffer)(uintptr_t)3;
    rec_begin(part);
    for (unsigned i = 0; i < RING_WORDS; i++) rc_vkCmdDraw(part, sent++, 1, 2, 3);
    rec_end();
    assert(consumed == sent && Q.put_h > 3 * RING_WORDS);
    return 0;
}
