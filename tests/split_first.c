// clang -O2 -ffunction-sections -fdata-sections -Wl,--gc-sections -Iruntime -I"$VMA_INCLUDE" tests/split_first.c -o /tmp/first
// Run with first-only (0/1) and shadow captures (0/1) as arguments.
#include <assert.h>
#include "../runtime/vk_exec.c"

static int first_only_test, shadow_test, side, submissions, resets;
static uint64_t now;
int cfg_bool(const char *name) { assert(!strcmp(name, "XC2_SPLIT_ALT_FIRST")); return first_only_test; }
int cfg_is_set(const char *name) { assert(!strcmp(name, "XC2_SPLIT_DRAWS")); return 0; }
int cfg_int(const char *name) {
    if (!strcmp(name, "XC2_SPLIT_DRAWS")) return 64;
    if (!strcmp(name, "XC2_SPLIT_US")) return 1000;
    if (!strcmp(name, "XC2_SPLIT_ALT_DRAWS")) return 20;
    assert(!strcmp(name, "XC2_SPLIT_ALT_US"));
    return 250;
}
int rt_knob(const char *name, const char *def) { assert(!strcmp(name, "SPLIT_ALT")); return 2; }
int rt_ab(void) { return side; }
int vk_mem_shadow_captures(void) { return shadow_test; }
void rt_log(const char *fmt, ...) {}
uint64_t kern_now_ns(void) { return now; }
VkCommandBuffer vk_sync_split(void) { ++submissions; return (VkCommandBuffer)(uintptr_t)42; }
void vk_exec_draw_new_cb(void) { ++resets; }

int main(int argc, char **argv) {
    assert(argc == 3);
    first_only_test = atoi(argv[1]);
    shadow_test = atoi(argv[2]);
    int normal_draws = shadow_test ? 0 : 64;
    for (int i = 0; i < 4; ++i) {
        VkExec ex = {0};
        int alt = i == 1 || i == 2;
        side = alt;
        split_begin();
        side = !side;   // changing sides mid-submission must have no effect
        assert(split.draws == (alt ? 20 : normal_draws));
        uint64_t delay = alt ? 250000 : 1000000;
        assert(split.ns == delay);
        if (!split.draws) continue;
        submissions = resets = part_start = 0;
        part_t0 = now;
        now += delay - 1;
        ex.recorded = 1;
        maybe_split(&ex);
        assert(!submissions && !resets);
        now++;
        ex.in_pass = 1;
        maybe_split(&ex);
        ex.in_pass = 0;
        ex.recorded = 0;
        maybe_split(&ex);
        assert(!submissions && !resets && split.ns == delay);
        ex.recorded = 1;
        maybe_split(&ex);
        assert(submissions == 1 && resets == 1 && part_start == 1);
        assert(split.draws == (alt && !first_only_test ? 20 : normal_draws));
        assert(split.ns == (first_only_test ? 1000000 : delay));
    }
}
