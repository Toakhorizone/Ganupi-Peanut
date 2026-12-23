// GANUPI: a draw like the one before it (DM_VK_DRAW_NEXT, live, default 1). Part of vka_draw.c.
//
// Most draws of a pass repeat the last one's state: Breath of the Wild's plateau has 3,700 draws a frame, 3,250 of them with the shaders of the draw before and in its pass,
// and of those 590 bind nothing new at all and 2,260 only other uniform buffers (one, for 1,930 of them). Each took the whole path all the same: every binding of every stage
// walked, every texture's image and view looked up, the hazards of the pass tested, the pipeline's key filled and looked up, every descriptor written and compared.
//
// So a draw that went the whole way leaves what it found (draw_next_arm), and the next one is made from it when nothing that decides the rest has changed:
//   - the queue's state: a record that changes a value gives vka_dstate.s_full a new stamp, one that binds what is bound does not (vka_state_op). Uniform buffers have a bit
//     a slot (ubo_dirty), vertex formats and vertex buffers their own stamps: those three may change
//   - the pass (vka_n_rp, and no OP_SET_RT since: g_rt_ser), so its attachments, its submission and what it samples of itself
//   - what a texture or sampler ID stands for, and every image: one count raised with each of their epochs (vka_tex_world)
//   - the segments of guest memory (vka_mem_gen), the switches (vka_env_gen), the scissor, the primitive type and the base instance
// Then it binds the vertex input (kept when unchanged), pushes the descriptors of the uniform buffers that moved or were updated, and draws. A draw is only left for the next one when it is a
// plain one: direct, vertex shader, no instanced run, no memory written, no transform feedback, nothing read from the texture pool or from handles in uniform buffers,
// no sampling of its own pass's attachments. A barrier kept in the pass, pending copies of block-compressed aliases, and deferred inline updates (UB) over anything but its
// uniform buffers (dnx_upd_ok) take the whole path.
// DM_VK_DRAW_NEXT=2 (diagnostic): the whole path always runs, and what the short one would have done is compared with it (dnx_check)
#include <stdarg.h>
typedef struct { uint8_t st, slot, k_ok; uint16_t binding; uint32_t k; uint64_t used; } dnx_ub;   // k: its place among the draw's descriptors
static struct {
    int valid, idx, prim, base, has_sc, nub, writes_z; const vka_dstate *d; uint64_t s_full, s_vfmt, rp; uint32_t world, env, rt_ser, vin_u, vin_s; int nr[VKA_NSTAGE];
    vka_shader *vs; VkPipeline p; VkPipelineLayout layout; size_t npd; p_scissor sc; vka_gmem_gen_t mg; dnx_ub ub[VKA_NSTAGE * 16];
} DN;
static uint64_t g_dn_n, g_dn_same, g_dn_miss[8];   // draws made here, those of them that bound nothing new; the others by what stood against it
enum { DNM_NONE, DNM_STATE, DNM_PASS, DNM_WORLD, DNM_DRAW, DNM_UPD, DNM_VIN, DNM_OTHER };
void vka_draw_next_stats(char *b, size_t n) {   // the replay statistics' line, since the last one
    static uint64_t a0, n0, s0, m0[8]; uint64_t a = g_draws - a0, k = g_dn_n - n0, m[8], t = a ? a : 1; a0 = g_draws; n0 = g_dn_n;
    uint64_t s = g_dn_same - s0; s0 = g_dn_same; for (int i = 0; i < 8; i++) { m[i] = g_dn_miss[i] - m0[i]; m0[i] = g_dn_miss[i]; }
    if (!a || !k) { if (n) b[0] = 0; return; }
    snprintf(b, n, "draws like the one before (DM_VK_DRAW_NEXT): %.0f %% (%.0f %% with nothing new bound); the others: other state %.0f %%, another pass %.0f %%, textures changed %.0f %%, another kind of draw %.0f %%, "
             "updates deferred %.0f %%, vertex formats %.0f %%, after a draw that leaves nothing %.0f %%", 100.0 * k / t, 100.0 * s / t, 100.0 * m[DNM_STATE] / t, 100.0 * m[DNM_PASS] / t, 100.0 * m[DNM_WORLD] / t,
             100.0 * m[DNM_DRAW] / t, 100.0 * m[DNM_UPD] / t, 100.0 * m[DNM_VIN] / t, 100.0 * (m[DNM_NONE] + m[DNM_OTHER]) / t);
}
// The diagnostics that look at every draw: with one of them set every draw takes the whole path
static int dnx_diag(void) {
    static uint32_t gen = ~0u; static int on; uint32_t g = atomic_load_explicit(&vka_env_gen, memory_order_relaxed);
    if (g == gen) return on;
    static const char *const k[] = {"DM_VK_UB_PEEK", "DM_VK_SB_PEEK", "DM_VK_TEX_PEEK", "DM_VK_RT_LOG", "DM_VK_ZLOG", "DM_VK_BIND_LOG", "DM_VK_DRAW_SKIP_KEY", "DM_VK_BISECT", "DM_VK_SHADER_STATS", "DM_VK_NANSCAN",
                                    "DM_VK_NANSCAN_FS", "DM_VK_TEX_STATS", "DM_VK_OQ_SYSMEM"};
    on = 0; for (size_t i = 0; i < sizeof k / sizeof *k; i++) { const char *e = getenv(k[i]); if (e && *e && strcmp(e, "0")) on = 1; }
    gen = g; return on;
}
// A stage whose bindings follow from the state alone, and that writes nothing: its uniform buffers are added to the list, k their place among the draw's descriptors
static int dnx_stage(int st, const vka_shader *s, uint32_t *k) {
    for (unsigned i = 0; i < s->e->bind_count; i++) {
        const dmsh_vk_bind *b = &s->b[i]; unsigned cnt = b->count ? b->count : 1;
        if (b->set == DMSH_VK_SET_POOL || (b->flags & (DMSH_VK_BF_RW | DMSH_VK_BF_ATOMIC))) return 0;
        switch (b->kind) {
        case DMSH_VK_KIND_CBUF:
            if (cnt != 1 || DN.nub == (int)(sizeof DN.ub / sizeof *DN.ub)) return 0;
            if (!(b->flags & DMSH_VK_BF_NOSLOT) && b->reg >= 0 && b->reg < 16) { DN.ub[DN.nub++] = (dnx_ub){(uint8_t)st, (uint8_t)b->reg, 1, b->binding, *k, vkuu_bytes(&s->ubu, b->binding)}; }
            break;
        case DMSH_VK_KIND_TEX: if (b->skind == DMSH_VK_KIND_SAMP_UBO) return 0; break;
        case DMSH_VK_KIND_C1: case DMSH_VK_KIND_DRVCB: case DMSH_VK_KIND_SUPPORT: case DMSH_VK_KIND_SBUF: case DMSH_VK_KIND_TEX_C2A: case DMSH_VK_KIND_SAMP: case DMSH_VK_KIND_SAMP_TEX: case DMSH_VK_KIND_SAMP_ID:
        case DMSH_VK_KIND_SAMP_C2A: break;
        default: return 0;   // handles or addresses read from memory, texel buffers, images, raw global memory
        }
        *k += cnt;
    }
    return 1;
}
// After a draw that went the whole way: what the next one may take from it
static void draw_next_arm(vka_dstate *d, vka_shader *const sh[VKA_NSTAGE], const vka_layout *lay, VkPipeline p, const vka_gkey *k, const p_scissor *sc, int has_sc, int prim, int idx, uint32_t world) {
    if (!VKA_ENV("DM_VK_DRAW_NEXT", 1) || !R.on || !lay->push || !V.vin_dyn || g_inst_on || RUN.open || R.swrite || d->rast_discard || d->tf_on || vka_vertex_hook || g_rtl_pass || g_zlog_pass || vka_gp_active || dnx_diag()
        || atomic_load_explicit(&g_nsbw, memory_order_relaxed) || !DY.valid || DY.pipe != p || !VB.valid || VB.vin_stale || !g_dyn_filter || !g_vb_filter) return;
    // A game whose draws seldom repeat (Ori and the Will of the Wisps: 14 %) would pay for this at every draw: with less than a quarter of the last 1,024 taken up, only a draw
    // with the shaders of the one before it leaves something, so a run of like draws still does from its third on
    static vka_shader *pv, *pf; static uint32_t na; static uint64_t took; static int shy; int run = pv == sh[0] && pf == sh[1]; pv = sh[0]; pf = sh[1];
    if (++na == 1024) { shy = g_dn_n - took < 256; na = 0; took = g_dn_n; }
    if (shy && !run) return;
    if (draw_writes(sh, d)) return;
    if ((R.df || R.sf) && depth_sampled(sh, d)) return;   // (a sampled depth: vka_dfeed_split decides each draw)
    DN.nub = 0; memset(DN.nr, 0, sizeof DN.nr);
    uint32_t n = 0;
    for (int st = 0; st < VKA_NSTAGE; st++) if (sh[st]) {
        if (g_wk.n[st] < 0 || (g_wk.pool[st] & VKA_POOL_READS)) return;
        uint32_t n0 = n; if (!dnx_stage(st, sh[st], &n) || n - n0 != (uint32_t)g_wk.n[st]) return;
        DN.nr[st] = g_wk.n[st];
        for (int i = 0; i < g_wk.n[st]; i++) if (g_wk.r[st][i].what == VKA_R_TEX && g_wk.r[st][i].tid && g_w.w[n0 + (uint32_t)i].pImageInfo && !g_w.w[n0 + (uint32_t)i].pImageInfo->imageView) return;   // a texture with no view yet is asked again
    }
    if (n != g_w.n || (n && (g_pd[0].n != 2 + (size_t)n * 4 || g_pd[0].w[0] != (uint64_t)lay->layout))) return;
    DN.d = d; DN.s_full = d->s_full; DN.s_vfmt = d->s_vfmt; DN.rp = vka_n_rp; DN.world = world; DN.env = atomic_load_explicit(&vka_env_gen, memory_order_relaxed); DN.rt_ser = g_rt_ser;
    DN.vs = sh[0]; DN.vin_u = k->vin_u; DN.vin_s = k->vin_s; DN.p = p; DN.layout = lay->layout; DN.npd = g_pd[0].n; DN.has_sc = has_sc; if (has_sc) DN.sc = *sc; DN.mg = vka_gmem_gen();
    DN.idx = idx; DN.prim = prim; DN.base = (int)d->b.base_instance; DN.writes_z = depth_writes(d);
    memset(d->ubo_dirty, 0, sizeof d->ubo_dirty);
    DN.valid = 1;
}
// With inline updates deferred (UB): what ub_hazard asks, of this draw. Its storage buffers are the last draw's, its uniform buffers those bound now
static uint64_t dnx_ubsz(const vka_range *r) { uint64_t d = 65536 < V.ub_range ? 65536 : V.ub_range; return !r->size ? d : r->size > V.ub_range ? V.ub_range : r->size; }   // (ubo_desc)
static int dnx_upd_ok(const vka_dstate *d, const p_draw_idx *di) {
    for (int st = 0; st < VKA_NSTAGE; st++) for (int i = 0; i < DN.nr[st]; i++) {
        const vka_res *r = &g_wk.r[st][i];
        if (r->what == VKA_R_GMEM_MAP || (r->what == VKA_R_BUF && r->desc == VK_DESCRIPTOR_TYPE_STORAGE_BUFFER && ub_overlaps(r->addr, r->size ? r->size : V.sb_range))) return 0;
    }
    for (int i = 0; i < DN.nub; i++) {
        const vka_range *r = &d->b.ubo[DN.ub[i].st][DN.ub[i].slot]; uint64_t sz = dnx_ubsz(r);
        if (r->addr && ub_overlaps(r->addr, sz) && !ubr_known(r->addr, ub_need(DN.ub[i].used, sz)) && !vka_tex_gw_read(r->addr, sz, NULL)) return 0;
    }
    for (int i = 0; i < 16; i++) if (d->vbuf[i].address && ub_overlaps(d->vbuf[i].address, d->vbuf[i].size)) return 0;
    return !di || !di->ibuf || !ub_overlaps(di->ibuf, (di->itype == 0 ? 1u : di->itype == 1 ? 2u : 4u) * (uint64_t)(uint32_t)di->count);
}
// What stands against taking the last draw's state, DNM_* (-1: nothing)
static int dnx_against(const vka_dstate *d, const p_scissor *sc, int has_sc, const p_draw *dw, const p_draw_idx *di) {
    if (!DN.valid) return DNM_NONE;
    if (DN.d != d || DN.s_full != d->s_full || DN.has_sc != has_sc || (has_sc && memcmp(&DN.sc, sc, sizeof *sc))) return DNM_STATE;
    if (!R.on || DN.rp != vka_n_rp || DN.rt_ser != g_rt_ser) return DNM_PASS;
    if (DN.world != vka_tex_world() || !vka_gmem_gen_eq(DN.mg, vka_gmem_gen())) return DNM_WORLD;
    if (DN.idx != (di != NULL) || DN.prim != (dw ? dw->prim : di->prim) || DN.base != (dw ? dw->base_instance : di->base_instance) || (dw ? dw->ind : di->ind) || (dw ? dw->mdi_cnt : di->mdi_cnt)) return DNM_DRAW;
    if (di && di->itype == 0 && !V.idx8) return DNM_DRAW;
    if (DN.env != atomic_load_explicit(&vka_env_gen, memory_order_relaxed) || R.bar_pending || (DN.writes_z && R.dread) || g_inst_on || RUN.open || vka_vertex_hook || g_rtl_pass || g_zlog_pass || vka_gp_active ||
        !DY.valid || DY.pipe != DN.p || !VB.valid || VB.vin_stale || (DN.nub && (g_pd[0].n != DN.npd || g_pd[0].w[0] != (uint64_t)DN.layout)) || vka_tex_bc_sync_any_pending()) return DNM_OTHER;
    if (UB.q.n && !dnx_upd_ok(d, di)) return DNM_UPD;
    return -1;
}
// The uniform buffers bound since: each one's descriptor against the words of the last push. out not NULL (dnx_note): into out, the words the push would leave there, and
// into fresh the places of those it asked ubo_desc for again (nfresh of them)
static uint32_t dnx_ubos(vka_dstate *d, VkWriteDescriptorSet *w, VkDescriptorBufferInfo *bi, uint64_t *out, uint32_t *fresh, int *nfresh) {
    uint32_t n = 0;
    for (int i = 0; i < DN.nub; i++) {
            const dnx_ub *u = &DN.ub[i]; const vka_range *r = &d->b.ubo[u->st][u->slot];
            if (!(d->ubo_dirty[u->st] >> u->slot & 1) && !(UB.q.n && r->addr && ub_overlaps(r->addr, dnx_ubsz(r)))) continue;   // (an update deferred over it since gives it another shadow)
            if (fresh) fresh[(*nfresh)++] = u->k;
            if (!r->addr || !ubo_desc(r->addr, r->size, u->used, &bi[n])) { if (V.null_desc) bi[n] = (VkDescriptorBufferInfo){VK_NULL_HANDLE, 0, VK_WHOLE_SIZE}; else bi[n] = (VkDescriptorBufferInfo){g_zero.buf, g_zero.off, 65536}; }   // (stage_writes)
            uint64_t *a = (out ? out : g_pd[0].w + 2) + 4 * (size_t)u->k;
            if (a[1] == (uint64_t)bi[n].buffer && a[2] == bi[n].offset && a[3] == bi[n].range) continue;
            a[1] = (uint64_t)bi[n].buffer; a[2] = bi[n].offset; a[3] = bi[n].range;
            w[n] = (VkWriteDescriptorSet){VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstBinding = u->binding, .descriptorCount = 1, .descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, .pBufferInfo = &bi[n]}; n++;
        }
    return n;
}
// DM_VK_DRAW_NEXT=2: draw_next's answer kept (dnx_note), then compared with what the whole path did (dnx_check)
static struct { int on, why, nfresh; uint32_t fresh[VKA_NSTAGE * 16]; uint64_t *w; size_t cap, m; typeof(DY) dy; uint64_t rp; VkPipeline p; uint64_t n, bad; } DC;
#define DNX_END(n) (DC.on && !DC.why ? (DC.why = (n)) : 0)   // where draw_body ended the pass, for dnx_check's line
static void dnx_note(vka_dstate *d) {
    static VkWriteDescriptorSet w[VKA_NSTAGE * 16]; static VkDescriptorBufferInfo bi[VKA_NSTAGE * 16];
    size_t m = g_pd[0].n; if (m > DC.cap) { uint64_t *q = realloc(DC.w, m * sizeof *q); if (!q) return; DC.w = q; DC.cap = m; }
    if (m) memcpy(DC.w, g_pd[0].w, m * sizeof *DC.w);
    DC.m = m;
    DC.nfresh = 0; if (m > 2) dnx_ubos(d, w, bi, DC.w + 2, DC.fresh, &DC.nfresh);
    DC.dy = DY; DC.rp = vka_n_rp; DC.p = DN.p; DC.why = 0; DC.on = 1;
}
static size_t dnx_add(char *x, size_t n, size_t o, const char *f, ...) {   // appended to x (n bytes), cut at its end
    if (o + 1 >= n) return o;
    va_list ap; va_start(ap, f); int k = vsnprintf(x + o, n - o, f, ap); va_end(ap);
    return k < 0 ? o : o + (size_t)k < n ? o + (size_t)k : n - 1;
}
static void dnx_check(vka_shader *const sh[VKA_NSTAGE], VkPipeline p) {
    if (!DC.on) return;
    DC.on = 0; DC.n++;
    // A uniform buffer the short path asked ubo_desc for again may get another copy than the whole path's, of the same bytes: ubo_desc's memo keeps one copy of a range, and
    // its answer depends on which shader asked first (a vertex stage that reads 240 bytes of the range a pixel stage reads 256 of: Monster Hunter Rise's title). What the
    // check looks for is a descriptor the short path kept that the whole path made anew, so those are left out
    int a = DC.rp != vka_n_rp, b = p != DC.p, c = !!memcmp(&DC.dy, &DY, sizeof DY), e = g_pd[0].n != DC.m;
    for (size_t j = 2; j < g_pd[0].n && !e; j++) if (DC.w[j] != g_pd[0].w[j]) { int f = 0; for (int i = 0; i < DC.nfresh && !f; i++) f = DC.fresh[i] == (j - 2) / 4; e = !f; }
    if ((a || b || c || e) && DC.bad++ < 32) {
        // what differs: the pass's end by its site in draw_body, and the first descriptor that differs (its stage, kind and binding; the words of both paths)
        static const char *const end[] = {"in rp_begin", "images to make", "a game barrier", "a deferred update", "its depth", "a scan", "a depth clear"};
        char x[1400] = ""; size_t o = 0;
        if (a) o = dnx_add(x, sizeof x, o, "; the pass ended: %s", end[DC.why >= 0 && DC.why < 7 ? DC.why : 0]);
        if (e && g_pd[0].n != DC.m) o = dnx_add(x, sizeof x, o, "; %zu descriptor words, the whole way %zu", DC.m, g_pd[0].n);
        for (size_t j = 2; e && g_pd[0].n == DC.m && j < g_pd[0].n; j++) if (DC.w[j] != g_pd[0].w[j]) {
            { int f = 0; for (int i = 0; i < DC.nfresh && !f; i++) f = DC.fresh[i] == (j - 2) / 4; if (f) continue; }
            size_t k = (j - 2) / 4, q = k; int st = 0;
            while (st < VKA_NSTAGE && (!sh[st] || q >= (size_t)(g_wk.n[st] > 0 ? g_wk.n[st] : 0))) { if (sh[st] && g_wk.n[st] > 0) q -= (size_t)g_wk.n[st]; st++; }
            const vka_res *t = st < VKA_NSTAGE ? &g_wk.r[st][q] : NULL; const uint64_t *u = DC.w + 2 + 4 * k, *v = g_pd[0].w + 2 + 4 * k;
            o = dnx_add(x, sizeof x, o, "; descriptor %zu: stage %d what %d type %d binding %d tid %d sid %d addr %#llx: %#llx %#llx %#llx here, %#llx %#llx %#llx the whole way", k, st, t ? t->what : -1, t ? t->desc : -1,
                                  t ? t->binding : -1, t ? t->tid : 0, t ? t->sid : 0, t ? (unsigned long long)t->addr : 0ull, (unsigned long long)u[1], (unsigned long long)u[2], (unsigned long long)u[3], (unsigned long long)v[1], (unsigned long long)v[2], (unsigned long long)v[3]);
            if (t && st < VKA_NSTAGE) {   // the shader's own binding, and what the short path tracks of it
                const dmsh_vk_bind *sb = NULL; for (unsigned i = 0; i < sh[st]->e->bind_count; i++) if (sh[st]->b[i].binding == t->binding) { sb = &sh[st]->b[i]; break; }
                int tr = -1; for (int i = 0; i < DN.nub; i++) if (DN.ub[i].st == st && DN.ub[i].binding == t->binding) tr = i;
                o = dnx_add(x, sizeof x, o, "; kind %d reg %d flags %#x off %u; tracked %d (k %u); used %llu; updates deferred %d", sb ? sb->kind : -1, sb ? sb->reg : -1, sb ? sb->flags : 0, sb ? (unsigned)sb->off : 0,
                                      tr, tr >= 0 ? DN.ub[tr].k : 0, (unsigned long long)vkuu_bytes(&sh[st]->ubu, t->binding), UB.q.n);
                for (int i = 0; i < g_wk.n[st] && i < 6 ; i++) { const vka_res *y = &g_wk.r[st][i];
                    o = dnx_add(x, sizeof x, o, "; [%d] what %d type %d binding %d addr %#llx size %#llx used %llu", i, y->what, y->desc, y->binding, (unsigned long long)y->addr, (unsigned long long)y->size, (unsigned long long)vkuu_bytes(&sh[st]->ubu, y->binding)); }
                for (int i = 0; i < DN.nub; i++) o = dnx_add(x, sizeof x, o, "; ub %d: stage %d slot %d binding %d k %u used %llu", i, DN.ub[i].st, DN.ub[i].slot, DN.ub[i].binding, DN.ub[i].k, (unsigned long long)DN.ub[i].used);
            }
            break;
        }
        VRED("draw next: vertex %016llx pixel %016llx: the short path would have been wrong:%s%s%s%s (%llu of %llu)%s", (unsigned long long)sh[0]->key, sh[1] ? (unsigned long long)sh[1]->key : 0ull,
             a ? " another pass" : "", b ? " another pipeline" : "", c ? " other dynamic state" : "", e ? " other descriptors" : "", (unsigned long long)DC.bad, (unsigned long long)DC.n, x);
    }
    if (DC.n % 200000 == 0) VLOG("draw next: %llu draws compared, %llu wrong", (unsigned long long)DC.n, (unsigned long long)DC.bad);
}
// 1: the draw is made
static int draw_next(vka_dstate *d, const p_scissor *sc, int has_sc, const p_draw *dw, const p_draw_idx *di) {
    int why = dnx_against(d, sc, has_sc, dw, di);
    if (why >= 0) { g_dn_miss[why]++; DN.valid = 0; return 0; }
    if (VKA_ENV("DM_VK_DRAW_NEXT", 1) == 2) { dnx_note(d); DN.valid = 0; return 0; }
    // The vertex input: an unchanged one is kept (vin_build_kept, vin_bind_kept); one that retypes other inputs needs another pipeline
    if (DN.s_vfmt != d->s_vfmt) {
        static vka_gkey k; k.vin_u = k.vin_s = 0;
        vin_build_kept(d, DN.vs, &k);
        if (k.vin_u != DN.vin_u || k.vin_s != DN.vin_s) { g_dn_miss[DNM_VIN]++; DN.valid = 0; return 0; }
        DN.s_vfmt = d->s_vfmt;
    }
    VkBuffer ib = VK_NULL_HANDLE; VkDeviceSize io = 0, ibytes = 0; uint32_t inst = (dw ? dw->instances : di->instances) > 0 ? (uint32_t)(dw ? dw->instances : di->instances) : 1;
    if (di) {
        size_t isz = di->itype == 0 ? 1 : di->itype == 1 ? 2 : 4;
        uint64_t run = vka_gpu_addr_run(di->ibuf, isz * (VkDeviceSize)(uint32_t)di->count, &ib, &io);
        ibytes = vkdi_index_span(run, (unsigned)isz, (uint32_t)di->count, 0);
        if (!ibytes || io % isz) { g_dn_miss[DNM_DRAW]++; DN.valid = 0; return 0; }   // (skipped and counted there)
    }
    uint32_t dirty = 0; for (int st = 0; st < VKA_NSTAGE; st++) dirty |= d->ubo_dirty[st];
    if (dirty || UB.q.n) {
        static VkWriteDescriptorSet w[VKA_NSTAGE * 16]; static VkDescriptorBufferInfo bi[VKA_NSTAGE * 16];
        uint32_t n = dnx_ubos(d, w, bi, NULL, NULL, NULL);
        memset(d->ubo_dirty, 0, sizeof d->ubo_dirty);
        if (n) { vk.vkCmdPushDescriptorSetKHR(g_cb, VK_PIPELINE_BIND_POINT_GRAPHICS, DN.layout, 0, n, w); g_pd_push++; g_pd_push_all++; g_pd_delta_w += n; g_pd_delta_all += (DN.npd - 2) / 4; }
        dirty = n;
    }
    if (!dirty) { g_pd_skip++; g_pd_skip_all++; g_dn_same++; }
    d->b.samples = R.samples;
    vin_bind_kept(d);
    if (R.df != VK_FORMAT_UNDEFINED) zs_draw();
    g_zpart_d++;
    vka_oq_sh = DN.vs; vka_oq_cls = (DN.writes_z ? 1 : 0) | (d->ds.dt && d->ds.df == NVN_DEPTH_FUNC_EQUAL ? 2 : 0); vka_oq_draw(); vka_rcg_begin();
    if (dw) vk.vkCmdDraw(g_cb, (uint32_t)dw->count, inst, (uint32_t)dw->first, d->b.base_instance);
    else {
        ib_bind(ib, io, ibytes, di->itype == 0 ? VK_INDEX_TYPE_UINT8 : di->itype == 1 ? VK_INDEX_TYPE_UINT16 : VK_INDEX_TYPE_UINT32);
        vk.vkCmdDrawIndexed(g_cb, (uint32_t)di->count, inst, 0, di->base_vertex, d->b.base_instance);
    }
    g_draws++; g_dn_n++;
    return 1;
}
