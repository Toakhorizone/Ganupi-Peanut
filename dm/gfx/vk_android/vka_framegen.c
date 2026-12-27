// Frame generation in the present (Lossless Scaling's LSFG, ported from Eden in dm/gfx/vk_android/lsfg, GPL-3.0-or-later): the present thread hands each game frame here
// before it presents it (vka_fg_frame, one call in vka_present.c present_main). The frame's picture (the window texture's crop) is copied into the chain's input, the shared
// passes run, and the generated frames between the previous game frame and this one are written to images of their own, which the present shows before the game frame,
// each held for an equal share of the game's measured frame interval (display timing). The work is one command buffer per game frame on the replay's queue: it waits for the
// frame's own timeline value as the present does, and the presents after it read the outputs in queue order behind a full barrier. Off by default; the user's own
// Lossless.dll (the launcher finds it and passes DM_LSFG_DLL) is read once. Without NX_LSFG (a build without the GPL folder) every call reports "not in this build".
// Settings: DM_LSFG=1, DM_LSFG_MULT=2..4, DM_LSFG_TARGET=0|fps, DM_LSFG_FLOW=0 (auto: the optical flow at the game's own resolution) or 25..100 (%), changed while running by
// nxhost_framegen_set (the launcher's in-game settings)
#if defined(__ANDROID__)
#include "vka.h"
#include "vk_android.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#ifdef NX_LSFG
#include "lsfg/lsfg.h"
#include "vka_fg_qcom.h"   // GANUPI: Snapdragon frame generation
#include "vka_fg_pace.h"   // PEANUTS(upstream-candidate): closed-loop pacing math
#endif

static _Atomic int g_on = -1, g_mult = 2, g_target, g_flow = 75, g_state;   // g_state: 0 off, 1 generating, 2 on and not generating, -1 unavailable
static char g_reason[256] = "off";
static pthread_mutex_t g_rmu = PTHREAD_MUTEX_INITIALIZER;
static void reason(const char *fmt, const char *a) { pthread_mutex_lock(&g_rmu); snprintf(g_reason, sizeof g_reason, fmt, a); pthread_mutex_unlock(&g_rmu); }

static void settings_init(void) {
    int exp = -1;
    if (atomic_load(&g_on) != -1) return;
    const char *e;
    if ((e = getenv("DM_LSFG_MULT"))) atomic_store(&g_mult, atoi(e));
    if ((e = getenv("DM_LSFG_TARGET"))) atomic_store(&g_target, atoi(e));
    if ((e = getenv("DM_LSFG_FLOW"))) atomic_store(&g_flow, atoi(e));
    e = getenv("DM_LSFG");
    atomic_compare_exchange_strong(&g_on, &exp, e && atoi(e) ? 1 : 0);
}

// GANUPI: DM_FG_ENGINE=0 (default) LSFG, the user's own Lossless.dll; 1 Snapdragon frame generation (vka_fg_qcom.c), no file needed, a Snapdragon 8 Elite Gen 5 only.
// Changed while running by nxhost_framegen_engine (the in-game settings) and DM_CTL. Everything else, DM_LSFG* too, is the same for both
static _Atomic int g_engine = -1;
static int engine_now(void) { int e = atomic_load(&g_engine); if (e < 0) { const char *s = getenv("DM_FG_ENGINE"); e = s && atoi(s) == 1; atomic_store(&g_engine, e); } return e; }
void nxhost_framegen_engine(int engine) { if (atomic_exchange(&g_engine, engine == 1) != (engine == 1)) VLOG("frame generation: made by %s", engine == 1 ? "Snapdragon's motion engine" : "LSFG"); }

// PEANUTS: let window display policy observe initialized requested FG state independently of rendering warm-up.
int nxhost_framegen_enabled(void) { settings_init(); return atomic_load(&g_on) > 0; }

void nxhost_framegen_set(int on, int multiplier, int target_rate, int flow_pct) {
    atomic_store(&g_mult, multiplier < 2 ? 2 : multiplier > 4 ? 4 : multiplier);
    atomic_store(&g_target, target_rate < 0 ? 0 : target_rate);
    atomic_store(&g_flow, flow_pct <= 0 ? 0 : flow_pct < 25 ? 25 : flow_pct > 100 ? 100 : flow_pct);
    atomic_store(&g_on, on ? 1 : 0);
    VLOG("frame generation: %s, x%d, target %d fps, flow %d%%", on ? "on" : "off", atomic_load(&g_mult), atomic_load(&g_target), atomic_load(&g_flow));
}

int nxhost_framegen_status(char *buf, int n) {
    settings_init();
    int st = atomic_load(&g_state);
    if (buf && n > 0) { pthread_mutex_lock(&g_rmu); snprintf(buf, (size_t)n, "%s", g_reason); pthread_mutex_unlock(&g_rmu); }
    return st;
}

#ifndef NX_LSFG
int vka_fg_frame(uint64_t serial, const int *crop, double period, uint64_t fence, int format,
                 double acq_s, double game_wait_s, vka_img **gen, double *hold, double *out_period, vka_fg_own *own) {   // PEANUTS(upstream-candidate); GANUPI: own
    (void)serial; (void)crop; (void)period; (void)fence; (void)format; (void)acq_s; (void)game_wait_s; (void)gen; (void)own;
    settings_init(); *hold = 0; *out_period = 0;
    if (atomic_load(&g_on) > 0) { atomic_store(&g_state, -1); reason("%s", "not in this build (built without NX_LSFG)"); vka_fps_fg(-1, 1); }
    return 0;
}
#else
enum { NFG = 3 };
static struct {
    int state;                         // 0 not tried, 1 ready (modules loaded), -1 unavailable
    lsfg_modules mods;
    lsfg_chain *chain; VkExtent2D ext; int flow;
    int engine, qbad; qfg_chain *q; struct { VkCommandBuffer cb; VkFence fence; int submitted; } qr[NFG];   // GANUPI: the engine the chain is of; q in chain's place, its second submissions; qbad: not available in this run
    vka_img *out[LSFG_MAX_GENERATIONS]; VkImageView out_view[LSFG_MAX_GENERATIONS];
    vka_img *up; VkImageView up_view;   // GANUPI: DM_VK_FG_UP: the game's frame after the upscaler (vka_present_up): the chain's input is a copy of it, and the present shows it
    VkCommandPool pool; struct { VkCommandBuffer cb; VkFence fence; vka_img *held; int submitted; } fr[NFG]; unsigned fi;
    lsfg_pacer pacer; uint64_t count; uint32_t warm_streak; size_t prev_ng;   // PEANUTS(upstream-candidate): prev_ng
    double out_period, longer_since;   // the output period the window's frame rate is set for, and since when a longer one is wanted
} F;

static double mono_s(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void unavailable(const char *why, const char *a) { F.state = -1; reason(why, a); atomic_store(&g_state, -1); VRED("frame generation unavailable: %s", g_reason); }

// The device must have what the shaders use (Float16, StorageImageExtendedFormats, StorageImageWriteWithoutFormat), null descriptors, and storage images of the chain's formats
static int device_ok(void) {
    VkPhysicalDeviceVulkan12Features f12 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES};
    VkPhysicalDeviceFeatures2 f2 = {VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, .pNext = &f12};
    vk.vkGetPhysicalDeviceFeatures2(V.pd, &f2);
    const char *miss = !f12.shaderFloat16 ? "shaderFloat16" : !f2.features.shaderStorageImageExtendedFormats ? "shaderStorageImageExtendedFormats"
                     : !f2.features.shaderStorageImageWriteWithoutFormat ? "shaderStorageImageWriteWithoutFormat" : !V.null_desc ? "null descriptors (robustness2)" : NULL;
    VkFormat fmts[3] = {VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8_UNORM, VK_FORMAT_R16G16B16A16_SFLOAT};
    for (int i = 0; i < 3 && !miss; i++) {
        VkFormatProperties fp; vk.vkGetPhysicalDeviceFormatProperties(V.pd, fmts[i], &fp);
        if (!(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_STORAGE_IMAGE_BIT) || !(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT)) miss = "storage images of R8, RGBA8 or RGBA16F";
    }
    if (miss) { unavailable("the GPU lacks %s", miss); return 0; }
    return 1;
}

static int load(void) {
    if (F.engine == 1) {   // GANUPI
        if (!F.qbad && !qfg_soc()) { F.qbad = 1; reason("%s", "needs a Snapdragon 8 Elite Gen 5"); VRED("snapdragon frame generation: not this processor"); }
        if (F.qbad) atomic_store(&g_state, -1);
        return !F.qbad;
    }
    if (F.state) return F.state > 0;
    if (!device_ok()) return 0;
    const char *path = getenv("DM_LSFG_DLL");
    if (!path || !*path) { unavailable("%s", "no Lossless.dll (the launcher looks in Documents/Emulation/bios, Switch2 and the app's files; or pick it in the launcher)"); return 0; }
    uint64_t t0 = now_ns();
    int r = lsfg_dll_load(path, &F.mods);
    if (r) { char b[200]; snprintf(b, sizeof b, "%s: %s", path, lsfg_status_name(r)); unavailable("%s", b); return 0; }
    VLOG("frame generation: %d shaders from %s (%.1f ms)", F.mods.n, path, (now_ns() - t0) / 1e6);
    F.state = 1;
    return 1;
}

static void teardown(void) {
    if (!F.chain && !F.q && !F.out[0]) return;   // GANUPI: q
    vka_queue_idle();   // (a CPU wait: a gate holding the queue opens, vka_dev.c)
    for (int i = 0; i < NFG; i++) if (F.fr[i].held) { vka_tex_drop(F.fr[i].held); F.fr[i].held = NULL; }
    if (F.chain) lsfg_chain_free(F.chain);
    F.chain = NULL; qfg_free(F.q); F.q = NULL;   // GANUPI: q
    for (int i = 0; i < LSFG_MAX_GENERATIONS; i++) {
        if (F.out_view[i]) vk.vkDestroyImageView(V.dev, F.out_view[i], NULL);
        F.out_view[i] = VK_NULL_HANDLE;
        if (F.out[i]) vka_tex_drop(F.out[i]);   // the last reference: destroyed by vka_tex.c (with the views the present made of it)
        F.out[i] = NULL;
    }
    if (F.up_view) vk.vkDestroyImageView(V.dev, F.up_view, NULL);   // GANUPI
    if (F.up) vka_tex_drop(F.up);
    F.up = NULL; F.up_view = VK_NULL_HANDLE;
    lsfg_pacer_reset(&F.pacer); F.count = 0; F.warm_streak = 0; F.prev_ng = 0; F.out_period = 0; F.longer_since = 0;   // PEANUTS(upstream-candidate)
}

// An output as a vka_img, so the present shows it as it shows the window texture (blit or the rotated copy) and keeps it alive while it reads it
enum { UP_IMAGE = LSFG_MAX_GENERATIONS };   // GANUPI: out_new's i for F.up
static vka_img *out_new(VkExtent2D e, int i, VkImageView *view) {
    vka_img *im = calloc(1, sizeof *im);
    if (!im) return NULL;
    im->serial = 0xF6000000ull + (uint64_t)i; im->refs = 1; im->inited = 1; im->gpu_owned = 1;
    im->f = (vka_fmt){VK_FORMAT_R8G8B8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM, 0, 0, 4, 1, 1};
    im->d.target = NVN_TEXTURE_TARGET_2D; im->d.width = e.width; im->d.height = e.height;
    im->usage = (i == UP_IMAGE ? VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT : VK_IMAGE_USAGE_STORAGE_BIT) | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    im->aspect = VK_IMAGE_ASPECT_COLOR_BIT; im->w = e.width; im->h = e.height; im->depth = im->layers = im->levels = im->samples = 1;
    VkImageCreateInfo ci = {VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = im->f.vk, .extent = {e.width, e.height, 1}, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = im->usage};
    VkResult r = vk.vkCreateImage(V.dev, &ci, NULL, &im->img);
    VkMemoryRequirements mr = {0}; if (!r) vk.vkGetImageMemoryRequirements(V.dev, im->img, &mr);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0)};
    if (!r && ai.memoryTypeIndex == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &im->m.dm);   // its own allocation (vka_imem with no block; size 0: not in the image memory stats)
    if (!r) r = vk.vkBindImageMemory(V.dev, im->img, im->m.dm, 0);
    VkImageViewCreateInfo vi = {VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = im->img, .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = im->f.vk, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1}};
    if (!r) r = vk.vkCreateImageView(V.dev, &vi, NULL, view);
    if (r) { VRED("frame generation: output image %ux%u: %d", e.width, e.height, r); vka_tex_drop(im); return NULL; }
    return im;
}

static VkFormat raw_unorm_twin(VkFormat f) {   // as vka_present.c's
    switch (f) {
    case VK_FORMAT_R8G8B8A8_SRGB: return VK_FORMAT_R8G8B8A8_UNORM;
    case VK_FORMAT_B8G8R8A8_SRGB: return VK_FORMAT_B8G8R8A8_UNORM;
    case VK_FORMAT_A8B8G8R8_SRGB_PACK32: return VK_FORMAT_A8B8G8R8_UNORM_PACK32;
    default: return f;
    }
}
// The window texture's own format when it shares an image of another format (vka_tex.c same_shape; vka_present.c present_fmt presents it through a view in that format),
// else VK_FORMAT_UNDEFINED. Fire Emblem Fortune's Weave's RGBA8 window textures can lie over its A2B10G10R10 target's image when that image is still alive at their first
// use: a blit reads the image's format, the chain got the RGBA8 bits as 10:10:10:2, and every generated frame was blue/violet noise while the game's own frames were clean.
static VkFormat own_fmt(const vka_img *im, int format) {
    VkFormat own = raw_unorm_twin(im->f.vk); vka_fmt wf;
    if (!format || !vka_fmt_of(format, &wf)) return VK_FORMAT_UNDEFINED;
    VkFormat w = raw_unorm_twin(wf.vk);
    if (w == own || !(vkfl_has(&im->fl, im->f.vk, w) || vkfl_has(&im->fl, im->f.vk, wf.vk))) return VK_FORMAT_UNDEFINED;
    return w;
}

static int rebuild_now(VkExtent2D e, int flow, int up);
// On the present thread, which the game's thread waits for: the gates' time stands still meanwhile (vka_gate_host_stall), or a GPU wait for the game's next signal
// ran out during the chain's 327 ms and banned its event for the rest of the run
static int rebuild(VkExtent2D e, int flow, int up) { vka_gate_host_stall(1); int ok = rebuild_now(e, flow, up); vka_gate_host_stall(0); return ok; }   // GANUPI: up
static int rebuild_now(VkExtent2D e, int flow, int up) {
    teardown();
    VkImage imgs[LSFG_MAX_GENERATIONS];
    for (int i = 0; i < LSFG_MAX_GENERATIONS; i++) { if (!(F.out[i] = out_new(e, i, &F.out_view[i]))) { teardown(); return 0; } imgs[i] = F.out[i]->img; }
    if (up && !(F.up = out_new(e, UP_IMAGE, &F.up_view))) { teardown(); return 0; }   // GANUPI
    uint64_t t0 = now_ns();
    if (F.engine == 1) {   // GANUPI
        F.q = qfg_new(e, flow, F.out_view);
        if (!F.q) { teardown(); return 0; }
        F.ext = e; F.flow = flow;
        VLOG("frame generation: Snapdragon's motion engine ready in %.1f ms", (now_ns() - t0) / 1e6);
        return 1;
    }
    F.chain = lsfg_chain_new(&F.mods, e, flow ? flow / 100.0f : 1.0f, imgs, F.out_view);
    if (!F.chain) { teardown(); return 0; }
    F.ext = e; F.flow = flow;
    VLOG("frame generation: chain for %ux%u made in %.1f ms", e.width, e.height, (now_ns() - t0) / 1e6);
    return 1;
}

// DM_LSFG_DUMP=<n> (live; set it again to another value to dump again): the next n game frames that generate write their chain's images and their generated frames as
// PNGs into the DM_CTL folder (lsfg-<count>-<name>.png), after the frame generation's submission is done; the present waits for it (a diagnostic: the frame hitches).
// RGBA8 as it is, R8 as grey, RGBA16F (motion) channel by channel as grey around 128 scaled to the largest magnitude, logged
static float half_f(uint16_t h) {
    uint32_t s = h >> 15, e = h >> 10 & 31, m = h & 1023; float v = e == 0 ? m / 16777216.0f : e == 31 ? 65504.0f : (1.0f + m / 1024.0f) * (float)(1u << e) / 32768.0f;
    return s ? -v : v;
}
static void fg_dump(unsigned k, uint64_t count, size_t ng) {
    lsfg_dbg_img im[16]; _Static_assert(sizeof(qfg_dbg_img) == sizeof(lsfg_dbg_img), "the same fields");
    int n = F.q ? qfg_debug_images(F.q, (qfg_dbg_img *)im, 12) : lsfg_chain_debug_images(F.chain, im, 12);   // GANUPI: q
    for (size_t g = 0; g < ng && n < 16; g++) { static const char *gn[3] = {"gen0", "gen1", "gen2"}; im[n++] = (lsfg_dbg_img){F.out[g]->img, F.ext, VK_FORMAT_R8G8B8A8_UNORM, gn[g]}; }
    VkDeviceSize off[16], tot = 0;
    for (int i = 0; i < n; i++) { int bpp = im[i].fmt == VK_FORMAT_R8_UNORM ? 1 : im[i].fmt == VK_FORMAT_R16G16B16A16_SFLOAT ? 8 : 4; off[i] = tot; tot += ((VkDeviceSize)im[i].ext.width * im[i].ext.height * bpp + 255) & ~(VkDeviceSize)255; }
    vk.vkWaitForFences(V.dev, 1, &F.fr[k].fence, VK_TRUE, 2000000000ull);
    VkBuffer buf = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; void *map = NULL; VkCommandBuffer cb = VK_NULL_HANDLE; VkFence fe = VK_NULL_HANDLE;
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = tot, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkResult r = vk.vkCreateBuffer(V.dev, &bi, NULL, &buf);
    VkMemoryRequirements mr = {0}; if (!r) vk.vkGetBufferMemoryRequirements(V.dev, buf, &mr);
    uint32_t t = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t};
    if (!r && t == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &mem);
    if (!r) r = vk.vkBindBufferMemory(V.dev, buf, mem, 0);
    if (!r) r = vk.vkMapMemory(V.dev, mem, 0, VK_WHOLE_SIZE, 0, &map);
    static VkCommandBuffer dcb;   // (one for every dump, from the frame generation's pool: the table has no vkFreeCommandBuffers)
    VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = F.pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
    if (!r && !dcb) r = vk.vkAllocateCommandBuffers(V.dev, &ca, &dcb);
    cb = dcb; if (!r) vk.vkResetCommandBuffer(cb, 0);
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (!r) r = vk.vkCreateFence(V.dev, &fi, NULL, &fe);
    if (!r) {
        VkCommandBufferBeginInfo cbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        vk.vkBeginCommandBuffer(cb, &cbi); vka_barrier(cb);
        for (int i = 0; i < n; i++) { VkBufferImageCopy c = {off[i], 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {im[i].ext.width, im[i].ext.height, 1}}; vk.vkCmdCopyImageToBuffer(cb, im[i].img, VK_IMAGE_LAYOUT_GENERAL, buf, 1, &c); }
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
        vk.vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        vk.vkEndCommandBuffer(cb);
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
        pthread_mutex_lock(&V.qmu); r = vk.vkQueueSubmit(V.q, 1, &si, fe); pthread_mutex_unlock(&V.qmu);
        if (!r) r = vk.vkWaitForFences(V.dev, 1, &fe, VK_TRUE, 2000000000ull);
    }
    char line[600]; int o = snprintf(line, sizeof line, "frame generation: dump of game frame %llu (%zu generated, %ux%u, flow %d%%):", (unsigned long long)count, ng, F.ext.width, F.ext.height, F.flow);
    for (int i = 0; !r && i < n; i++) {
        int w = (int)im[i].ext.width, h = (int)im[i].ext.height; uint8_t *rgb = malloc((size_t)w * h * 3); if (!rgb) break;
        const uint8_t *s = (const uint8_t *)map + off[i]; float mx[3] = {0, 0, 0};
        if (im[i].fmt == VK_FORMAT_R16G16B16A16_SFLOAT) {
            const uint16_t *p = (const uint16_t *)s;
            for (size_t q = 0; q < (size_t)w * h; q++) for (int c = 0; c < 3; c++) { float v = fabsf(half_f(p[4 * q + c])); if (v > mx[c] && v < 65504.0f) mx[c] = v; }
            for (size_t q = 0; q < (size_t)w * h; q++) for (int c = 0; c < 3; c++) { float v = mx[c] > 0 ? half_f(p[4 * q + c]) / mx[c] : 0; if (v > 1) v = 1; if (v < -1) v = -1; rgb[3 * q + c] = (uint8_t)(128 + v * 127); }
        } else if (im[i].fmt == VK_FORMAT_R8_UNORM) { for (size_t q = 0; q < (size_t)w * h; q++) rgb[3 * q] = rgb[3 * q + 1] = rgb[3 * q + 2] = s[q]; }
        else { for (size_t q = 0; q < (size_t)w * h; q++) { rgb[3 * q] = s[4 * q]; rgb[3 * q + 1] = s[4 * q + 1]; rgb[3 * q + 2] = s[4 * q + 2]; } }
        char path[1200]; snprintf(path, sizeof path, "%s/lsfg-%llu-%s.png", vka_ctl_dir(), (unsigned long long)count, im[i].name);
        int ok = vka_png_rgb(path, rgb, w, h); free(rgb);
        if (o < (int)sizeof line) o += snprintf(line + o, sizeof line - (size_t)o, " %s %dx%d%s", im[i].name, w, h, ok ? "" : " (not written)");
        if (im[i].fmt == VK_FORMAT_R16G16B16A16_SFLOAT && o < (int)sizeof line) o += snprintf(line + o, sizeof line - (size_t)o, " [max %.3g %.3g %.3g]", mx[0], mx[1], mx[2]);
    }
    if (r) VLOG("frame generation: dump of game frame %llu failed (%d)", (unsigned long long)count, r); else VLOG("%s", line);
    if (fe) vk.vkDestroyFence(V.dev, fe, NULL);
    if (buf) vk.vkDestroyBuffer(V.dev, buf, NULL);
    if (mem) vk.vkFreeMemory(V.dev, mem, NULL);
}

// GANUPI: DM_FG_CHECK=<n> (live; set it again to another value to measure again; Snapdragon's engine): frame generation measured against the game's own frames. For the
// next n pairs of game frames the first of each pair is kept out of the chain and copied as it is ("truth", the crop the chain reads), the second goes in and is copied
// too ("in"), with the frame the chain generates for it ("gen0") and the motion engine's vectors ("mv"): the chain then generates between two frames that are two game
// frames apart, and the frame it left out is what the picture in the middle should have been. The copies wait in memory (about 26 MiB a pair at 1920x1080) and are written
// as lsfg-<count>-<name>.png (the vectors: .bin) into the DM_CTL folder when the last pair is done, so the game keeps its pace while it is measured and stalls once
// afterwards. dm/tools/fg_check.py compares them; dm/tools/fgemu runs the chain's shaders over them on a computer, where a change to a shader is measured in seconds.
// A diagnostic: the game is shown at half its frame rate meanwhile. DM_FPS_SLOW=2 halves the game's speed, so two game frames are the movement of one frame of play
#define CHK_MAX 32
static struct { int last, left, odd, fed, n; struct chk_grab { VkBuffer buf; VkDeviceMemory mem; void *map; int w, h, bgr, raw; uint64_t count; const char *name; } g[4 * CHK_MAX]; } g_chk;
static void chk_write(void) {
    int ok = 0;
    for (int i = 0; i < g_chk.n; i++) {
        struct chk_grab *g = &g_chk.g[i]; uint8_t *rgb = g->raw ? NULL : malloc((size_t)g->w * g->h * 3); const uint8_t *s = g->map;
        if (g->raw) {   // (the engine's vectors as they are: two int32 for the size, then raw bytes a pixel each)
            char path[1200]; snprintf(path, sizeof path, "%s/lsfg-%llu-%s.bin", vka_ctl_dir(), (unsigned long long)g->count, g->name);
            FILE *f = fopen(path, "wb"); int32_t wh[2] = {g->w, g->h};
            if (f) { ok += fwrite(wh, sizeof wh, 1, f) == 1 && fwrite(s, (size_t)g->raw, (size_t)g->w * g->h, f) == (size_t)g->w * g->h; fclose(f); }
        }
        if (rgb) { for (size_t q = 0; q < (size_t)g->w * g->h; q++) { rgb[3 * q] = s[4 * q + (g->bgr ? 2 : 0)]; rgb[3 * q + 1] = s[4 * q + 1]; rgb[3 * q + 2] = s[4 * q + (g->bgr ? 0 : 2)]; }
            char path[1200]; snprintf(path, sizeof path, "%s/lsfg-%llu-%s.png", vka_ctl_dir(), (unsigned long long)g->count, g->name);
            ok += vka_png_rgb(path, rgb, g->w, g->h); free(rgb); }
        vk.vkDestroyBuffer(V.dev, g->buf, NULL); vk.vkFreeMemory(V.dev, g->mem, NULL);
    }
    if (g_chk.n) VLOG("frame generation check: %d of %d pictures written", ok, g_chk.n);
    g_chk.n = 0;
}
static int chk_on(void) {
    int d = VKA_ENV("DM_FG_CHECK", 0);
    if (d != g_chk.last) { chk_write(); g_chk.last = d; g_chk.left = d > CHK_MAX ? CHK_MAX : d > 0 ? d : 0; g_chk.odd = g_chk.fed = 0; }
    return g_chk.left > 0;
}
// One picture into memory: the area of img, after the timeline value tl (0 = none) and the fence wait (NULL = none)
static void chk_grab(VkImage img, int x, int y, int w, int h, int bgr, uint64_t tl, VkFence wait, uint64_t count, const char *name, int raw) {
    if (g_chk.n >= 4 * CHK_MAX) return;
    static VkCommandBuffer tcb; struct chk_grab g = {.w = w, .h = h, .bgr = bgr, .raw = raw, .count = count, .name = name}; VkFence fe = VK_NULL_HANDLE;
    if (wait) vk.vkWaitForFences(V.dev, 1, &wait, VK_TRUE, 2000000000ull);
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (VkDeviceSize)w * h * (raw ? raw : 4), .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkResult r = vk.vkCreateBuffer(V.dev, &bi, NULL, &g.buf);
    VkMemoryRequirements mr = {0}; if (!r) vk.vkGetBufferMemoryRequirements(V.dev, g.buf, &mr);
    uint32_t t = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t};
    if (!r && t == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY;
    if (!r) r = vk.vkAllocateMemory(V.dev, &ai, NULL, &g.mem);
    if (!r) r = vk.vkBindBufferMemory(V.dev, g.buf, g.mem, 0);
    if (!r) r = vk.vkMapMemory(V.dev, g.mem, 0, VK_WHOLE_SIZE, 0, &g.map);
    VkCommandBufferAllocateInfo ca = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = F.pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
    if (!r && !tcb) r = vk.vkAllocateCommandBuffers(V.dev, &ca, &tcb);
    VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    if (!r) r = vk.vkCreateFence(V.dev, &fi, NULL, &fe);
    if (!r) {
        vk.vkResetCommandBuffer(tcb, 0);
        VkCommandBufferBeginInfo cbi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
        vk.vkBeginCommandBuffer(tcb, &cbi); vka_barrier(tcb);
        VkBufferImageCopy c = {0, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {x, y, 0}, {(uint32_t)w, (uint32_t)h, 1}};
        vk.vkCmdCopyImageToBuffer(tcb, img, VK_IMAGE_LAYOUT_GENERAL, g.buf, 1, &c);
        VkMemoryBarrier mb = {VK_STRUCTURE_TYPE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT};
        vk.vkCmdPipelineBarrier(tcb, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT, 0, 1, &mb, 0, NULL, 0, NULL);
        vk.vkEndCommandBuffer(tcb);
        VkPipelineStageFlags st = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;   // (after the game's own work on this frame, as the chain's submission waits)
        VkTimelineSemaphoreSubmitInfo ti = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .waitSemaphoreValueCount = 1, .pWaitSemaphoreValues = &tl};
        VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .pNext = &ti, .waitSemaphoreCount = tl ? 1 : 0, .pWaitSemaphores = &V.tl, .pWaitDstStageMask = &st, .commandBufferCount = 1, .pCommandBuffers = &tcb};
        pthread_mutex_lock(&V.qmu); r = vk.vkQueueSubmit(V.q, 1, &si, fe); pthread_mutex_unlock(&V.qmu);
        if (!r) r = vk.vkWaitForFences(V.dev, 1, &fe, VK_TRUE, 2000000000ull);
    }
    if (fe) vk.vkDestroyFence(V.dev, fe, NULL);
    if (r) { VLOG("frame generation check: %s of frame %llu could not be read (%d)", name, (unsigned long long)count, r); if (g.buf) vk.vkDestroyBuffer(V.dev, g.buf, NULL); if (g.mem) vk.vkFreeMemory(V.dev, g.mem, NULL); return; }
    g_chk.g[g_chk.n++] = g;
}

// GANUPI: the second half of a game frame with Snapdragon's engine: OpenGL ES reads the small pictures once the first submission is done (a CPU wait of the present thread,
// which waits for that game frame before it shows it anyway), then the generated frames go to the queue before the presents that read them. The frames made (0 on a failure)
static size_t qfg_second(unsigned k, uint64_t count, size_t ng) {
    vka_gate_host_stall(1);
    VkResult r = F.fr[k].submitted ? vk.vkWaitForFences(V.dev, 1, &F.fr[k].fence, VK_TRUE, 1000000000ull) : VK_NOT_READY;
    int ok = r == VK_SUCCESS && qfg_motion(F.q, count);
    if (r == VK_SUCCESS && !ok) { F.qbad = 1; reason("%s", qfg_why()); }   // (load() says so from the next frame on)
    vka_gate_host_stall(0);
    if (r == VK_ERROR_DEVICE_LOST) vka_device_lost("vkWaitForFences on a frame generation submission");
    if (!ok) return 0;
    if (!F.qr[k].cb) {
        VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = F.pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
        if (vk.vkAllocateCommandBuffers(V.dev, &ai, &F.qr[k].cb) || vk.vkCreateFence(V.dev, &fi, NULL, &F.qr[k].fence)) return 0;
    }
    if (F.qr[k].submitted) { if (vk.vkWaitForFences(V.dev, 1, &F.qr[k].fence, VK_TRUE, 1000000000ull)) return 0; F.qr[k].submitted = 0; }
    vk.vkResetFences(V.dev, 1, &F.qr[k].fence);
    VkCommandBuffer cb = F.qr[k].cb; vk.vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vk.vkBeginCommandBuffer(cb, &bi); int gt = vka_disp_gpu_begin(cb); vka_barrier(cb);
    for (size_t g = 0; g < ng; g++) qfg_generate(F.q, cb, count, ng, g);
    vka_barrier(cb); vka_disp_gpu_end(cb, gt); vk.vkEndCommandBuffer(cb);
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cb};
    pthread_mutex_lock(&V.qmu); r = vk.vkQueueSubmit(V.q, 1, &si, F.qr[k].fence); pthread_mutex_unlock(&V.qmu);
    F.qr[k].submitted = r == VK_SUCCESS;
    if (r == VK_ERROR_DEVICE_LOST) vka_device_lost("a frame generation submission");
    return r ? 0 : ng;
}

int vka_fg_frame(uint64_t serial, const int *crop, double period, uint64_t fence, int format,
                 double acq_s, double game_wait_s, vka_img **gen, double *hold, double *out_period, vka_fg_own *own) {   // PEANUTS(upstream-candidate); GANUPI: own
    settings_init();
    *hold = 0; *out_period = 0;
    if (vka_hung()) return 0;
    int on = atomic_load(&g_on) > 0, mult = atomic_load(&g_mult), target = atomic_load(&g_target), flow = atomic_load(&g_flow);
    if (!on) {
        if (F.chain || F.q) { teardown(); VLOG("frame generation off"); }   // GANUPI: q
        if (F.state >= 0) { atomic_store(&g_state, 0); reason("%s", "off"); }
        vka_fps_fg(F.state < 0 ? -1 : 0, 1);
        return 0;
    }
    if (F.engine != engine_now()) { teardown(); F.engine = engine_now(); }   // GANUPI
    if (!load()) { vka_fps_fg(-1, 1); return 0; }
    // The game's frame period is never shorter than the host's frame limit allows (hle_fpslock.c): a game that asks for interval 1 (16.7 ms) but is held to 30 fps has two
    // refreshes of a 60 Hz panel a frame, room for one generated frame, and its output rate is 60, not 120. Donkey Kong Bananza's presents ride the host's tick
    // (DM_PRESENT_INTERVAL=display, 8.3 ms at 120 Hz) whatever its limit
    int nxhost_fps_limit_get(void) __attribute__((weak)), nxhost_fps_decoupled(void) __attribute__((weak));
    { int lim = &nxhost_fps_limit_get ? nxhost_fps_limit_get() : 0; if (lim > 0 && period < 1.0 / lim) period = 1.0 / lim; }
    // The window's frame rate: a shorter output period at once, a longer one only after it held for 2 s. DKB switches its own present interval between 1 and 2 (60 and
    // 30 fps) many times a minute, and each switch would change the panel's mode (120 <-> 60 Hz); the generated frames are paced by hold, not by the panel's rate
    double want = target > 0 ? 1.0 / target : period / (mult < 2 ? 2 : mult > 4 ? 4 : mult), tnow = mono_s();
    if (F.out_period <= 0 || want < F.out_period - 1e-4) { F.out_period = want; F.longer_since = 0; }
    else if (want > F.out_period + 1e-4) { if (!F.longer_since) F.longer_since = tnow; else if (tnow - F.longer_since >= 2.0) { F.out_period = want; F.longer_since = 0; } }
    else F.longer_since = 0;
    *out_period = F.out_period;
    vka_img *im = vka_tex_acquire(serial);
    if (!im) return 0;
    int cx = 0, cy = 0, cw = (int)im->w, ch = (int)im->h;
    if (crop && crop[2] > 0 && crop[3] > 0) { cx = crop[0]; cy = crop[1]; cw = crop[2]; ch = crop[3]; }
    if (im->rsc && crop && crop[2] > 0 && crop[3] > 0 && !vka_rs_rect(im, &cx, &cy, &cw, &ch)) { cx = cy = 0; cw = (int)im->w; ch = (int)im->h; }   // PEANUTS: DM_RES_SCALE: the crop in a scaled window texture's pixels (the chain is then made at that size, as the present reads it)
    VkFormatProperties fp = {0}; vk.vkGetPhysicalDeviceFormatProperties(V.pd, im->f.vk, &fp);
    if (!im->inited || im->aspect != VK_IMAGE_ASPECT_COLOR_BIT || im->f.kind || im->samples != 1 || !(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_BLIT_SRC_BIT) || cw <= 0 || ch <= 0) {
        VRED_ONCE("frame generation: window texture serial %llu (format %#x) cannot be copied into the chain: not generating", (unsigned long long)im->serial, im->d.format);
        vka_tex_drop(im); F.warm_streak = 0; atomic_store(&g_state, 2); vka_fps_fg(2, 1); return 0;
    }
    // A window texture over an image of another format: copied bit for bit (both 32-bit formats, one sample) into the RGBA8 input (lsfg_chain.c LSFG_FORMAT), so the chain reads it in its own format.
    // Any other format has no such copy into the input: no frame generated
    VkFormat wv = own_fmt(im, format);
    if (wv && (wv != VK_FORMAT_R8G8B8A8_UNORM || !(fp.optimalTilingFeatures & VK_FORMAT_FEATURE_TRANSFER_SRC_BIT) || !(im->usage & VK_IMAGE_USAGE_TRANSFER_SRC_BIT))) {
        VRED_ONCE("frame generation: window texture serial %llu (NVN format %#x, VkFormat %d) shares an image of VkFormat %d (owner serial %llu) and cannot be copied into the chain in its own format: not generating",
                  (unsigned long long)serial, format, wv, im->f.vk, (unsigned long long)im->serial);
        vka_tex_drop(im); F.warm_streak = 0; atomic_store(&g_state, 2); vka_fps_fg(2, 1); return 0;
    }
    if (wv) { static int told; if (!told++) VLOG("frame generation: window texture serial %llu (NVN format %#x, VkFormat %d) shares an image of VkFormat %d (owner serial %llu): copied in its own format",
                                                (unsigned long long)serial, format, wv, im->f.vk, (unsigned long long)im->serial); }
    VkExtent2D e = {(uint32_t)cw, (uint32_t)ch};
    vka_up u = {0}; int up = !wv && vka_present_up_want(im, cx, cy, cw, ch, &u);   // GANUPI: the upscaler once, before the generated frames (vka_present.c)
    if (up) e = (VkExtent2D){(uint32_t)u.w, (uint32_t)u.h};
    if ((!F.chain && !F.q) || F.ext.width != e.width || F.ext.height != e.height || F.flow != flow || up != !!F.up) {
        if (!rebuild(e, flow, up) && F.engine == 1) { vka_tex_drop(im); F.qbad = 1; reason("%s", qfg_why()); atomic_store(&g_state, -1); vka_fps_fg(-1, 1); return 0; }   // GANUPI
        if (!F.q && !F.chain) { vka_tex_drop(im); unavailable("%s", "the frame generation chain could not be made (see the [RED] lines)"); vka_fps_fg(-1, 1); return 0; }
    }
    int chk = chk_on() && F.pool && F.q;   // GANUPI: DM_FG_CHECK
    if (chk && (g_chk.odd ^= 1)) { chk_grab(im->img, cx, cy, cw, ch, im->f.vk == VK_FORMAT_B8G8R8A8_UNORM || im->f.vk == VK_FORMAT_B8G8R8A8_SRGB, fence, VK_NULL_HANDLE, F.count, "truth", 0); vka_tex_drop(im); return 0; }
    if (chk) period *= 2;   // (the chain sees every second game frame)
    F.pacer.decoupled = &nxhost_fps_decoupled && nxhost_fps_decoupled();   // the game's speed follows its measured rate (hle_fpslock.c sead_rate), not only held by the limiter
    F.pacer.min_base = (float)VKA_ENV("DM_LSFG_MIN_FPS", 30);   // its floor (live)
    // GANUPI: under a frame cap at the floor (30 fps of 30) the game's measured rate sits a hair on either side of it: a second at 29.9 took the generation back and each probe
    // after it failed the same way, so the picture stayed at 30 for up to a minute (Donkey Kong Bananza capped at 30, 2026-12-27). The floor is at most 90 % of the capped rate
    if (period > 0 && F.pacer.min_base > 0.9f / (float)period) F.pacer.min_base = 0.9f / (float)period;
    // DM_VK_FG_REFRESH_CAP=0: no cap (a driver whose display timing reports a refresh the panel does not run at)
    uint64_t rns = VKA_ENV("DM_VK_FG_REFRESH_CAP", 1) ? vka_refresh_ns() : 0;
    uint64_t count = F.count;
    // PEANUTS(upstream-candidate): break FIFO/display_timing slowdown feedback loop in vka_fg_pace_step
    vka_fg_pace_out po = vka_fg_pace_step(&F.pacer, &F.count, &F.warm_streak, LSFG_MAX_GENERATIONS, mult, target, period, rns, mono_s(), F.prev_ng, acq_s, game_wait_s);
    int warm = po.warm, capped = po.capped;
    // GANUPI: the panel has no refresh for a generated frame also while the pacer makes none (its probes failed for that very reason): the reason shown is the panel, not an unsteady game
    { double iv = F.pacer.smoothed_interval; if (!po.ng && rns && iv > 0 && iv * 1e9 < 1.9 * (double)rns && (target <= 0 || iv * target > 1.05)) capped = 1; }
    size_t ng = po.ng;
    if (chk) { ng = g_chk.fed++ >= 1; warm = 1; capped = 0; }   // GANUPI: DM_FG_CHECK: one frame in the middle whatever the pacer says (the dumps make every frame long); not for the first pair, whose older frame is from before the check
    { static int was_thr, nthr;
      if (po.throttled && (!was_thr || nthr < 4) && nthr < 16) {
          nthr++;
          VLOG("frame generation: display backpressure detected (acq %.1f ms, game wait %.1f ms, smoothed %.1f ms -> %.1f ms, period %.1f ms)",
               acq_s * 1e3, game_wait_s * 1e3, F.pacer.smoothed_interval * 1e3, po.interval * 1e3, period * 1e3);
      }
      was_thr = po.throttled; }

    unsigned k = F.fi++ % NFG;
    if (!F.fr[k].cb) {
        if (!F.pool) { VkCommandPoolCreateInfo pi = {VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT, .queueFamilyIndex = V.qf}; vk.vkCreateCommandPool(V.dev, &pi, NULL, &F.pool); }
        VkCommandBufferAllocateInfo ai = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = F.pool, .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1};
        VkFenceCreateInfo fi = {VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
        vk.vkAllocateCommandBuffers(V.dev, &ai, &F.fr[k].cb); vk.vkCreateFence(V.dev, &fi, NULL, &F.fr[k].fence);
    }
    if (F.fr[k].submitted) {
        VkResult wait = vk.vkWaitForFences(V.dev, 1, &F.fr[k].fence, VK_TRUE, UINT64_MAX);
        if (wait != VK_SUCCESS) {
            if (wait == VK_ERROR_DEVICE_LOST) vka_device_lost("vkWaitForFences on a frame generation submission");
            // The old input can still be in use. Skip the new one and leave the fence and command buffer for a later wait.
            vka_tex_drop(im); F.count = count; F.warm_streak = 0; F.pacer.issued = 0; F.prev_ng = 0;
            return 0;
        }
    }
    if (F.fr[k].held) { vka_tex_drop(F.fr[k].held); F.fr[k].held = NULL; }
    vk.vkResetFences(V.dev, 1, &F.fr[k].fence);
    VkCommandBuffer cb = F.fr[k].cb; vk.vkResetCommandBuffer(cb, 0);
    VkCommandBufferBeginInfo bi = {VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT};
    vk.vkBeginCommandBuffer(cb, &bi); int gt = vka_disp_gpu_begin(cb);   // GANUPI: gt
    VkImage input = F.q ? qfg_input(F.q, count) : lsfg_chain_input(F.chain, count);   // GANUPI: q
    if (F.q) qfg_first(F.q, cb);   // GANUPI
    vka_barrier(cb);   // the replay's writes to the window texture, and the presents still reading the outputs (earlier submissions)
    vka_img *aa = vka_smaa(cb, VKA_PRES_FRAMES + k, im, wv ? wv : raw_unorm_twin(im->f.vk), cx, cy, cw, ch);   // GANUPI: DM_VK_SMAA: its image of the crop stands for the window texture from here
    vka_img *pic = aa ? aa : im;
    if (aa) { u.cx -= cx; u.cy -= cy; cx = cy = 0; wv = VK_FORMAT_UNDEFINED; }
    if (up) {   // GANUPI
        vka_present_up(cb, k, pic, &u, F.up->img, F.up_view);
        VkImageBlit b = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {u.w, u.h, 1}}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {u.w, u.h, 1}}};
        vk.vkCmdBlitImage(cb, F.up->img, VK_IMAGE_LAYOUT_GENERAL, input, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_NEAREST);
    } else if (wv) {   // the same rectangle as the blit (1:1, no flip), without the read in the image's format
        VkImageCopy c = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {cx, cy, 0}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {0, 0, 0}, {(uint32_t)cw, (uint32_t)ch, 1}};
        vk.vkCmdCopyImage(cb, im->img, VK_IMAGE_LAYOUT_GENERAL, input, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
    } else {
        VkImageBlit b = {{VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{cx, cy, 0}, {cx + cw, cy + ch, 1}}, {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, {{0, 0, 0}, {cw, ch, 1}}};
        vk.vkCmdBlitImage(cb, pic->img, VK_IMAGE_LAYOUT_GENERAL, input, VK_IMAGE_LAYOUT_GENERAL, 1, &b, VK_FILTER_NEAREST);
    }
    if (F.q) qfg_shared(F.q, cb, count);   // GANUPI: every frame (0.1 ms); the generated frames follow in qfg_second
    if (!F.q && warm) lsfg_chain_shared(F.chain, cb, count);
    for (size_t g = 0; !F.q && g < ng; g++) lsfg_chain_generate(F.chain, cb, count, ng, g);
    vka_barrier(cb);   // the outputs for the presents after this
    vka_disp_gpu_end(cb, gt);
    vk.vkEndCommandBuffer(cb);
    VkPipelineStageFlags st = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkTimelineSemaphoreSubmitInfo ti = {VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO, .waitSemaphoreValueCount = 1, .pWaitSemaphoreValues = &fence};
    VkSubmitInfo si = {VK_STRUCTURE_TYPE_SUBMIT_INFO, .pNext = &ti, .waitSemaphoreCount = fence ? 1 : 0, .pWaitSemaphores = &V.tl, .pWaitDstStageMask = &st,
                       .commandBufferCount = 1, .pCommandBuffers = &cb};
    pthread_mutex_lock(&V.qmu); VkResult r = vk.vkQueueSubmit(V.q, 1, &si, F.fr[k].fence); pthread_mutex_unlock(&V.qmu);
    F.fr[k].submitted = r == VK_SUCCESS;   // teardown can release the held image without changing the fence
    F.fr[k].held = im;   // the window texture stays alive until this submission is done
    if (r == VK_ERROR_DEVICE_LOST) { vka_device_lost("a frame generation submission"); return 0; }
    if (r) {
        static _Atomic int n; if (atomic_fetch_add(&n, 1) < 8) VRED("frame generation submission %d", r);
        // No work will signal the reset fence or fill this input. Leave the slot idle and retry the same input index on the next game frame.
        vka_tex_drop(im); F.fr[k].held = NULL;
        F.count = count; F.warm_streak = 0; F.pacer.issued = 0; ng = 0;
    } else if (up) *own = (vka_fg_own){F.up, cw, ch, 0};   // GANUPI
    else if (aa) *own = (vka_fg_own){aa, cw, ch, 1};
    { static int last, left; int d = VKA_ENV("DM_LSFG_DUMP", 0);   // (see fg_dump)
      if (d != last) { last = d; left = d > 0 ? d : 0; }
      if (F.q && ng) ng = qfg_second(k, count, ng);   // GANUPI
      if (left > 0 && ng) { left--; fg_dump(k, count, ng); }
      else if (chk) {
          chk_grab(qfg_input(F.q, count), 0, 0, (int)F.ext.width, (int)F.ext.height, 0, 0, F.fr[k].fence, count, "in", 0);
          { qfg_dbg_img di[12]; int dn = qfg_debug_images(F.q, di, 12); for (int i = 0; ng && i < dn; i++) if (!strcmp(di[i].name, "motion")) chk_grab(di[i].img, 0, 0, (int)di[i].ext.width, (int)di[i].ext.height, 0, 0, VK_NULL_HANDLE, count, "mv", 8); }
          if (ng) { chk_grab(F.out[0]->img, 0, 0, (int)F.ext.width, (int)F.ext.height, 0, 0, VK_NULL_HANDLE, count, "gen0", 0); if (!--g_chk.left) chk_write(); }
      } }
    for (size_t g = 0; g < ng; g++) gen[g] = F.out[g];
    F.prev_ng = ng;   // PEANUTS(upstream-candidate)
    double interval = po.interval;
    if (ng) *hold = po.hold;
    int st2 = ng ? 1 : 2;
    static int was_capped;
    if (atomic_exchange(&g_state, st2) != st2 || (st2 == 2 && capped != was_capped)) {
        char why[96]; snprintf(why, sizeof why, "on, the display runs at %.0f Hz: no refresh left for a generated frame", rns ? 1e9 / (double)rns : 0.0);
        reason("%s", st2 == 1 ? "generating" : capped ? why : "on, waiting for a steady frame rate");
        static int ncap; if (st2 == 2 && capped && ncap++ < 4) VLOG("frame generation: not generating, %s (game frame period %.1f ms, measured %.1f ms)", why + 4, period * 1e3, F.pacer.smoothed_interval * 1e3);
        static int logged; if (st2 == 1 && !logged) { logged = 1; VLOG("frame generation: first %zu generated frame(s), game frame interval %.1f ms", ng, interval * 1e3); }
    }
    was_capped = st2 == 2 && capped;
    vka_fps_fg(st2, (int)ng + 1);
    return (int)ng;
}
#endif
#endif
