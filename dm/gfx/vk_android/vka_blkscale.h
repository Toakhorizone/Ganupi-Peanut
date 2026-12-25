// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// GANUPI: texture copies between two rectangles of different sizes in ASTC or in BC6H (vka_exec.c copy_t2t). Vulkan has none: a compressed format is no blit destination, and such a
// copy was refused, so the destination kept what its memory held: zeros, black in BC6H and magenta, the error colour, in ASTC. Mario Kart World copies single textures into arrays
// (the boards along its tracks and roads), every level into the level of the same number, and fills its 8192x8192 terrain arrays from one 256x256 texture; in the files of a Switch 1
// port, whose textures are 2 to 4 times smaller than the arrays the game makes for them, each of those copies is a scaled one.
//
// Whole level to whole level (what the game does): the source's level is chosen again by its size, the largest one that is no larger than the destination's (or the next larger one
// when all are larger). Levels of one size are then copied as they are. What stays scaled is sampled and packed into blocks by a compute shader
// (blkscale/blk_scale.comp), into a buffer of its own, and copied from there. Checked against Apple's decoders, ASTC at eight block sizes (peanuts-docs/reference/rendering.md).
#include "vka_blkscale_spv.h"

static int blk_fmt(VkFormat f) { return f >= VK_FORMAT_ASTC_4x4_UNORM_BLOCK && f <= VK_FORMAT_ASTC_12x12_SRGB_BLOCK ? 1 : f == VK_FORMAT_BC6H_UFLOAT_BLOCK ? 2 : 0; }

// The source level to read for a destination level of dw x dh, from level l of a source of sw x sh texels (its level 0) and n levels, none below lo complete
static uint32_t blk_scale_level(uint32_t sw, uint32_t sh, uint32_t n, uint32_t lo, uint32_t l, uint32_t dw, uint32_t dh) {
#define LV_(v, k) ((v) >> (k) ? (v) >> (k) : 1)
    while (l > lo && LV_(sw, l - 1) <= dw && LV_(sh, l - 1) <= dh) l--;
    while (l + 1 < n && (LV_(sw, l) > dw || LV_(sh, l) > dh) && LV_(sw, l + 1) >= dw && LV_(sh, l + 1) >= dh) l++;
#undef LV_
    return l;
}

enum { BLK_SCALE_BLOCKS = 1 << 16 };   // blocks a pass: 1 MiB, one buffer for every pass (they are ordered by the replay's barriers)
static struct { int state; VkDescriptorSetLayout dsl; VkPipelineLayout lay; VkPipeline p; VkSampler smp; VkBuffer buf; VkDeviceMemory mem; } g_bs;

static int blk_scale_ready(void) {
    if (g_bs.state) return g_bs.state > 0;
    g_bs.state = -1;
    if (!V.push_desc) { VRED("scaled block copy: no push descriptors: not done"); return 0; }
    VkDescriptorSetLayoutBinding b[2] = {{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}, {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL}};
    VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR, .bindingCount = 2, .pBindings = b};
    VkPushConstantRange pc = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 44};
    VkResult r = vk.vkCreateDescriptorSetLayout(V.dev, &dl, NULL, &g_bs.dsl);
    VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &g_bs.dsl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc};
    if (!r) r = vk.vkCreatePipelineLayout(V.dev, &li, NULL, &g_bs.lay);
    VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR, .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                              .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE};
    if (!r) r = vk.vkCreateSampler(V.dev, &si, NULL, &g_bs.smp);
    VkShaderModuleCreateInfo mi = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = sizeof vka_blk_scale, .pCode = vka_blk_scale}; VkShaderModule m = VK_NULL_HANDLE;
    if (!r) r = vk.vkCreateShaderModule(V.dev, &mi, NULL, &m);
    VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = m, .pName = "main"}, .layout = g_bs.lay};
    if (!r) r = vk.vkCreateComputePipelines(V.dev, VK_NULL_HANDLE, 1, &ci, NULL, &g_bs.p);
    if (m) vk.vkDestroyShaderModule(V.dev, m, NULL);
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = 16 * (VkDeviceSize)BLK_SCALE_BLOCKS, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
    if (!r) r = vk.vkCreateBuffer(V.dev, &bi, NULL, &g_bs.buf);
    VkMemoryRequirements mr = {0}; if (!r) vk.vkGetBufferMemoryRequirements(V.dev, g_bs.buf, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = r ? 0 : vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0)};
    if (!r && ai.memoryTypeIndex == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &g_bs.mem);
    if (!r) r = vk.vkBindBufferMemory(V.dev, g_bs.buf, g_bs.mem, 0);
    if (r) { VRED("scaled block copy: pipeline or buffer %d: not done", r); return 0; }
    g_bs.state = 1; return 1;
}

// The copy c of nz layers between images s (level sl) and d (level dl), formats sf and df (the textures'; both ASTC or both BC6H), as far as copy_t2t's plain copy did not take it. bw, bh: the
// destination's block size. Returns 1 when it is recorded, 0 when it is none of these (mirrored, part of a block, no sampled source, one image)
static int t2t_blocks(const p_copy_t2t *c, vka_img *s, vka_img *d, uint32_t sl, uint32_t dl, uint32_t slayer, uint32_t dlayer, uint32_t nz, VkFormat sf, VkFormat df, uint32_t bw, uint32_t bh) {
    if (!blk_fmt(df) || blk_fmt(sf) != blk_fmt(df) || s->depth > 1 || d->depth > 1 || s->samples > 1 || d->samples > 1 || s->img == d->img || !(s->usage & VK_IMAGE_USAGE_SAMPLED_BIT)
        || (c->flags & (NVN_COPY_FLAGS_MIRROR_X_BIT | NVN_COPY_FLAGS_MIRROR_Y_BIT | NVN_COPY_FLAGS_MIRROR_Z_BIT))) return 0;
    uint32_t sw, sh, dw, dh; level_size(s, sl, &sw, &sh); level_size(d, dl, &dw, &dh);
    int64_t rx = c->sr.xoffset, ry = c->sr.yoffset, rw = c->sr.width, rh = c->sr.height, qx = c->dr.xoffset, qy = c->dr.yoffset, qw = c->dr.width, qh = c->dr.height;
    if (rx < 0 || ry < 0 || qx < 0 || qy < 0 || rw <= 0 || rh <= 0 || qw <= 0 || qh <= 0 || qx >= dw || qy >= dh || qx % bw || qy % bh) return 0;
    if (!rx && !ry && !qx && !qy && rw >= sw && rh >= sh && qw >= dw && qh >= dh) {
        sl = blk_scale_level(s->w, s->h, s->levels, s->vtrack ? s->vmin : 0, sl, dw, dh);
        level_size(s, sl, &sw, &sh); rw = sw; rh = sh; qw = dw; qh = dh;
        if (sw == dw && sh == dh && s->f.vk == d->f.vk) {
            VkImageCopy r = {{VK_IMAGE_ASPECT_COLOR_BIT, sl, slayer, nz}, {0, 0, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, dl, dlayer, nz}, {0, 0, 0}, {dw, dh, 1}};
            vk.vkCmdCopyImage(g_cb, s->img, VK_IMAGE_LAYOUT_GENERAL, d->img, VK_IMAGE_LAYOUT_GENERAL, 1, &r);
            return 1;
        }
    }
    float du = (float)rw / qw / sw, dv = (float)rh / qh / sh;   // a destination texel's step in the source's coordinates
    if (qw > dw - qx) qw = dw - qx;
    if (qh > dh - qy) qh = dh - qy;
    if ((qw % bw && qx + qw != dw) || (qh % bh && qy + qh != dh) || !blk_scale_ready()) return 0;
    uint32_t bx = (uint32_t)(qw + bw - 1) / bw, by = (uint32_t)(qh + bh - 1) / bh, step = BLK_SCALE_BLOCKS / bx;
    if (!step) return 0;
    VkFormat vf = blk_fmt(sf) != 1 || !((sf - VK_FORMAT_ASTC_4x4_UNORM_BLOCK) & 1) ? sf : (VkFormat)(sf - 1);   // the bytes as they are stored: an sRGB source is not decoded, as a block copy keeps them
    for (uint32_t z = 0; z < nz; z++) {
        VkImageView v = vka_view(s, vf, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, sl, 1, slayer + z, 1, NULL);
        if (!v) return 0;
        for (uint32_t y = 0; y < by; y += step) {
            uint32_t n = by - y < step ? by - y : step;
            struct { float uv0[2], duv[2]; uint32_t blocks[2], first[2], bw, bh, bc6h; } pc = {{(float)rx / sw, (float)ry / sh}, {du, dv}, {bx, n}, {0, y}, bw, bh, blk_fmt(df) == 2};
            VkDescriptorImageInfo ii = {g_bs.smp, v, VK_IMAGE_LAYOUT_GENERAL}; VkDescriptorBufferInfo bi = {g_bs.buf, 0, VK_WHOLE_SIZE};
            VkWriteDescriptorSet wr[2] = {{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 0, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &ii},
                                          {VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = 1, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .pBufferInfo = &bi}};
            vka_barrier(g_cb);
            vk.vkCmdBindPipeline(g_cb, VK_PIPELINE_BIND_POINT_COMPUTE, g_bs.p);
            vk.vkCmdPushDescriptorSetKHR(g_cb, VK_PIPELINE_BIND_POINT_COMPUTE, g_bs.lay, 0, 2, wr);
            vk.vkCmdPushConstants(g_cb, g_bs.lay, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof pc, &pc);
            vk.vkCmdDispatch(g_cb, (bx + 7) / 8, (n + 7) / 8, 1);
            vka_barrier(g_cb);
            uint32_t ty = y * bh, th = (uint32_t)qh - ty < n * bh ? (uint32_t)qh - ty : n * bh;
            VkBufferImageCopy cp = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, dl, dlayer + z, 1}, {(int)qx, (int)(qy + ty), 0}, {(uint32_t)qw, th, 1}};
            vk.vkCmdCopyBufferToImage(g_cb, g_bs.buf, d->img, VK_IMAGE_LAYOUT_GENERAL, 1, &cp);
        }
    }
    vka_dyn_invalidate();   // its pipeline and descriptors replaced the dispatches'
    static _Atomic uint64_t copies, blocks; uint64_t k = atomic_fetch_add(&copies, 1) + 1, m = atomic_fetch_add(&blocks, (uint64_t)bx * by * nz) + (uint64_t)bx * by * nz;
    if (!(k & (k - 1))) VLOG("scaled block copy %llu (%.1f M blocks so far): serial %llu level %u (%ux%u) → serial %llu level %u (%ux%u) layer %u, VkFormat %d: sampled and packed again (vka_blkscale.h)",
        (unsigned long long)k, m / 1e6, (unsigned long long)s->serial, sl, sw, sh, (unsigned long long)d->serial, dl, dw, dh, dlayer, df);
    return 1;
}
