// SPDX-FileCopyrightText: Copyright 2026 Hokkaido contributors (the compute mesh emulation: pavelgajdo/Hokkaido #569 per-submission arena, #642 descriptor budget)
// SPDX-FileCopyrightText: Copyright 2026 Banana Native (this port)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// NVN2 task and mesh draws through compute (peanuts-docs/reference/rendering.md "Mesh draws through compute"), the Vulkan side that is not a draw: each task / mesh shader's
// compute form and vertex shader (made from the library's own modules by vka_memu_spv.c, as derived shaders with keys of their own, so the pipeline cache and the
// prewarm list keep them), the arena the converted modules write into (device-local, one per submission in flight, grown when a submission asked for more), and the
// helper passes (memu/memu_setup.comp, memu/memu_dist.comp). The batches of a pass's draws are vka_draw.c's (vka_memu_draw.inc); the look-ahead that finds them is
// vka_exec.c's memu_scan. GPL-3.0-or-later: see vka_memu_abi.h.
#if defined(__ANDROID__)
#include "vka.h"
#include "vka_memu.h"
#include "vka_memu_abi.h"
#include "vka_memu_ahead.h"
#include "vka_memu_helpers_spv.h"
#include "vka_spvpatch.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint64_t vka_memu_n_batches, vka_memu_n_draws, vka_memu_n_splits, vka_memu_n_skip;
extern uint64_t vka_memu_n_cross, vka_memu_n_dropped, vka_memu_n_nbar;   // vka_memu_draw.inc
static pthread_mutex_t g_mu = PTHREAD_MUTEX_INITIALIZER;
static const char *stage_name(int st) { return st == DMSH_VK_STAGE_TS ? "task" : "mesh"; }

// ---------- Shaders ----------
static VkShaderModule make_module(const uint32_t *w, size_t n) {
    VkShaderModuleCreateInfo ci = {VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = n * 4, .pCode = w};
    VkShaderModule m = VK_NULL_HANDLE; if (vk.vkCreateShaderModule(V.dev, &ci, NULL, &m)) m = VK_NULL_HANDLE;
    return m;
}
vka_memu_sh *vka_memu_of(vka_shader *s) {
    if (!s || !s->e || (s->e->stage != DMSH_VK_STAGE_TS && s->e->stage != DMSH_VK_STAGE_MS)) return NULL;
    pthread_mutex_lock(&g_mu);
    vka_memu_sh *d = s->memu_d;
    if (d) { pthread_mutex_unlock(&g_mu); return d->state > 0 ? d : NULL; }
    d = calloc(1, sizeof *d); char err[256] = ""; size_t nb = 0;
    uint32_t *w = vka_shader_memu_words(s, &nb, err, sizeof err);
    if (w && vka_memu_layout_of(w, nb / 4, &d->L, err, sizeof err)) {
        d->state = 1;
        // The storage buffers its stage binds and the emulation's two, within the device's limit for one compute stage (Hokkaido #642). And its workgroup
        for (unsigned i = 0; i < s->e->bind_count; i++) if (s->b[i].desc == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER) d->nsb += s->b[i].count ? s->b[i].count : 1;
        d->nsb += 2;
        if (d->nsb > V.props.limits.maxPerStageDescriptorStorageBuffers) { snprintf(err, sizeof err, "%u storage buffers with the arena and the records, the device's compute stage takes %u", d->nsb, V.props.limits.maxPerStageDescriptorStorageBuffers); d->state = -1; }
        if (d->L.threads > V.props.limits.maxComputeWorkGroupInvocations) { snprintf(err, sizeof err, "a workgroup of %u invocations", d->L.threads); d->state = -1; }
        d->ce = *s->e; d->ce.stage = DMSH_VK_STAGE_CS; d->ce.key = s->key ^ VKA_MEMU_KEY_CS;
        memset(&d->ve, 0, sizeof d->ve); d->ve.key = s->key ^ VKA_MEMU_KEY_VS; d->ve.stage = DMSH_VK_STAGE_VS;
    } else d->state = -1;
    free(w);
    if (d->state < 0) { static _Atomic int n; if (atomic_fetch_add(&n, 1) < 16) VRED("%s shader %016llx is not drawn through compute: %s; its draws are skipped", stage_name(s->e->stage), (unsigned long long)s->key, err); }
    else { static _Atomic int n; if (atomic_fetch_add(&n, 1) < 4) VLOG("%s shader %016llx through compute: %u x %u x %u invocations%s", stage_name(s->e->stage), (unsigned long long)s->key, d->L.local[0], d->L.local[1], d->L.local[2],
                                                                     d->L.task ? "" : d->L.indexed ? ", indexed triangles" : d->L.points ? ", points" : ", triangles with per-primitive values"); }
    s->memu_d = d;
    pthread_mutex_unlock(&g_mu);
    return d->state > 0 ? d : NULL;
}
// A derived shader: s's fields, its own entry, key and module (vka_shader_remap's form)
static vka_shader *derive(vka_shader *s, const dmsh_vk_entry *e, VkShaderModule mod, uint8_t kind) {
    vka_shader *v = calloc(1, sizeof *v);
    *v = *s; memset(v->mods, 0, sizeof v->mods); v->mods[DMSH_VK_MOD_BASE] = mod;
    v->vin = v->fout = NULL; v->img = NULL; v->tex = NULL; v->gslink = NULL; v->gs_claim = VK_NULL_HANDLE; v->inst_bind = 0; v->frz[0] = v->frz[1] = VK_NULL_HANDLE; v->frz_none = 1;
    v->memu_d = NULL; v->memu = kind; v->e = e; v->key = e->key; v->chash = 0;
    if (kind == 2) { v->b = NULL; v->c1_len = 0; }
    return v;
}
vka_shader *vka_memu_cs_of(vka_shader *s, int gl) {
    vka_memu_sh *d = vka_memu_of(s); if (!d) return NULL;
    gl = gl && (s->e->flags & DMSH_VK_F_GL_DEPTH) ? 1 : 0;
    pthread_mutex_lock(&g_mu); vka_shader *have = d->cs[gl]; pthread_mutex_unlock(&g_mu);
    if (have) return have;
    char err[256] = ""; size_t nb = 0, fn = 0, on = 0;
    uint32_t *w = vka_shader_memu_words(s, &nb, err, sizeof err);
    uint32_t *fz = w ? vka_spv_spec_freeze(w, nb / 4, DMSH_VK_SPEC_GL_DEPTH, (uint32_t)gl, &fn) : NULL;   // (folded: Qualcomm's lanes read 0 in a compute module with a specialization constant)
    uint32_t *o = w ? vka_memu_cs(fz ? fz : w, fz ? fn : nb / 4, &on, err, sizeof err) : NULL;
    VkShaderModule mod = o ? make_module(o, on) : VK_NULL_HANDLE;
    free(w); free(fz); free(o);
    if (!mod) { static _Atomic int n; if (atomic_fetch_add(&n, 1) < 16) VRED("%s shader %016llx: its compute form not made (%s); its draws are skipped", stage_name(s->e->stage), (unsigned long long)s->key, err[0] ? err : "vkCreateShaderModule failed"); return NULL; }
    dmsh_vk_entry *e = malloc(sizeof *e); *e = d->ce; e->key = s->key ^ VKA_MEMU_KEY_CS ^ (gl ? VKA_MEMU_KEY_GL : 0);
    e->flags &= (uint16_t)~DMSH_VK_F_GL_DEPTH;   // (the depth convention is in the module)
    vka_shader *v = derive(s, e, mod, 1);
    pthread_mutex_lock(&g_mu);
    if (d->cs[gl]) { vka_shader *h = d->cs[gl]; pthread_mutex_unlock(&g_mu); vk.vkDestroyShaderModule(V.dev, mod, NULL); free(v); free(e); return h; }
    d->cs[gl] = v; pthread_mutex_unlock(&g_mu);
    return v;
}
vka_shader *vka_memu_vs_of(vka_shader *s) {
    vka_memu_sh *d = vka_memu_of(s); if (!d || d->L.task) return NULL;
    pthread_mutex_lock(&g_mu); vka_shader *have = d->vs; pthread_mutex_unlock(&g_mu);
    if (have) return have;
    char err[256] = ""; size_t on = 0;
    uint32_t *o = vka_memu_vs(&d->L, &on, err, sizeof err);
    VkShaderModule mod = o ? make_module(o, on) : VK_NULL_HANDLE; free(o);
    if (!mod) { VRED_ONCE("mesh shader %016llx: the vertex shader of its output not made (%s); its draws are skipped", (unsigned long long)s->key, err[0] ? err : "vkCreateShaderModule failed"); return NULL; }
    vka_shader *v = derive(s, &d->ve, mod, 2);
    memset(v->fcomp, 0xf, sizeof v->fcomp);
    pthread_mutex_lock(&g_mu);
    if (d->vs) { vka_shader *h = d->vs; pthread_mutex_unlock(&g_mu); vk.vkDestroyShaderModule(V.dev, mod, NULL); free(v); return h; }
    d->vs = v; pthread_mutex_unlock(&g_mu);
    return v;
}
vka_shader *vka_memu_by_key(uint64_t key) {
    static const uint64_t tag[3] = {VKA_MEMU_KEY_CS, VKA_MEMU_KEY_CS ^ VKA_MEMU_KEY_GL, VKA_MEMU_KEY_VS};
    for (int i = 0; i < 3; i++) {
        uint64_t k = key ^ tag[i];
        if (!vka_shader_lib_has(k)) continue;
        vka_shader *s = vka_shader_by_key(k); if (!s || !s->e || s->e->stage < DMSH_VK_STAGE_TS) continue;
        return i < 2 ? vka_memu_cs_of(s, i == 1) : vka_memu_vs_of(s);
    }
    return NULL;
}

int vka_memu_vs_feeds(vka_shader *vs, vka_shader *fs) {
    if (!vs || vs->memu != 2 || !fs || !fs->e || fs->e->stage != DMSH_VK_STAGE_FS) return 1;
    vka_shader *ms = vka_shader_by_key(vs->key ^ VKA_MEMU_KEY_VS); vka_memu_sh *d = ms ? vka_memu_of(ms) : NULL;
    if (!d) return 1;
    char err[128]; size_t nb = 0; uint64_t in = 0;
    uint32_t *w = vka_shader_memu_words(fs, &nb, err, sizeof err);   // (the pixel shader's base words; their inputs are every module's)
    int known = w && vka_memu_fs_input_locs(w, nb / 4, &in);
    free(w);
    return !known || !(in & ~vka_memu_vs_locs(&d->L));
}

// ---------- The arena ----------
// One per submission in flight: taken at the submission's first emulated batch (its counter cleared in the command buffer), given the submission's fence at its commit
// (vka_memu_retire), free again once that fence is done. Its control words are host-visible: once it is free, the most the submission asked for is read, and before reuse an
// arena with too little room for the most the last few hundred submissions asked for is replaced by a larger one, one with far too much by a smaller one (vka_memu_ahead.h
// vka_memu_room; to DM_VK_MESH_EMU_MB, default 256 MiB; it starts at 16 MiB). The new one is allocated before the old one goes: without memory for it the old one stays
enum { NARENA = 6 };
typedef struct { VkBuffer buf, ctl; VkDeviceMemory mem, cmem; volatile uint32_t *cp; uint32_t words, asked, chk; uint64_t fence; int used, read; } arena;   // asked: what its last submission asked for, once read
static arena g_ar[NARENA]; static int g_cur = -1; static vka_memu_room g_room;
static void arena_free(arena *a) {
    if (a->buf) { vk.vkDestroyBuffer(V.dev, a->buf, NULL); vk.vkFreeMemory(V.dev, a->mem, NULL); }
    a->buf = VK_NULL_HANDLE; a->mem = VK_NULL_HANDLE; a->words = a->asked = 0;
}
static VkResult arena_make(arena *a, uint32_t words) {   // 0: made, in the place of the one it had; else that one stays
    VkBufferCreateInfo bi = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = (VkDeviceSize)words * 4, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT};
    VkBuffer buf; VkDeviceMemory mem = VK_NULL_HANDLE; VkResult r = vk.vkCreateBuffer(V.dev, &bi, NULL, &buf); if (r) return r;
    VkMemoryRequirements mr; vk.vkGetBufferMemoryRequirements(V.dev, buf, &mr);
    uint32_t t = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, 0); if (t == UINT32_MAX) t = vka_mem_type(mr.memoryTypeBits, 0, 0);
    VkMemoryAllocateInfo ai = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t};
    if (t == UINT32_MAX) r = VK_ERROR_OUT_OF_DEVICE_MEMORY; else if ((r = vk.vkAllocateMemory(V.dev, &ai, NULL, &mem))) mem = VK_NULL_HANDLE; else r = vk.vkBindBufferMemory(V.dev, buf, mem, 0);
    if (r) { if (mem) vk.vkFreeMemory(V.dev, mem, NULL); vk.vkDestroyBuffer(V.dev, buf, NULL); return r; }
    arena_free(a); a->buf = buf; a->mem = mem; a->words = words; vka_mem_grew(mr.size);
    if (!a->ctl) {
        VkBufferCreateInfo ci = {VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = VKA_MEMU_CTL_WORDS * 4, .usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_TRANSFER_SRC_BIT};
        if ((r = vk.vkCreateBuffer(V.dev, &ci, NULL, &a->ctl))) { a->ctl = VK_NULL_HANDLE; arena_free(a); return r; }
        vk.vkGetBufferMemoryRequirements(V.dev, a->ctl, &mr);
        t = vka_mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, 0);
        VkMemoryAllocateInfo ci2 = {VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = mr.size, .memoryTypeIndex = t}; void *p = NULL;
        if (t == UINT32_MAX || vk.vkAllocateMemory(V.dev, &ci2, NULL, &a->cmem) || vk.vkBindBufferMemory(V.dev, a->ctl, a->cmem, 0) || vk.vkMapMemory(V.dev, a->cmem, 0, VK_WHOLE_SIZE, 0, &p)) {
            if (a->cmem) vk.vkFreeMemory(V.dev, a->cmem, NULL); vk.vkDestroyBuffer(V.dev, a->ctl, NULL); a->ctl = VK_NULL_HANDLE; a->cmem = VK_NULL_HANDLE; arena_free(a); return VK_ERROR_OUT_OF_HOST_MEMORY; }
        a->cp = p; a->cp[VKA_MEMU_CTL_COUNTER] = a->cp[VKA_MEMU_CTL_ASKED] = 0;
    }
    return VK_SUCCESS;
}
static int arena_idle(const arena *a, uint64_t done) { return a->buf && !a->used && a->fence <= done; }
// Arena k before its next submission: as large as the last submissions need (vka_memu_room). 0: there is no memory for one at all
static int arena_fit(int k, uint64_t done) {
    const uint32_t start = 4u << 20, mb = (uint32_t)VKA_ENV("DM_VK_MESH_EMU_MB", 256), rng = V.props.limits.maxStorageBufferRange / 4;   // (words: 16 MiB to start)
    uint32_t lim = (uint32_t)((uint64_t)mb << 18); int dev = rng && lim > rng; if (dev) lim = rng;   // (bound whole as a storage buffer)
    for (int i = 0; i < NARENA; i++) if (arena_idle(&g_ar[i], done) && !g_ar[i].read) { g_ar[i].read = 1; g_ar[i].asked = g_ar[i].cp[VKA_MEMU_CTL_ASKED]; vka_memu_room_ask(&g_room, g_ar[i].words, g_ar[i].asked, lim); }
    arena *a = &g_ar[k]; uint32_t had = a->words, asked = a->asked, want = vka_memu_room_want(&g_room, had, asked, start, vka_memu_room_lim(&g_room, lim)), got = had;
    if (want != had) {
        int fails = 0; VkResult r;
        for (uint32_t w = want; w; w = vka_memu_room_less(w, had, start)) {
            if (!(r = arena_make(a, w))) { got = w; break; }
            static int n; fails++; if (n++ < 16) VRED("mesh draws through compute: no memory for an arena of %.0f MiB (%d); it has %.0f MiB", w / 262144.0, r, had / 262144.0);
        }
        vka_memu_room_got(&g_room, had, got);
        if (fails) vka_memu_room_short(&g_room, got ? got : start);
    }
    double most = vka_memu_room_most(&g_room) / 262144.0; uint32_t top = vka_memu_room_lim(&g_room, lim);   // (top: after a failed allocation, what there was memory for)
    if (had && got > had && asked > had) VLOG("mesh draws through compute: a submission asked for %.1f MiB of arena, it had %.1f: now %.1f MiB (%.0f at most)", asked / 262144.0, had / 262144.0, got / 262144.0, top / 262144.0);
    else if (had && got > had) VLOG("mesh draws through compute: arena %.1f -> %.1f MiB before it is full (the most asked for lately: %.1f)", had / 262144.0, got / 262144.0, most);
    else if (got < had) VLOG("mesh draws through compute: arena %.1f -> %.1f MiB (the most asked for lately: %.1f)", had / 262144.0, got / 262144.0, most);
    if (got && asked > got) {   // still too small for that submission: what holds it there
        if (top < lim) VRED_ONCE("mesh draws through compute: a submission asked for %.1f MiB of arena, there was memory for %.0f MiB: some mesh workgroups were not drawn (a larger one is tried again after %d submissions)", asked / 262144.0, got / 262144.0, VKA_MEMU_RETRY);
        else if (dev) VRED_ONCE("mesh draws through compute: a submission asked for %.1f MiB of arena, more than this device's largest storage buffer (%.0f MiB): some mesh workgroups were not drawn", asked / 262144.0, lim / 262144.0);
        else VRED_ONCE("mesh draws through compute: a submission asked for %.1f MiB of arena, more than DM_VK_MESH_EMU_MB=%u: some mesh workgroups were not drawn", asked / 262144.0, mb);
    }
    // Another idle arena that is far too large goes whole: with fewer submissions in flight than there are arenas it may never be taken again, and if it is, it gets its size then
    for (int i = 0; i < NARENA; i++) if (i != k && arena_idle(&g_ar[i], done) && vka_memu_room_want(&g_room, g_ar[i].words, 0, start, UINT32_MAX) < g_ar[i].words) {
        VLOG("mesh draws through compute: an idle arena of %.1f MiB freed (the most asked for lately: %.1f)", g_ar[i].words / 262144.0, most);
        vka_memu_room_got(&g_room, g_ar[i].words, 0); arena_free(&g_ar[i]); break;
    }
    return got != 0;
}
uint32_t vka_memu_serial;   // GANUPI
static int g_hold, g_held;   // GANUPI: submissions the arena stays for, submissions it has had
void vka_memu_hold(int n) { g_hold = n; }
void vka_memu_check(int slot) { if (g_cur >= 0 && slot >= 0 && slot < VKA_MEMU_SLOTS) g_ar[g_cur].chk |= 1u << slot; }
// GANUPI: DM_VK_MEMU_REUSE=2: the counts of two runs of the same task work, read when their submission is done
static void reuse_check(arena *a) {
    static uint32_t same, other, tasks, meshes;
    for (int i = 0; a->cp && i < VKA_MEMU_SLOTS; i++) if (a->chk >> i & 1) {
        const volatile uint32_t *x = a->cp + VKA_MEMU_CTL_TASKS + 4 * i, *y = a->cp + VKA_MEMU_CTL_CHECK + 2 * i; uint32_t t = x[0], w = x[3], t2 = y[0], w2 = y[1];
        if (t == t2 && w == w2) { same++; tasks = t; meshes = w; } else if (other++ < 32) VRED("task work twice with the same input came out different: %u and %u mesh workgroups of %u and %u tasks (slot %d)", w, w2, t, t2, i);
        if (!((same + other) % 256)) VLOG("task work twice with the same input: %u pairs the same, %u different (the last: %u mesh workgroups of %u tasks)", same, other, meshes, tasks); }
    a->chk = 0;
}
int vka_memu_arena(VkCommandBuffer cb, VkBuffer *buf, VkBuffer *ctl, uint32_t *cap) {
    if (g_cur < 0) {
        uint64_t done = vka_done(); int k = -1;
        for (int i = 0; i < NARENA && k < 0; i++) if (arena_idle(&g_ar[i], done)) k = i;
        for (int i = 0; i < NARENA && k < 0; i++) if (!g_ar[i].buf) k = i;
        if (k < 0) { VRED_ONCE("mesh draws through compute: more than %d submissions in flight with them; the draws of this one are skipped", NARENA); return 0; }
        if (!arena_fit(k, done)) { VRED_ONCE("mesh draws through compute: no memory for an arena; the mesh draws are skipped"); return 0; }
        arena *a = &g_ar[k]; a->used = 1; a->read = 0; a->asked = 0; g_cur = k; vka_memu_serial++; g_hold = g_held = 0;
        reuse_check(a);   // GANUPI
        vk.vkCmdFillBuffer(cb, a->ctl, 0, VKA_MEMU_CTL_WORDS * 4, 0);   // (outside a pass; the batch's barrier after it)
    }
    arena *a = &g_ar[g_cur]; *buf = a->buf; *ctl = a->ctl; *cap = a->words;
    return 1;
}
void vka_memu_retire(uint64_t fence) {
    if (g_cur < 0) return;
    g_ar[g_cur].fence = fence;
    if (g_hold > 0 && ++g_held < 4) { g_hold--; return; }   // GANUPI: the next submission goes on in it, for the task work it may take (vka_memu_draw.inc); four at most
    g_ar[g_cur].used = 0; g_cur = -1;
}

// ---------- The helper passes ----------
int vka_memu_helpers(VkPipeline *setup, VkPipeline *dist, VkPipelineLayout *layout) {
    static int state; static VkPipeline ps, pd; static VkPipelineLayout pl;
    if (!state) {
        state = -1;
        VkDescriptorSetLayoutBinding b[3]; for (uint32_t i = 0; i < 3; i++) b[i] = (VkDescriptorSetLayoutBinding){i, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, NULL};
        VkDescriptorSetLayoutCreateInfo li = {VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR, .bindingCount = 3, .pBindings = b};
        VkDescriptorSetLayout sl; VkPushConstantRange pr = {VK_SHADER_STAGE_COMPUTE_BIT, 0, 16};
        if (!V.push_desc || vk.vkCreateDescriptorSetLayout(V.dev, &li, NULL, &sl)) { VRED("mesh draws through compute: no push descriptors for the helper passes; the mesh draws are skipped"); return 0; }
        VkPipelineLayoutCreateInfo pi = {VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &sl, .pushConstantRangeCount = 1, .pPushConstantRanges = &pr};
        if (vk.vkCreatePipelineLayout(V.dev, &pi, NULL, &pl)) return 0;
        const uint32_t *code[2] = {SPV_MEMU_SETUP, SPV_MEMU_DIST}; size_t len[2] = {sizeof SPV_MEMU_SETUP, sizeof SPV_MEMU_DIST}; VkPipeline *out[2] = {&ps, &pd};
        for (int i = 0; i < 2; i++) {
            VkShaderModule m = make_module(code[i], len[i] / 4); if (!m) return 0;
            VkComputePipelineCreateInfo ci = {VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO, .layout = pl, .stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_COMPUTE_BIT, .module = m, .pName = "main"}};
            VkResult r = vk.vkCreateComputePipelines(V.dev, VK_NULL_HANDLE, 1, &ci, NULL, out[i]); vk.vkDestroyShaderModule(V.dev, m, NULL);
            if (r) { VRED("mesh draws through compute: helper pipeline %d: %d", i, r); return 0; }
        }
        state = 1;
    }
    if (state < 0) return 0;
    *setup = ps; *dist = pd; *layout = pl; return 1;
}
void vka_memu_stats(char *b, size_t n) {
    static uint64_t b0, d0, s0, k0, c0, x0, r0;
    uint64_t nb = vka_memu_n_batches - b0, nd = vka_memu_n_draws - d0, ns = vka_memu_n_splits - s0, nk = vka_memu_n_skip - k0, nc = vka_memu_n_cross - c0, nx = vka_memu_n_dropped - x0;
    uint64_t nr = vka_memu_n_nbar - r0;
    b0 = vka_memu_n_batches; d0 = vka_memu_n_draws; s0 = vka_memu_n_splits; k0 = vka_memu_n_skip; c0 = vka_memu_n_cross; x0 = vka_memu_n_dropped; r0 = vka_memu_n_nbar;
    static uint64_t u0; uint64_t nu = vka_memu_n_reuse - u0; u0 = vka_memu_n_reuse;   // GANUPI
    if (!nb && !nd) { if (n) b[0] = 0; return; }
    snprintf(b, n, "mesh draws through compute: %llu draws in %llu batches (%.1f a batch), %llu render passes split for one, %llu not prepared; %llu draws prepared past a game barrier "
             "(DM_VK_MESH_EMU_BAR), %llu of them dropped at a barrier that ended the pass; %llu compute barriers besides one full barrier a batch; %llu draws with the task work of an earlier one", (unsigned long long)nd, (unsigned long long)nb,
             nb ? (double)nd / (double)nb : 0.0, (unsigned long long)ns, (unsigned long long)nk, (unsigned long long)nc, (unsigned long long)nx, (unsigned long long)nr, (unsigned long long)nu);
}
#endif
