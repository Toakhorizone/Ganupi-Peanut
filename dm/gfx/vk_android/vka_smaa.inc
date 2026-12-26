// GANUPI: SMAA 1x (Enhanced Subpixel Morphological Antialiasing, Jimenez et al., MIT: smaa/smaa.glsl), included by vka_present.c. DM_VK_SMAA=1 medium, 2 high, 3 ultra
// (live, 0 off; the launcher's Anti-aliasing setting) smooths the edges of the game's finished picture, its texts too, once for a game frame: before the upscaler, and with
// frame generation before the generated frames are made from it (vka_framegen.c). Three passes of the picture's own size (edges, weights, blending) write an image that
// stands for the window texture from there on. One set of images for all frames in flight: the queue runs the submissions in order, with a full barrier before each use.
// Anything missing: said once in the log, and the picture goes on as it is. Present thread only
#include "vka_present_smaa.h"
enum { SMAA_EDGE, SMAA_WEIGHTS, SMAA_BLEND, SMAA_PASSES, SMAA_SLOTS = 2 * NFRAME };   // sets: a slot per present in flight, then one per command buffer of the frame generation
typedef struct { VkImage img; VkDeviceMemory mem; VkImageView view; } smaa_img;
static struct { int state, preset; VkPipeline pipe[SMAA_PASSES]; VkPipelineLayout lay; VkDescriptorSetLayout dsl; VkDescriptorPool pool; VkDescriptorSet set[SMAA_SLOTS][SMAA_PASSES]; VkSampler samp;
                smaa_img area, search, edges, weights; VkBuffer tbuf; VkDeviceMemory tmem; int filled;   // filled: the lookup textures' copy is recorded
                vka_img *out; VkImageView out_view; } g_smaa;
static int smaa_wanted(void) { int m = VKA_ENV("DM_VK_SMAA", 0); return m < 0 ? 0 : m > 3 ? 3 : m; }
static VkResult smaa_mem(VkMemoryRequirements mr, VkMemoryPropertyFlags want, VkDeviceMemory *mem) {
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = vka_mem_type(mr.memoryTypeBits, want, 0)};
    return ai.memoryTypeIndex == UINT32_MAX ? VK_ERROR_OUT_OF_DEVICE_MEMORY : vk.vkAllocateMemory(V.dev, &ai, NULL, mem);
}
static VkResult smaa_image(uint32_t w, uint32_t h, VkFormat f, VkImageUsageFlags usage, VkImage *img, VkDeviceMemory *mem, VkImageView *view) {
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = f, .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = usage | VK_IMAGE_USAGE_SAMPLED_BIT};
    VkResult r = vk.vkCreateImage(V.dev, &ci, NULL, img);
    VkMemoryRequirements mr = {0}; if (!r) vk.vkGetImageMemoryRequirements(V.dev, *img, &mr);
    if (!r) r = smaa_mem(mr, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, mem);
    if (!r) r = vk.vkBindImageMemory(V.dev, *img, *mem, 0);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = *img, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = f, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    return r ? r : vk.vkCreateImageView(V.dev, &vi, NULL, view);
}
static void smaa_image_free(smaa_img *i) {
    if (i->view) vk.vkDestroyImageView(V.dev, i->view, NULL);
    if (i->img) vk.vkDestroyImage(V.dev, i->img, NULL);
    if (i->mem) vk.vkFreeMemory(V.dev, i->mem, NULL);
    *i = (smaa_img){0};
}
// The picture-sized images, once no submission reads them (a new size, or SMAA switched off)
static void smaa_free(void) {
    if (!g_smaa.out && !g_smaa.edges.img) return;
    vka_queue_idle();
    if (g_smaa.out_view) vk.vkDestroyImageView(V.dev, g_smaa.out_view, NULL);
    if (g_smaa.out) vka_tex_drop(g_smaa.out);   // (destroyed with the present's last hold)
    g_smaa.out = NULL; g_smaa.out_view = VK_NULL_HANDLE;
    smaa_image_free(&g_smaa.edges); smaa_image_free(&g_smaa.weights);
}
static int smaa_size(uint32_t w, uint32_t h) {
    if (g_smaa.out && g_smaa.out->w == w && g_smaa.out->h == h) return 1;
    smaa_free();
    vka_img *im = calloc(1, sizeof *im); if (!im) return 0;   // a vka_img, so that the present and the frame generation read it as they read the window texture
    im->serial = 0xF6000010ull; im->refs = 1; im->inited = 1; im->gpu_owned = 1;
    im->f = (vka_fmt){VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, 0, 0, 4, 1, 1};
    im->d.target = NVN_TEXTURE_TARGET_2D; im->d.width = (int)w; im->d.height = (int)h;
    im->usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    im->aspect = VK_IMAGE_ASPECT_COLOR_BIT; im->w = w; im->h = h; im->depth = im->layers = im->levels = im->samples = 1;
    g_smaa.out = im;
    VkResult r = smaa_image(w, h, im->f.vk, im->usage, &im->img, &im->m.dm, &g_smaa.out_view);
    if (!r) r = smaa_image(w, h, VK_FORMAT_R8G8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &g_smaa.edges.img, &g_smaa.edges.mem, &g_smaa.edges.view);
    if (!r) r = smaa_image(w, h, VK_FORMAT_R8G8B8A8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT, &g_smaa.weights.img, &g_smaa.weights.mem, &g_smaa.weights.view);
    if (r) { VRED("SMAA: images of %ux%u: %d; the picture stays as it is", w, h, r); smaa_free(); g_smaa.state = -1; return 0; }
    VLOG("SMAA images: %ux%u", w, h);
    return 1;
}
static int smaa_ready(int preset) {
    if (g_smaa.state < 0) return 0;
    if (g_smaa.state && g_smaa.preset == preset) return 1;
    VkResult r = VK_SUCCESS;
    if (!g_smaa.state) {
        if (!rk_load()) { g_smaa.state = -1; return 0; }
        VkDescriptorSetLayoutBinding b[3]; for (uint32_t i = 0; i < 3; i++) b[i] = (VkDescriptorSetLayoutBinding){i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
        enum { N = SMAA_SLOTS * SMAA_PASSES };
        VkDescriptorSetLayoutCreateInfo dl = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 3, .pBindings = b};
        VkPushConstantRange pc = {VK_SHADER_STAGE_FRAGMENT_BIT, 0, 12 * sizeof(float)};
        VkDescriptorPoolSize ps = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 * N};
        VkDescriptorPoolCreateInfo pi = {VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .maxSets = N, .poolSizeCount = 1, .pPoolSizes = &ps};
        VkSamplerCreateInfo si = {VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_LINEAR, .minFilter = VK_FILTER_LINEAR, .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                  .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .maxLod = 0.25f};
        r = vk.vkCreateDescriptorSetLayout(V.dev, &dl, NULL, &g_smaa.dsl);
        VkPipelineLayoutCreateInfo li = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &g_smaa.dsl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pc};
        if (!r) r = rk.vkCreatePipelineLayout(V.dev, &li, NULL, &g_smaa.lay);
        if (!r) r = vk.vkCreateDescriptorPool(V.dev, &pi, NULL, &g_smaa.pool);
        VkDescriptorSetLayout dsls[N]; for (int i = 0; i < N; i++) dsls[i] = g_smaa.dsl;
        VkDescriptorSetAllocateInfo ai = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = g_smaa.pool, .descriptorSetCount = N, .pSetLayouts = dsls};
        if (!r) r = vk.vkAllocateDescriptorSets(V.dev, &ai, g_smaa.set[0]);
        if (!r) r = vk.vkCreateSampler(V.dev, &si, NULL, &g_smaa.samp);
        // the lookup textures: their bytes in a buffer that stays (180 KB), copied by the first command buffer that uses them (vka_smaa)
        VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = sizeof vka_smaa_area + sizeof vka_smaa_search, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT, .sharingMode = VK_SHARING_MODE_EXCLUSIVE};
        if (!r) r = vk.vkCreateBuffer(V.dev, &bi, NULL, &g_smaa.tbuf);
        VkMemoryRequirements mr = {0}; if (!r) vk.vkGetBufferMemoryRequirements(V.dev, g_smaa.tbuf, &mr);
        if (!r) r = smaa_mem(mr, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &g_smaa.tmem);
        if (!r) r = vk.vkBindBufferMemory(V.dev, g_smaa.tbuf, g_smaa.tmem, 0);
        uint8_t *map = NULL;
        if (!r) r = vk.vkMapMemory(V.dev, g_smaa.tmem, 0, VK_WHOLE_SIZE, 0, (void **)&map);
        if (!r) { memcpy(map, vka_smaa_area, sizeof vka_smaa_area); memcpy(map + sizeof vka_smaa_area, vka_smaa_search, sizeof vka_smaa_search); vk.vkUnmapMemory(V.dev, g_smaa.tmem); }
        if (!r) r = smaa_image(160, 560, VK_FORMAT_R8G8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT, &g_smaa.area.img, &g_smaa.area.mem, &g_smaa.area.view);
        if (!r) r = smaa_image(64, 16, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT, &g_smaa.search.img, &g_smaa.search.mem, &g_smaa.search.view);
        if (!r && !((g_smaa.pipe[SMAA_EDGE] = fsr_pipe_lay(vka_smaa_edge_frag, sizeof vka_smaa_edge_frag, VK_FORMAT_R8G8_UNORM, g_smaa.lay, "SMAA edges"))
                    && (g_smaa.pipe[SMAA_BLEND] = fsr_pipe_lay(vka_smaa_blend_frag, sizeof vka_smaa_blend_frag, VK_FORMAT_R8G8B8A8_UNORM, g_smaa.lay, "SMAA blending")))) r = VK_ERROR_INITIALIZATION_FAILED;
    } else { vka_queue_idle(); rk.vkDestroyPipeline(V.dev, g_smaa.pipe[SMAA_WEIGHTS], NULL); g_smaa.pipe[SMAA_WEIGHTS] = VK_NULL_HANDLE; }   // another quality, live
    static const struct { const uint32_t *code; size_t size; const char *name; } q[3] = {{vka_smaa_weights_medium_frag, sizeof vka_smaa_weights_medium_frag, "medium"},
        {vka_smaa_weights_high_frag, sizeof vka_smaa_weights_high_frag, "high"}, {vka_smaa_weights_ultra_frag, sizeof vka_smaa_weights_ultra_frag, "ultra"}};
    if (!r && !(g_smaa.pipe[SMAA_WEIGHTS] = fsr_pipe_lay(q[preset - 1].code, q[preset - 1].size, VK_FORMAT_R8G8B8A8_UNORM, g_smaa.lay, "SMAA weights"))) r = VK_ERROR_INITIALIZATION_FAILED;
    if (r) { VRED("SMAA cannot be set up: %d; the picture stays as it is", r); g_smaa.state = -1; return 0; }
    g_smaa.state = 1; g_smaa.preset = preset;
    VLOG("SMAA 1x on, quality %s (MIT)", q[preset - 1].name);
    return 1;
}
// The passes for the crop [cx, cx + cw) x [cy, cy + ch) of im, read in the format fmt, recorded into cb (slot: which of the sets no submission reads now). The image that
// stands for the crop (kept by this file; its holder's submissions are waited for before it goes), or NULL: nothing recorded, the caller goes on with im
vka_img *vka_smaa(VkCommandBuffer cb, unsigned slot, vka_img *im, VkFormat fmt, int cx, int cy, int cw, int ch) {
    int preset = smaa_wanted();
    if (!preset) { smaa_free(); return NULL; }
    if (!im || !im->inited || im->aspect != VK_IMAGE_ASPECT_COLOR_BIT || im->f.kind || im->samples != 1 || !(im->usage & VK_IMAGE_USAGE_SAMPLED_BIT) || cw < 16 || ch < 16) return NULL;
    static VkFormat last; static VkFormatProperties fp;   // the blending pass mixes two pixels with one bilinear sample
    if (last != im->f.vk) { vk.vkGetPhysicalDeviceFormatProperties(V.pd, im->f.vk, &fp); last = im->f.vk; }
    if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) { VRED_ONCE("SMAA: window texture serial %llu (VkFormat %d) has no linear filter: left as it is", (unsigned long long)im->serial, im->f.vk); return NULL; }
    VkImageView src = vka_view(im, fmt, VK_IMAGE_VIEW_TYPE_2D, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1, NULL);
    if (!src || !smaa_ready(preset) || !smaa_size((uint32_t)cw, (uint32_t)ch)) return NULL;
    if (!g_smaa.filled) {
        g_smaa.filled = 1;
        const struct { VkImage img; uint32_t w, h; VkDeviceSize at; } t[2] = {{g_smaa.area.img, 160, 560, 0}, {g_smaa.search.img, 64, 16, sizeof vka_smaa_area}};
        for (int i = 0; i < 2; i++) {
            vka_img_barrier(cb, t[i].img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);
            VkBufferImageCopy c = {t[i].at, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {t[i].w, t[i].h, 1}};
            vk.vkCmdCopyBufferToImage(cb, g_smaa.tbuf, t[i].img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
            vka_img_barrier(cb, t[i].img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
        }
    }
    const VkImageLayout ro = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    VkDescriptorImageInfo win = {g_smaa.samp, src, VK_IMAGE_LAYOUT_GENERAL}, ed = {g_smaa.samp, g_smaa.edges.view, ro}, we = {g_smaa.samp, g_smaa.weights.view, ro},
                          ar = {g_smaa.samp, g_smaa.area.view, ro}, se = {g_smaa.samp, g_smaa.search.view, ro};
    VkDescriptorSet *set = g_smaa.set[slot % SMAA_SLOTS];
    const struct { int pass; uint32_t bind; const VkDescriptorImageInfo *ii; } wr[6] = {{SMAA_EDGE, 0, &win}, {SMAA_WEIGHTS, 0, &ed}, {SMAA_WEIGHTS, 1, &ar}, {SMAA_WEIGHTS, 2, &se}, {SMAA_BLEND, 0, &win}, {SMAA_BLEND, 1, &we}};
    VkWriteDescriptorSet w[6];
    for (int i = 0; i < 6; i++) w[i] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = set[wr[i].pass], .dstBinding = wr[i].bind, .descriptorCount = 1,
                                                              .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = wr[i].ii};
    vk.vkUpdateDescriptorSets(V.dev, 6, w, 0, NULL);
    vka_barrier(cb);   // the replay's writes to the window texture, and the last frame's reads of the images here (earlier submissions, in submission order)
    float tw = (float)im->w, th = (float)im->h, pw = (float)cw, ph = (float)ch;
    float win_pc[12] = {1 / tw, 1 / th, tw, th, 1 / pw, 1 / ph, pw, ph, (float)cx, (float)cy, preset == 3 ? 0.05f : 0.1f, 0},   // smaa.glsl's thresholds of the three presets
          own_pc[12] = {1 / pw, 1 / ph, pw, ph, 1 / pw, 1 / ph, pw, ph, 0, 0, 0, 0};
    uint32_t uw = (uint32_t)cw, uh = (uint32_t)ch;
    pass_draw(cb, g_smaa.edges.img, g_smaa.edges.view, uw, uh, ro, g_smaa.pipe[SMAA_EDGE], g_smaa.lay, set[SMAA_EDGE], win_pc, sizeof win_pc);
    pass_draw(cb, g_smaa.weights.img, g_smaa.weights.view, uw, uh, ro, g_smaa.pipe[SMAA_WEIGHTS], g_smaa.lay, set[SMAA_WEIGHTS], own_pc, sizeof own_pc);
    pass_draw(cb, g_smaa.out->img, g_smaa.out_view, uw, uh, VK_IMAGE_LAYOUT_GENERAL, g_smaa.pipe[SMAA_BLEND], g_smaa.lay, set[SMAA_BLEND], win_pc, sizeof win_pc);
    return g_smaa.out;
}
