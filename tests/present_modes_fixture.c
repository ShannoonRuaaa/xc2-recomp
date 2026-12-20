// Production mode picker with deterministic Vulkan enumeration results; no device/surface is created.
#include <stdarg.h>
#include <assert.h>
#include "../runtime/gfx_present.c"
static const char *scenario, *requested;
static unsigned count_calls, fill_calls;
const char *cfg_value(const char *name) { (void)name; return requested; }
void rt_log(const char *format, ...) { (void)format; }
VKAPI_ATTR VkResult VKAPI_CALL vkGetPhysicalDeviceSurfacePresentModesKHR(
    VkPhysicalDevice pd, VkSurfaceKHR surface, uint32_t *n, VkPresentModeKHR *m) {
    (void)pd; (void)surface;
    if (!m) {
        count_calls++;
        if (!strcmp(scenario, "count_error")) { *n = 999; return VK_ERROR_SURFACE_LOST_KHR; }
        *n = !strcmp(scenario, "large") ? 32 : !strcmp(scenario, "empty") ? 0 : 2;
        return VK_SUCCESS;
    }
    fill_calls++;
    if (!strcmp(scenario, "fill_error")) {
        // Even if an error leaves a plausible mode in the buffer, it is not valid enumeration data.
        if (*n) m[0] = VK_PRESENT_MODE_MAILBOX_KHR;
        *n = 1;
        return VK_ERROR_SURFACE_LOST_KHR;
    }
    uint32_t needed = !strcmp(scenario, "large") ? 32 : 2;
    uint32_t written = *n < needed ? *n : needed;
    for (uint32_t i = 0; i < written; i++) m[i] = VK_PRESENT_MODE_FIFO_KHR;
    if (written == needed && strcmp(scenario, "unsupported")) m[written - 1] = VK_PRESENT_MODE_MAILBOX_KHR;
    if (written == needed && !strcmp(scenario, "ready")) m[written - 1] = VK_PRESENT_MODE_IMMEDIATE_KHR;
    *n = written;
    if (!strcmp(scenario, "changing") && fill_calls == 1) return VK_INCOMPLETE;
    if (!strcmp(scenario, "unstable")) return VK_INCOMPLETE;
    return written < needed ? VK_INCOMPLETE : VK_SUCCESS;
}
static VkCtx device;
static int library, waits, faults;
static VkResult result;
VkCtx *vk_ctx(void) { return &device; }
int vk_fg_active(void) { return library; }
void vk_device_fault_report(VkResult error) { assert(error == VK_ERROR_DEVICE_LOST); ++faults; }
VKAPI_ATTR VkResult VKAPI_CALL vkWaitForFences(VkDevice dev, uint32_t n, const VkFence *fences,
                                               VkBool32 all, uint64_t timeout) {
    assert(dev == device.device && n == 1 && fences == &g_fence[1]);
    assert(all && timeout == 1000000000ull);
    ++waits;
    return result;
}

static void check_ready(void) {
    g_sc = (VkSwapchainKHR)(uintptr_t)1;
    g_started = g_flip_n = 1;
    g_ready_slot = 1;
    g_present_got = "immediate";
    wait_ready();
    g_present_ready = 1;
    scenario = "ready";
    requested = "immediate";
    publish_present_mode(VK_PRESENT_MODE_FIFO_KHR);
    assert(pick_present_mode(VK_NULL_HANDLE) == VK_PRESENT_MODE_IMMEDIATE_KHR);
    assert(!strcmp(gfx_window_present_mode(), "fifo"));
    wait_ready();
    g_present_got = "mailbox";
    wait_ready();
    g_present_got = "immediate";
    g_flip_n = 0;
    wait_ready();
    g_flip_n = 2;
    wait_ready();
    g_flip_n = 1;
    g_own = 1;
    wait_ready();
    g_own = 0;
    library = 1;
    wait_ready();
    assert(!waits);
    library = 0;
    wait_ready();
    assert(waits == 1 && !faults);
    result = VK_TIMEOUT;
    wait_ready();
    assert(waits == 2 && !faults && g_flip_n == 1);
    result = VK_ERROR_DEVICE_LOST;
    wait_ready();
    assert(waits == 3 && faults == 1);
}

int main(int argc, char **argv) {
    if (argc == 2 && !strcmp(argv[1], "ready")) {
        check_ready();
        return 0;
    }
    if (argc != 3) return 2;
    scenario = argv[1]; requested = argv[2];
    VkPresentModeKHR got = pick_present_mode(VK_NULL_HANDLE);
    assert(!*gfx_window_present_mode());
    publish_present_mode(got);
    printf("{\"mode\":%d,\"name\":\"%s\",\"counts\":%u,\"fills\":%u}\n",
           got, gfx_window_present_mode(), count_calls, fill_calls);
}
