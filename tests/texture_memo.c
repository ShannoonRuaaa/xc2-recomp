// Build like shader_memo.c with function/data sections and linker garbage collection.
#include <assert.h>
#include "../runtime/vk_exec_draw.c"

static uint32_t slots = 7, epoch = 4, samplers = 9;
uint32_t vk_texture_slots_gen(void) { return slots; }
uint32_t vk_texture_epoch(void) { return epoch; }
uint32_t vk_sampler_gen(void) { return samplers; }

int main(void) {
    static VkExec ex;
    const uint64_t h = 0x23456789;
    GfxShaderRes r = {.type = 3};
    VkDescriptorImageInfo out = {0};
    typeof(TD[0]) *m = td_entry(h);
    assert(!td_fast(&ex, &r, h, &out));
    *m = (typeof(*m)){.h = h, .valid = 1, .type = r.type, .epoch = epoch, .gen = slots, .sgen = samplers,
                      .image = (VkImage)(uintptr_t)1, .out = {.sampler = (VkSampler)(uintptr_t)2,
                                                             .imageView = (VkImageView)(uintptr_t)3}};
    assert(td_fast(&ex, &r, h, &out));
    assert(out.sampler == m->out.sampler && out.imageView == m->out.imageView);
    assert(out.imageLayout == VK_IMAGE_LAYOUT_GENERAL);
    ex.nfbl = 1;
    ex.fbl_img[0] = m->image;
    assert(td_fast(&ex, &r, h, &out) && out.imageLayout == VK_IMAGE_LAYOUT_ATTACHMENT_FEEDBACK_LOOP_OPTIMAL_EXT);
    ex.nfbl = 0;
    assert(td_fast(&ex, &r, h, &out) && out.imageLayout == VK_IMAGE_LAYOUT_GENERAL);
    assert(!td_fast(&ex, &r, 0, &out));
    ex.nsnap = 1;
    assert(!td_fast(&ex, &r, h, &out));
    ex.nsnap = 0;
    r.type |= 0x400;
    assert(!td_fast(&ex, &r, h, &out));
    r.type = 3;
    r.separate = 1;
    assert(!td_fast(&ex, &r, h, &out));
    r.separate = 0;
    ++slots;
    assert(!td_fast(&ex, &r, h, &out));
    m->gen = slots;
    ++samplers;
    assert(!td_fast(&ex, &r, h, &out));
    m->sgen = samplers;
    ++epoch;
    assert(!td_fast(&ex, &r, h, &out));
    m->epoch = epoch;
    assert(td_fast(&ex, &r, h, &out));
    ++m->h;   // another handle occupying the same table entry
    assert(!td_fast(&ex, &r, h, &out));
}
