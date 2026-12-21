// Linux: run from an empty temporary directory. No cgroup writes or privileges.
#define _GNU_SOURCE
#include <assert.h>
#include <sys/stat.h>
#include "../runtime/platform/cgroup_memory.h"

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}

static void check(uint64_t limit, uint64_t room) {
    CgroupRam capacity = cgroup_ram("tree", "membership", 0);
    assert(capacity.limit == limit && capacity.room == UINT64_MAX);
    CgroupRam sample = cgroup_ram("tree", "membership", 1);
    assert(sample.limit == limit && sample.room == room);
}

int main(void) {
    const uint64_t gib = 1ull << 30;
    assert(!mkdir("tree", 0700));
    assert(!mkdir("tree/session", 0700));
    assert(!mkdir("tree/session/game", 0700));
    check(UINT64_MAX, UINT64_MAX);
    put("membership", "2:memory:/legacy\n");
    check(UINT64_MAX, UINT64_MAX);
    put("membership", "2:cpu:/legacy\n0::/session/game\n");
    put("tree/session/game/memory.max", "max\n");
    put("tree/session/game/memory.high", "max\n");
    check(UINT64_MAX, UINT64_MAX);
    put("tree/session/memory.max", "4294967296\n");
    check(4 * gib, UINT64_MAX);
    put("tree/session/memory.current", "3221225472\n");
    check(4 * gib, gib);
    // A smaller child limit need not be the tightest remaining margin.
    put("tree/session/game/memory.high", "2147483648\n");
    put("tree/session/game/memory.current", "0\n");
    check(2 * gib, gib);
    put("tree/session/game/memory.max", "1073741824\n");
    put("tree/session/game/memory.current", "2147483648\n");
    check(gib, 0);
    put("tree/session/game/memory.max", "18446744073709551616\n");
    put("tree/session/game/memory.current", "5 trailing\n");
    put("tree/session/game/memory.high", "-1\n");
    check(4 * gib, gib);
    put("tree/memory.high", "0\n");
    put("tree/memory.current", "0\n");
    check(0, 0);
    put("membership", "0::/\n");
    check(0, 0);
    put("membership", "0::/../outside\n");
    check(UINT64_MAX, UINT64_MAX);
    put("membership", "0::/session/..\n");
    check(UINT64_MAX, UINT64_MAX);
    puts("Linux cgroup memory policy passed");
}
