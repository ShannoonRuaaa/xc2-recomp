// Linux cgroup v2 memory policy. Keep physical RAM telemetry separate from the
// space left before the kernel throttles allocations (high) or enforces max.
#pragma once
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t limit, room;   // bytes; UINT64_MAX when no finite constraint is visible
} CgroupRam;

static uint64_t cgroup_bytes(char *path, size_t n, const char *name) {
    int len = snprintf(path + n, PATH_MAX - n, "/%s", name);
    FILE *f = len > 0 && (size_t)len < PATH_MAX - n ? fopen(path, "re") : NULL;
    path[n] = 0;
    if (!f) return UINT64_MAX;
    char line[64];
    int ok = fgets(line, sizeof line, f) != NULL;
    fclose(f);
    if (!ok || line[0] < '0' || line[0] > '9') return UINT64_MAX;   // includes "max"
    errno = 0;
    char *end;
    unsigned long long value = strtoull(line, &end, 10);
    if (errno || (*end && strcmp(end, "\n"))) return UINT64_MAX;
    return value;
}

// The root and membership file are parameters so tests need no delegated
// controller. A cgroup namespace can hide parents above the visible root.
static CgroupRam cgroup_ram(const char *root, const char *membership, int want_room) {
    CgroupRam result = {UINT64_MAX, UINT64_MAX};
    FILE *f = fopen(membership, "re");
    if (!f) return result;
    char *line = NULL;
    size_t len = 0;
    while (getline(&line, &len, f) >= 0) {
        if (strncmp(line, "0::/", 4)) continue;
        char *group = line + 3;
        group[strcspn(group, "\n")] = 0;
        // A process outside the visible namespace can have a /../ path.
        if (strstr(group, "/../") || !strcmp(strrchr(group, '/'), "/..")) break;
        char path[PATH_MAX];
        int written = snprintf(path, sizeof path, "%s%s", root, group);
        if (written < 0 || (size_t)written >= sizeof path) break;
        size_t base = strlen(root), n = (size_t)written;
        if (path[n - 1] == '/') path[--n] = 0;
        for (;;) {
            uint64_t limit = cgroup_bytes(path, n, "memory.max");
            uint64_t high = cgroup_bytes(path, n, "memory.high");
            if (high < limit) limit = high;
            if (limit < result.limit) result.limit = limit;
            if (want_room && limit != UINT64_MAX) {
                // Each ancestor's charge includes its other children. Compute
                // room at that level before comparing it with the leaf.
                uint64_t used = cgroup_bytes(path, n, "memory.current");
                if (used != UINT64_MAX) {
                    uint64_t room = used < limit ? limit - used : 0;
                    if (room < result.room) result.room = room;
                }
            }
            if (n <= base) break;
            n = (size_t)(strrchr(path, '/') - path);
            path[n] = 0;
        }
        break;
    }
    free(line);
    fclose(f);
    return result;
}
