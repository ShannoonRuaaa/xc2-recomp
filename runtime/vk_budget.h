#pragma once
#include "nvn_api.h"
#include "vk.h"
#include "platform/platform.h"

// Advisory only. Avoid underflow under pressure and retain normal Vulkan policy
// if the OS has no reading. Never deny a required game allocation.
static inline int vk_ram_fits(uint64_t available, uint64_t reserve, uint64_t bytes) {
    return !reserve || available == UINT64_MAX || (available >= reserve && bytes <= available - reserve);
}

// A diagnostic ceiling on allocation decisions only. Never inflate the measured budget,
// manufacture a missing measurement, or change the telemetry shown to the player.
static inline uint64_t vk_policy_budget(const VkCtx *c, uint64_t measured) {
    if (!c->budget_cap || measured <= c->budget_cap) return measured;
    if (c->budget_frames && __atomic_load_n(&gfx_counters.frames, __ATOMIC_RELAXED) >= c->budget_frames)
        return measured;
    return c->budget_cap;
}

// Mirror creation leaves one eighth of the effective budget unused.
static inline int vk_mirror_over_budget(uint64_t used, uint64_t bytes, uint64_t budget) {
    uint64_t room = budget - budget / 8;
    return used > room || bytes > room - used;
}

// Accept only unsigned decimal input. Never turn a mistyped duration into a permanent cap.
static inline int vk_budget_number(const char *text, uint32_t *out) {
    uint32_t v = 0;
    for (const char *p = text; p && *p; ++p) {
        unsigned d = (unsigned)(*p - '0');
        if (d > 9 || v > (UINT32_MAX - d) / 10) return 0;
        v = v * 10 + d;
    }
    *out = v;
    return 1;
}
