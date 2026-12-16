// Standalone Vulkan smoke test. Exercise the worker directly even on a single
// adapter, without relaxing production device selection or requiring game data.
#include <assert.h>
#include <stdarg.h>
#include <time.h>
#include <vulkan/vulkan.h>

static int force_timeout;
static VkResult test_wait(VkDevice d, uint32_t count, const VkFence *f, VkBool32 all, uint64_t timeout) {
    if (force_timeout) return VK_TIMEOUT;
    return vkWaitForFences(d, count, f, all, timeout);
}
#define vkWaitForFences test_wait
#include "../runtime/vk_astc.c"
#undef vkWaitForFences

void rt_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    vfprintf(stderr, fmt, args);
    va_end(args);
    fputc('\n', stderr);
}

uint64_t plat_now_ns(void) {
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (uint64_t)ts.tv_sec * 1000000000 + ts.tv_nsec;
}

int main(int argc, char **argv) {
    int require_pair = argc == 2 && !strcmp(argv[1], "--require-pair");
    if (argc != 1 && !require_pair) return 2;
    VkApplicationInfo app = {.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .apiVersion = VK_API_VERSION_1_1};
    VkInstanceCreateInfo ci = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    VkCtx renderer = {0};
    assert(vkCreateInstance(&ci, NULL, &renderer.instance) == VK_SUCCESS);
    uint32_t n = 16;
    VkPhysicalDevice devices[16];
    assert(vkEnumeratePhysicalDevices(renderer.instance, &n, devices) == VK_SUCCESS && n);
    renderer.phys = devices[0];
    // The integrated GPU can enumerate first on hybrid Windows machines.
    for (uint32_t i = 0; i < n; ++i) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(devices[i], &p);
        if (p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
            renderer.phys = devices[i];
            break;
        }
    }
    vkGetPhysicalDeviceProperties(renderer.phys, &renderer.props);
    printf("Test device: %s\n", renderer.props.deviceName);
    aux_init(&renderer);
    if (require_pair && !aux.ready) {
        vkDestroyInstance(renderer.instance, NULL);
        return 77;
    }
    if (n == 1 || renderer.props.deviceType != VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) assert(!aux.ready);
    if (!aux.ready && !aux_open(renderer.phys)) {
        vkDestroyInstance(renderer.instance, NULL);
        return 77;
    }
    assert(!vk_astc_aux_available(128, 128) && !vk_astc_aux_available(1025, 1024));
    assert(!vk_astc_aux_finish());
    static uint8_t raw[AUX_RAW], reference[AUX_RGBA];
    uint32_t seed = 12;
    for (size_t i = 0; i < sizeof raw; ++i) {
        seed = seed * 1664525u + 1013904223u;
        raw[i] = seed >> 24;
    }
    const unsigned cases[][4] = {{256,256,4,4}, {301,269,6,5}, {512,512,8,8}, {1024,1024,4,4}};
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; ++i) {
        unsigned w = cases[i][0], h = cases[i][1], bw = cases[i][2], bh = cases[i][3];
        for (unsigned s = 0; s < 2; ++s) {
            astc_decode_ldr(raw, w, h, bw, bh, s, reference);
            assert(vk_astc_aux_start(raw, w, h, bw, bh, s));
            assert(!vk_astc_aux_available(w, h));
            // Software Vulkan can compile the shader on first dispatch. It is
            // never selected in production. Test its output separately from timing.
            if (renderer.props.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU)
                assert(vkWaitForFences(aux.dev, 1, &aux.fence, VK_TRUE, 30000000000ull) == VK_SUCCESS);
            const void *pixels = vk_astc_aux_finish();
            assert(pixels && !memcmp(reference, pixels, (size_t)w * h * 4));
        }
    }
    assert(aux.calls == 8);
    force_timeout = 1;
    assert(vk_astc_aux_start(raw, 256, 256, 4, 4, 0));
    assert(!vk_astc_aux_finish() && !vk_astc_aux_available(256, 256));
    aux_release();
    assert(!vk_astc_aux_available(512, 512));
    vkDestroyInstance(renderer.instance, NULL);
    puts("ASTC worker matched all eight CPU reference decodes");
}
