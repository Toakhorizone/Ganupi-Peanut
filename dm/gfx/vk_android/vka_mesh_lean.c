// Two rewrites of a translated mesh shader that make its compute form cheaper (vka_mesh_lean.h). Plain C, no Vulkan: dm/gfx/tests/test_vk_mesh_lean.py.
//
// The translator's mesh programs keep their vertices in workgroup memory (mesh_vertex_copy: SpirvMeshEntry.cs): the entry point fills it with the outputs' defaults, the
// program stores each output word there (mesh_plane_store), and after a barrier the entry point reads it back and writes the outputs. That form was made for Qualcomm's
// mesh compiler. Through compute (vka_memu_spv.c) it is three trips of every word through workgroup memory before the one store that counts.
//
// 1. direct: where the program stores all of its words in one block, each vertex's outputs are written there, straight from the values, as soon as the words of an output
//    are known. What is written is the entry point's own copy-out, cloned with the values in place of the loads, so defaults and the GL depth form are kept. The copy, its
//    defaults and mesh_plane_store go.
// 2. one probe: Ocarina of Time lights each blade of its short grass from the eight probes around it, eight rows of a loaded buffer each, weighted by distance and by each
//    probe's valid bits. The weights need row 0 only. They are taken first, one probe is picked with its weight as the chance (a number made from the weights: the same
//    blade picks the same probe every frame), and its seven other rows stand for the sum, scaled by the sum of the weights. Over many blades the light is the same.
//
// On an Adreno 840 (Turnip) the grass's colour shader (21 words a vertex) took 2.57 ms a frame, 2.97 with 1, 2.38 with 2 and 1.38 with both. Its depth shader (7 words)
// went from 0.80 to 0.68 with 1. So 1 alone is for a shader of few words (ALONE). A module that is not of exactly this form is left as it is.
#include "vka_mesh_lean.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { oName = 5, oExtInstImport = 11, oExtInst = 12, oEntryPoint = 15, oExecutionMode = 16, oTypeBool = 20, oTypeInt = 21, oTypeVector = 23, oConstant = 43, oFunction = 54, oFunctionEnd = 56,
       oCall = 57, oVariable = 59, oLoad = 61, oStore = 62, oAccessChain = 65, oDecorate = 71, oExtractDyn = 77, oConstruct = 80, oExtract = 81, oBitcast = 124, oIAdd = 128, oFAdd = 129, oIMul = 132,
       oFMul = 133, oUMod = 137, oSelect = 169, oFOrdGE = 190, oShr = 194, oShl = 196, oOr = 197, oAnd = 199, oBitFieldU = 203, oBarrier = 224, oLabel = 248 };
enum { scOutput = 3, scPrivate = 6, scFunction = 7, xFract = 10, xUMin = 38, xFma = 50, OutputVertices = 26 };
enum { MAXV = 8, MAXP = 128, ROWS = 8, CORNERS = 8, ALONE = 10 };   // ALONE: the most words a vertex that 1 is made for where 2 is not

typedef struct { uint32_t *w; size_t n, cap; int bad; } vec;
static void put(vec *v, uint32_t x) {
    if (v->n == v->cap) { size_t c = v->cap ? 2 * v->cap : 256; uint32_t *p = realloc(v->w, c * 4); if (!p) { v->bad = 1; return; } v->w = p; v->cap = c; }
    v->w[v->n++] = x;
}
static void put_n(vec *v, const uint32_t *x, size_t n) { for (size_t i = 0; i < n; i++) put(v, x[i]); }

typedef struct {
    const uint32_t *w; size_t nw; uint32_t bound, next;
    uint32_t *at; int n;        // the instructions' word offsets
    int *def;                   // id -> the instruction that makes it, -1 none
    uint32_t copy, store_fn, main_fn, glsl, u32, i32, f32, b;   // mesh_vertex_copy, mesh_plane_store, the entry point, the types
    int fn0;                    // the first OpFunction
    vec decl;                   // new constants
    uint32_t *memo;             // clone: id -> its copy (0 none)
    uint32_t nmemo;
} mod;
#define W(i) (m->w + m->at[i])
#define OP(i) (int)(W(i)[0] & 0xffff)
#define LEN(i) (W(i)[0] >> 16)
static int dop(const mod *m, uint32_t id) { return id < m->bound && m->def[id] >= 0 ? OP(m->def[id]) : -1; }
static const uint32_t *dw(const mod *m, uint32_t id) { return W(m->def[id]); }
static uint32_t strip(const mod *m, uint32_t id) { while (dop(m, id) == oBitcast) id = dw(m, id)[3]; return id; }
static int cval(const mod *m, uint32_t id, uint32_t *v) { if (dop(m, id) != oConstant || LEN(m->def[id]) != 4) return 0; *v = dw(m, id)[3]; return 1; }
static int has_result(int op) {   // the instructions of a function that make no value
    return !(op == oStore || op == 63 || op == 64 || op == oBarrier || op == 225 || op == 228 || op == 99 || (op >= 246 && op <= 247) || (op >= 249 && op <= 255) || op == oFunctionEnd || op == 5295 || op == 8 || op == 317 || op == 0);
}
// Whether word k of an instruction is an id. For the instructions a clone meets; the others only as an upper bound (a literal taken for an id adds a false dependence)
static int is_id(int op, uint32_t k) {
    switch (op) {
    case oExtInst: return k != 4;
    case oExtract: return k <= 3;
    case oLoad: return k <= 3;
    case oStore: return k <= 2;
    case oConstant: case 50: return k <= 2;
    default: return 1;
    }
}
static int has_name(const uint32_t *x, uint32_t len, uint32_t k, const char *s) { size_t n = strlen(s) + 1; return (len - k) * 4 >= n && !memcmp(x + k, s, n); }
static void mod_free(mod *m) { free(m->at); free(m->def); free(m->memo); free(m->decl.w); }
static int mod_read(mod *m, const uint32_t *w, size_t nw) {
    memset(m, 0, sizeof *m); if (nw < 6 || w[0] != 0x07230203 || w[3] > 1u << 22) return 0;
    m->w = w; m->nw = nw; m->bound = m->next = w[3]; m->fn0 = -1;
    m->at = malloc(nw * sizeof *m->at); m->def = malloc(m->bound * sizeof *m->def); m->nmemo = m->bound; m->memo = calloc(m->bound, 4);
    if (!m->at || !m->def || !m->memo) return 0;
    for (uint32_t i = 0; i < m->bound; i++) m->def[i] = -1;
    for (size_t p = 5; p < nw;) {
        uint32_t len = w[p] >> 16; int op = (int)(w[p] & 0xffff); const uint32_t *x = w + p; if (!len || len > nw - p) return 0;
        int i = m->n; m->at[m->n++] = (uint32_t)p; p += len; uint32_t r = 0;
        if (op == oName && len > 2) { if (has_name(x, len, 2, "mesh_vertex_copy")) m->copy = x[1]; else if (has_name(x, len, 2, "mesh_plane_store")) m->store_fn = x[1]; continue; }
        if (op == oEntryPoint && len > 3) { if (m->main_fn) return 0; m->main_fn = x[2]; continue; }
        if (op == oExtInstImport && len > 2) { if (has_name(x, len, 2, "GLSL.std.450")) m->glsl = x[1]; r = x[1]; }
        else if (op >= 19 && op <= 39) r = x[1];
        else if (op >= 41 && op <= 52 && len > 2) r = x[2];
        else if (op == oFunction && m->fn0 < 0) m->fn0 = i;
        if (op == oVariable || (m->fn0 >= 0 && len > 2 && has_result(op) && op != oLabel)) r = x[2];
        if (op == oLabel && len > 1) r = x[1];
        if (op == oTypeInt && len == 4 && x[2] == 32) { if (x[3]) m->i32 = x[1]; else m->u32 = x[1]; }
        if (op == 22 && len >= 3 && x[2] == 32) m->f32 = x[1];
        if (op == oTypeBool) m->b = x[1];
        if (r) { if (r >= m->bound) return 0; m->def[r] = i; }
    }
    return m->copy && m->store_fn && m->main_fn && m->glsl && m->u32 && m->i32 && m->f32 && m->b && m->fn0 >= 0 && m->def[m->copy] >= 0 && m->def[m->store_fn] >= 0 && m->def[m->main_fn] >= 0;
}
static uint32_t con(mod *m, uint32_t t, uint32_t v) {
    for (int i = 0; i < m->fn0; i++) if (OP(i) == oConstant && LEN(i) == 4 && W(i)[1] == t && W(i)[3] == v) return W(i)[2];
    for (size_t p = 0; p + 4 <= m->decl.n; p += 4) if (m->decl.w[p + 1] == t && m->decl.w[p + 3] == v) return m->decl.w[p + 2];
    uint32_t id = m->next++; put(&m->decl, 4u << 16 | oConstant); put(&m->decl, t); put(&m->decl, id); put(&m->decl, v); return id;
}
static uint32_t confl(mod *m, float f) { uint32_t v; memcpy(&v, &f, 4); return con(m, m->f32, v); }
static uint32_t em(mod *m, vec *o, int op, uint32_t t, int n, const uint32_t *a) { uint32_t id = m->next++; put(o, (uint32_t)(n + 3) << 16 | (uint32_t)op); put(o, t); put(o, id); put_n(o, a, (size_t)n); return id; }
static uint32_t em1(mod *m, vec *o, int op, uint32_t t, uint32_t a) { return em(m, o, op, t, 1, &a); }
static uint32_t em2(mod *m, vec *o, int op, uint32_t t, uint32_t a, uint32_t b) { uint32_t x[2] = {a, b}; return em(m, o, op, t, 2, x); }
// A copy of instruction def[id] and of what it is made of between the instructions lo and hi, with the ids memo knows in place of theirs. Only values without a side
// effect; fail: something else
static uint32_t clone(mod *m, vec *o, uint32_t id, int lo, int hi, int depth, int *fail) {
    if (id >= m->bound) return id;
    if (m->memo[id]) return m->memo[id];
    int i = m->def[id]; if (i < lo || i >= hi) return id;
    int op = OP(i); uint32_t len = LEN(i);
    if (depth > 200 || !(op == oBitcast || op == oExtInst || op == oAccessChain || op == oConstruct || op == oExtract || (op >= 109 && op <= 151) || (op >= 164 && op <= 205)) || len > 16) { *fail = 1; return id; }
    uint32_t x[16]; memcpy(x, W(i), len * 4); int same = 1;
    for (uint32_t k = 3; k < len; k++) if (is_id(op, k)) { uint32_t c = clone(m, o, x[k], lo, hi, depth + 1, fail); if (c != x[k]) { same = 0; x[k] = c; } }
    (void)same;
    x[2] = m->next++; put_n(o, x, len); m->memo[id] = x[2]; return x[2];
}
static int block_start(const mod *m, int i) { while (i > 0 && OP(i) != oLabel) i--; return i; }
static int block_end(const mod *m, int i) { while (i < m->n && !(OP(i) >= 246 && OP(i) <= 255 && OP(i) != oLabel)) i++; return i; }
static int fn_end(const mod *m, int i) { while (i < m->n && OP(i) != oFunctionEnd) i++; return i; }

// ---------- 2. One probe ----------
typedef struct { int corner, row, word; } prow;   // a value of a probe's row; corner -1: none
typedef struct { mod *m; int lo, hi; uint32_t load_fn, arr; uint32_t words; uint32_t pick; uint32_t *own; } pctx;   // own: a load of arr -> the call it belongs to
// A word of the row that names the probes: 0-3, -1 none. words: the call that reads it
static int word_of(pctx *c, uint32_t id, uint32_t *call) {
    mod *m = c->m; id = strip(m, id); int op = dop(m, id);
    if (op == oCall && dw(m, id)[3] == c->load_fn) { *call = id; return 0; }
    if (op == oLoad && c->own[id]) { uint32_t k; const uint32_t *p = dw(m, dw(m, id)[3]); if (!cval(m, p[4], &k) || k > 2) return -1; *call = c->own[id]; return (int)k + 1; }
    return -1;
}
// b = (first + (16 bits of a word)) x stride: which half of which word, 0-7; *or_id: the 16 bits
static int corner_of(pctx *c, uint32_t b, uint32_t *call, uint32_t *or_id) {
    mod *m = c->m; b = strip(m, b); if (dop(m, b) != oIMul) return -1;
    for (int s = 3; s <= 4; s++) {
        uint32_t y = strip(m, dw(m, b)[s]); if (dop(m, y) != oIAdd) continue;
        for (int t = 3; t <= 4; t++) {
            uint32_t z = strip(m, dw(m, y)[t]); if (dop(m, z) != oOr) continue;
            uint32_t q = strip(m, dw(m, z)[3]); if (dop(m, q) != oAnd) continue;
            q = strip(m, dw(m, q)[3]); if (dop(m, q) != oBitFieldU) continue;
            uint32_t off; if (!cval(m, dw(m, q)[4], &off) || (off != 0 && off != 16)) continue;
            int k = word_of(c, dw(m, q)[3], call); if (k < 0) continue;
            *or_id = z; return 2 * k + (off ? 1 : 0);
        }
    }
    return -1;
}
// a = (b [+ row]) x 16 + root's low word
static int addr_of(pctx *c, uint32_t a, int *row, uint32_t *call, uint32_t *or_id) {
    mod *m = c->m; a = strip(m, a); if (dop(m, a) != oIAdd) return -1;
    uint32_t v, p = strip(m, dw(m, a)[3]); if (dop(m, p) != oIMul || !cval(m, dw(m, p)[4], &v) || v != 16) return -1;
    uint32_t x = strip(m, dw(m, p)[3]); *row = 0;
    if (dop(m, x) == oIAdd) { if (!cval(m, dw(m, x)[4], &v) || v >= ROWS) return -1; *row = (int)v; x = strip(m, dw(m, x)[3]); }
    return corner_of(c, x, call, or_id);
}
static int private_array(const mod *m, uint32_t ptr) {   // an access chain into a Private variable: the variable
    if (dop(m, ptr) != oAccessChain || LEN(m->def[ptr]) != 5) return 0;
    uint32_t v = dw(m, ptr)[3]; return dop(m, v) == oVariable && dw(m, v)[3] == scPrivate ? (int)v : 0;
}
static uint32_t *finish(mod *m, const vec *body, size_t *out) {   // the header with the new bound, then body
    (void)out; uint32_t *r = malloc((body->n + 5) * 4); if (!r) return NULL;
    memcpy(r, m->w, 20); r[3] = m->next; memcpy(r + 5, body->w, body->n * 4); *out = body->n + 5; return r;
}
static uint32_t *one_probe(const uint32_t *w, size_t nw, size_t *out, char *err, size_t errn) {
    mod M, *m = &M; uint32_t *res = NULL, *own = NULL, *V4 = NULL; prow *pr = NULL; uint8_t *dep = NULL, *fate = NULL; vec A = {0}, B = {0}, S = {0}, O = {0};
    if (!mod_read(m, w, nw)) goto done;
    own = calloc(m->bound, 4); pr = malloc(m->bound * sizeof *pr); dep = calloc(m->bound, 1); fate = calloc((size_t)m->n, 1); if (!own || !pr || !dep || !fate) goto done;
    // The block: the one with the most calls of one function (int, int) -> int that also leaves words in a Private array
    int lo = -1, hi = 0, best = 0; uint32_t fn = 0;
    for (int i = m->fn0, s = -1, k = 0; i < m->n; i++) {
        if (OP(i) == oLabel) { s = i; k = 0; }
        if (s >= 0 && OP(i) == oCall && LEN(i) == 6 && W(i)[1] == m->i32) { if (++k > best) { best = k; lo = s; fn = W(i)[3]; } }
    }
    if (best < 7 * CORNERS) goto done;
    hi = block_end(m, lo + 1);
    pctx c = {m, lo, hi, fn, 0, 0, 0, own}; uint32_t last = 0;
    for (int i = lo + 1; i < hi; i++) {
        if (OP(i) == oCall && W(i)[3] == fn) last = W(i)[2];
        else if (OP(i) == oLoad && last) { uint32_t v = (uint32_t)private_array(m, W(i)[3]); if (v && (!c.arr || v == c.arr)) { c.arr = v; own[W(i)[2]] = last; } }
    }
    if (!c.arr) goto done;
    for (uint32_t i = 0; i < m->bound; i++) pr[i].corner = -1;
    // The probes' rows
    uint32_t call7[ROWS] = {0}, names = 0, or0 = 0; int seen = 0;
    for (int i = lo + 1; i < hi; i++) if (OP(i) == oCall && W(i)[3] == fn) {
        int row; uint32_t call, oid; int k = addr_of(&c, W(i)[4], &row, &call, &oid); if (k < 0) continue;
        if (!row || (names && names != call)) goto done;
        for (uint32_t j = 0; j < m->bound; j++) if (pr[j].corner == k && pr[j].row == row) goto done;
        names = call; pr[W(i)[2]] = (prow){k, row, 0}; dep[W(i)[2]] = 1; fate[i] = 1; seen++;
        if (!k) { call7[row] = W(i)[2]; if (or0 && or0 != oid) goto done; or0 = oid; }
    }
    if (seen != 7 * CORNERS || !names || !or0) goto done;
    uint32_t nm[4] = {names};
    for (int i = lo + 1; i < hi; i++) {   // their words, and the bitcasts of them
        if (OP(i) == oLoad && own[W(i)[2]]) {
            uint32_t k; if (!cval(m, dw(m, W(i)[3])[4], &k) || k > 2) goto done;
            if (own[W(i)[2]] == names) nm[k + 1] = W(i)[2];
            prow p = pr[own[W(i)[2]]]; if (p.corner >= 0) { p.word = (int)k + 1; pr[W(i)[2]] = p; dep[W(i)[2]] = 1; fate[i] = 1; }
        } else if (OP(i) == oBitcast && pr[W(i)[3]].corner >= 0) { pr[W(i)[2]] = pr[W(i)[3]]; dep[W(i)[2]] = 1; fate[i] = 1; }
    }
    if (!nm[1] || !nm[2] || !nm[3]) goto done;
    // Each row's word times its probe's weight, summed over the probes in a chain of a product and fused products: the weights, and each chain's last value
    uint32_t wt[CORNERS] = {0}, fin[ROWS][4] = {{0}}; int cnt[ROWS][4] = {{0}};
    for (int i = lo + 1; i < hi; i++) {
        const uint32_t *x = W(i); uint32_t a, b, sum = 0;
        for (uint32_t k = 3; k < LEN(i); k++) if (is_id(OP(i), k) && x[k] < m->bound && pr[x[k]].corner >= 0 && !(OP(i) == oBitcast || (OP(i) == oFMul && k == 3) || (OP(i) == oExtInst && x[4] == xFma && k == 5))) goto done;
        if (OP(i) == oFMul && pr[x[3]].corner >= 0) { a = x[3]; b = x[4]; }
        else if (OP(i) == oExtInst && x[3] == m->glsl && x[4] == xFma && pr[x[5]].corner >= 0) { a = x[5]; b = x[6]; sum = x[7]; }
        else continue;
        prow p = pr[a]; if (x[1] != m->f32 || (wt[p.corner] && wt[p.corner] != b) || fin[p.row][p.word] != sum) goto done;
        wt[p.corner] = b; fin[p.row][p.word] = x[2]; cnt[p.row][p.word]++; dep[x[2]] = 1; fate[i] = 1;
    }
    for (int r = 1; r < ROWS; r++) for (int k = 0; k < 4; k++) if (cnt[r][k] != CORNERS) goto done;
    // A partial sum is used by the next of its chain only
    for (int i = lo + 1; i < m->n; i++) if (!fate[i]) for (uint32_t k = 1; k < LEN(i); k++) if (is_id(OP(i), k) && W(i)[k] < m->bound && dep[W(i)[k]] && m->def[W(i)[k]] > lo && fate[m->def[W(i)[k]]]) {
        int f = 0; for (int r = 1; r < ROWS; r++) for (int q = 0; q < 4; q++) f |= fin[r][q] == W(i)[k];
        if (!f && has_result(OP(i)) && k == 2) continue;
        if (!f) goto done;
    }
    // What does not need the rows first, in its order; then the pick; then the rest
    int side = 0;
    for (int i = lo + 1; i < hi; i++) {
        if (fate[i]) continue;
        const uint32_t *x = W(i); int op = OP(i), late = 0;
        if (!has_result(op) || (op >= 227 && op <= 242) || (op == oCall && x[1] != m->i32 && dop(m, x[1]) != oTypeVector)) { side = 1; late = 1; }
        for (uint32_t k = 3; k < LEN(i) && !late; k++) if (is_id(op, k) && x[k] < m->bound && dep[x[k]]) late = 1;
        if (side && (op == oLoad || op == oCall)) late = 1;
        if (late && own[x[2]] && op == oLoad) goto done;
        if (late && has_result(op)) dep[x[2]] = 1;
        put_n(late ? &B : &A, x, LEN(i));
    }
    for (int k = 0; k < CORNERS; k++) if (!wt[k] || dep[wt[k]]) goto done;
    for (int k = 0; k < 4; k++) if (dep[nm[k]]) goto done;
    uint32_t v4 = 0; for (int i = 0; i < m->fn0; i++) if (OP(i) == oTypeVector && W(i)[2] == m->u32 && W(i)[3] == 4) v4 = W(i)[1];
    if (!v4) goto done;
    static const float mul[CORNERS] = {13.7f, 37.3f, 61.9f, 87.1f, 111.7f, 136.3f, 161.9f, 187.3f};
    uint32_t cum[CORNERS], h = 0, one = con(m, m->u32, 1), zero = con(m, m->u32, 0), n = 0;
    for (int k = 0; k < CORNERS; k++) {
        cum[k] = k ? em2(m, &S, oFAdd, m->f32, cum[k - 1], wt[k]) : wt[0];
        uint32_t t = em2(m, &S, oFMul, m->f32, wt[k], confl(m, mul[k])); h = k ? em2(m, &S, oFAdd, m->f32, h, t) : t;
    }
    { uint32_t x[3] = {m->glsl, xFract, h}; h = em(m, &S, oExtInst, m->f32, 3, x); }
    h = em2(m, &S, oFMul, m->f32, h, cum[7]);
    for (int k = 0; k < CORNERS - 1; k++) {
        uint32_t x[3] = {em2(m, &S, oFOrdGE, m->b, h, cum[k]), one, zero}, s = em(m, &S, oSelect, m->u32, 3, x);
        n = k ? em2(m, &S, oIAdd, m->u32, n, s) : s;
    }
    uint32_t v[4]; for (int k = 0; k < 4; k++) v[k] = dw(m, nm[k])[1] == m->u32 ? nm[k] : em1(m, &S, oBitcast, m->u32, nm[k]);
    uint32_t vv = em(m, &S, oConstruct, v4, 4, v), wd = em2(m, &S, oExtractDyn, m->u32, vv, em2(m, &S, oShr, m->u32, n, one));
    uint32_t sh = em2(m, &S, oShl, m->u32, em2(m, &S, oAnd, m->u32, n, one), con(m, m->u32, 4));
    uint32_t ix = em2(m, &S, oAnd, m->u32, em2(m, &S, oShr, m->u32, wd, sh), con(m, m->u32, 0xffff)), t0 = dw(m, or0)[1];
    m->memo[or0] = t0 == m->u32 ? ix : em1(m, &S, oBitcast, t0, ix);
    // Probe 0's addresses with the picked probe's number: what depends on it is made again, the rest is there already
    dep[or0] = 2;
    for (int i = m->def[or0] + 1; i < hi; i++) if (has_result(OP(i))) for (uint32_t k = 3; k < LEN(i); k++) if (is_id(OP(i), k) && W(i)[k] < m->bound && (dep[W(i)[k]] & 2)) dep[W(i)[2]] |= 2;
    for (uint32_t i = 0; i < m->bound; i++) if (!m->memo[i] && m->def[i] > lo && m->def[i] < hi && !(dep[i] & 2)) m->memo[i] = i;
    uint32_t pt = 0; for (int i = lo + 1; i < hi && !pt; i++) if (OP(i) == oLoad && own[W(i)[2]]) pt = dw(m, W(i)[3])[1];
    for (int r = 1; r < ROWS; r++) {
        int f = 0; const uint32_t *x = W(m->def[call7[r]]); uint32_t a[3] = {fn, clone(m, &S, x[4], lo, hi, 0, &f), clone(m, &S, x[5], lo, hi, 0, &f)}; if (f) goto done;
        uint32_t q[4]; q[0] = em(m, &S, oCall, m->i32, 3, a);
        for (uint32_t k = 1; k < 4; k++) { uint32_t p[2] = {c.arr, con(m, m->i32, k - 1)}; q[k] = em1(m, &S, oLoad, m->u32, em(m, &S, oAccessChain, pt, 2, p)); }
        for (int k = 0; k < 4; k++) { uint32_t g = em1(m, &S, oBitcast, m->f32, q[k]); put(&S, 5u << 16 | oFMul); put(&S, m->f32); put(&S, fin[r][k]); put(&S, g); put(&S, cum[7]); }
    }
    for (int i = 0; i < m->n; i++) {
        if (i == m->fn0) put_n(&O, m->decl.w, m->decl.n);
        if (i == lo + 1) { put_n(&O, A.w, A.n); put_n(&O, S.w, S.n); put_n(&O, B.w, B.n); }
        if (i <= lo || i >= hi) put_n(&O, W(i), LEN(i));
    }
    if (A.bad || B.bad || S.bad || O.bad || m->decl.bad) { snprintf(err, errn, "out of memory"); goto done; }
    res = finish(m, &O, out);
done:
    mod_free(m); free(own); free(pr); free(dep); free(fate); free(V4); free(A.w); free(B.w); free(S.w); free(O.w); return res;
}

// ---------- 1. Direct ----------
// An index of mesh_vertex_copy as the entry point makes it: vertex x planes + plane
static int copy_index(const mod *m, uint32_t i, uint32_t *v, uint32_t *plane) {
    uint32_t k; *plane = 0;
    if (dop(m, i) == oIAdd) { if (!cval(m, dw(m, i)[4], plane)) return 0; i = dw(m, i)[3]; }
    if (dop(m, i) != oIMul || !cval(m, dw(m, i)[4], &k)) return 0;
    *v = dw(m, i)[3]; return *plane < MAXP;
}
// A vertex number as (a function's variable or a value) + a constant; *from: the first of the loads it was read with, if that is earlier. Two loads of one variable are the
// same number as long as nothing writes it between them (direct() looks)
static void number(const mod *m, uint32_t v, uint32_t *var, uint32_t *add, int *from) {
    uint32_t k; v = strip(m, v); *add = 0;
    if (dop(m, v) == oIAdd && cval(m, dw(m, v)[4], &k)) { *add = k; v = strip(m, dw(m, v)[3]); }
    if (dop(m, v) == oLoad) { if (m->def[v] < *from) *from = m->def[v]; v = dw(m, v)[3]; }
    *var = v;
}
// The first argument of mesh_plane_store as the translated store makes it: ((v >> 5) x chunk x 4 + (124 & v << 2) + 128 x plane) >> 2
static int plane_arg(const mod *m, uint32_t a, uint32_t chunk, uint32_t *v, uint32_t *plane, int *from) {
    uint32_t k, o = 0; a = strip(m, a); if (dop(m, a) != oShr || !cval(m, dw(m, a)[4], &k) || k != 2) return 0;
    a = strip(m, dw(m, a)[3]); if (dop(m, a) != oIAdd) return 0;
    if (cval(m, dw(m, a)[4], &k)) { o = k; a = strip(m, dw(m, a)[3]); if (dop(m, a) != oIAdd) return 0; }
    uint32_t p = strip(m, dw(m, a)[3]), q = strip(m, dw(m, a)[4]);
    if (dop(m, p) != oIMul || !cval(m, dw(m, p)[4], &k) || k != chunk * 4 || dop(m, q) != oAnd || o % 128) return 0;
    p = strip(m, dw(m, p)[3]); if (dop(m, p) != oShr || !cval(m, dw(m, p)[4], &k) || k != 5) return 0;
    *v = strip(m, dw(m, p)[3]);
    uint32_t s = strip(m, dw(m, q)[4]), c = strip(m, dw(m, q)[3]); if (cval(m, s, &k)) { uint32_t t = s; s = c; c = t; }
    if (!cval(m, c, &k) || k != 124 || dop(m, s) != oShl || !cval(m, dw(m, s)[4], &k) || k != 2) return 0;
    uint32_t v1, a1, v2, a2; number(m, *v, &v1, &a1, from); number(m, dw(m, s)[3], &v2, &a2, from); if (v1 != v2 || a1 != a2) return 0;
    *plane = o / 128; return *plane < MAXP;
}
typedef struct { uint32_t var, add, v; int from; uint32_t val[MAXP]; int at[MAXP]; } vtx;   // a vertex the block stores: its number (a variable's value + add), each plane's value and call
typedef struct { int at; vec v; } ins_t;
// The highest instruction at which a plane that value id is made of (in the entry point, through loads of the copy) is stored; *hit: any plane
static void planes_of(const mod *m, uint32_t id, int lo, int hi, const uint8_t *cl, const vtx *g, int *at, int *hit, int depth) {
    if (id >= m->bound || m->def[id] < lo || m->def[id] >= hi || depth > 60) return;
    const uint32_t *x = dw(m, id); int op = dop(m, id);
    if (op == oLoad) { uint32_t v, p; if (x[3] < m->bound && cl[x[3]] && copy_index(m, dw(m, x[3])[4], &v, &p)) { *hit = 1; if (g && g->val[p] && g->at[p] > *at) *at = g->at[p]; } return; }
    for (uint32_t k = 3; k < LEN(m->def[id]); k++) if (is_id(op, k)) planes_of(m, x[k], lo, hi, cl, g, at, hit, depth + 1);
}
static uint32_t *direct(const uint32_t *w, size_t nw, uint32_t most, size_t *out, char *err, size_t errn) {
    mod M, *m = &M; uint32_t *res = NULL; uint8_t *drop = NULL, *cl = NULL, *gone = NULL; vtx *g = NULL; ins_t *ins = NULL; int nins = 0; vec O = {0};
    if (!mod_read(m, w, nw)) goto done;
    drop = calloc((size_t)m->n, 1); cl = calloc(m->bound, 1); gone = calloc(m->bound, 1); g = calloc(MAXV, sizeof *g); ins = calloc(MAXV * 33, sizeof *ins); if (!drop || !cl || !gone || !g || !ins) goto done;
    int m0 = m->def[m->main_fn], m1 = fn_end(m, m0), s0 = m->def[m->store_fn], s1 = fn_end(m, s0); uint32_t chunk = 0, maxv = 0, lid = 0, init[MAXP] = {0};
    for (int i = s0; i < s1 && !chunk; i++) if (OP(i) == oUMod) cval(m, W(i)[4], &chunk);
    for (int i = 0; i < m->fn0; i++) if (OP(i) == oExecutionMode && LEN(i) == 4 && W(i)[2] == OutputVertices) maxv = W(i)[3];
    int bar[2], nb = 0;
    for (int i = m0; i < m1; i++) {
        if (OP(i) == oBarrier) { if (nb == 2) goto done; bar[nb++] = i; }
        if (OP(i) == oAccessChain && W(i)[3] == m->copy) { if (LEN(i) != 5) goto done; cl[W(i)[2]] = 1; }
    }
    if (nb != 2 || !chunk || !maxv) goto done;
    for (int i = m0; i < bar[0]; i++) if (OP(i) == oStore && cl[W(i)[1]]) { uint32_t v, p; if (!copy_index(m, dw(m, W(i)[1])[4], &v, &p)) goto done; if (init[p] && init[p] != W(i)[2]) goto done; init[p] = W(i)[2]; if (!lid) lid = v; }
    { uint32_t k = 0; for (uint32_t p = 0; p < MAXP; p++) k += init[p] != 0; if (k > most) goto done; }
    if (!lid || m->def[lid] < m0 || dop(m, lid) != oLoad) goto done;
    // The program's stores, all in one block
    int ng = 0, blk = -1, last = -1;
    for (int i = m->fn0; i < m->n; i++) {
        if (i >= s0 && i <= s1) continue;
        if (i >= m0 && i <= m1) { if (OP(i) == oCall && W(i)[3] == m->store_fn) goto done; continue; }
        for (uint32_t k = 1; k < LEN(i); k++) if (is_id(OP(i), k) && W(i)[k] == m->copy) goto done;
        if (OP(i) != oCall || W(i)[3] != m->store_fn) continue;
        int b = block_start(m, i); if (blk >= 0 && b != blk) goto done; blk = b; last = i;
        uint32_t v, p, var, add; int from = i; if (LEN(i) != 6 || !plane_arg(m, W(i)[4], chunk, &v, &p, &from)) goto done;
        number(m, v, &var, &add, &from); if (dop(m, var) == oVariable && dw(m, var)[3] != scFunction) goto done;
        int q = 0; while (q < ng && (g[q].var != var || g[q].add != add)) q++;
        if (q == ng) { if (ng == MAXV) goto done; g[ng].var = var; g[ng].add = add; g[ng].from = from; g[ng++].v = v; }
        if (from < g[q].from) g[q].from = from;
        if (g[q].val[p]) goto done;   // (stored twice: which one is last would matter)
        g[q].val[p] = W(i)[5]; g[q].at[p] = i; drop[i] = 1;
    }
    if (!ng) goto done;
    for (int q = 0; q < ng; q++) {   // every plane of every vertex, the vertex's number the same at each
        for (uint32_t p = 0; p < MAXP; p++) if (!init[p] != !g[q].val[p]) goto done;
        if (dop(m, g[q].var) == oVariable && g[q].from < blk) goto done;   // (read in another block: what lies between is not looked at)
        for (int i = g[q].from; i <= last; i++) if (OP(i) == oStore && W(i)[1] == g[q].var) goto done;
    }
    // Each vertex's outputs: the entry point's stores for the thread's first vertex, with the values stored in place of the loads
    for (int q = 0; q < ng; q++) {
        int f = 0; for (uint32_t i = 0; i < m->nmemo; i++) m->memo[i] = 0;
        ins_t *e = &ins[nins++]; e->at = last; for (uint32_t p = 0; p < MAXP; p++) if (g[q].val[p] && g[q].at[p] < e->at) e->at = g[q].at[p];
        if (m->def[g[q].v] >= e->at) goto done;
        uint32_t v = dw(m, g[q].v)[1] == m->u32 ? g[q].v : em1(m, &e->v, oBitcast, m->u32, g[q].v), a[4] = {m->glsl, xUMin, v, con(m, m->u32, maxv - 1)};
        m->memo[lid] = em(m, &e->v, oExtInst, m->u32, 4, a);
        for (int i = m0; i < m1; i++) if (OP(i) == oLoad && cl[W(i)[3]]) { uint32_t u, p; if (!copy_index(m, dw(m, W(i)[3])[4], &u, &p)) goto done; if (u == lid) { if (!g[q].val[p]) goto done; m->memo[W(i)[2]] = g[q].val[p]; } }
        uint32_t keep = m->memo[lid]; int no = 0;
        for (int i = bar[1]; i < m1; i++) {
            if (OP(i) != oStore) continue;
            const uint32_t *x = W(i); int at = 0, hit = 0; planes_of(m, x[2], m0, m1, cl, &g[q], &at, &hit, 0); if (!hit) continue;
            if (dop(m, x[1]) != oAccessChain || dop(m, dw(m, x[1])[3]) != oVariable || dw(m, dw(m, x[1])[3])[3] != scOutput) goto done;
            if (dw(m, x[1])[4] != lid) continue;
            if (nins == MAXV * 33) goto done;
            for (uint32_t j = 0; j < m->nmemo; j++) if (m->memo[j] >= m->bound && j != lid) m->memo[j] = 0;   // (an earlier store's clones may stand after this one's place)
            m->memo[lid] = keep; ins_t *s = &ins[nins++]; s->at = at;
            uint32_t pp = clone(m, &s->v, x[1], m0, m1, 0, &f), vv = clone(m, &s->v, x[2], m0, m1, 0, &f); if (f) goto done;
            put(&s->v, 3u << 16 | oStore); put(&s->v, pp); put(&s->v, vv); no++;
        }
        if (!no) goto done;
    }
    // The copy goes: its variable, what the entry point does with it, and mesh_plane_store
    gone[m->copy] = gone[m->store_fn] = 1; drop[m->def[m->copy]] = 1;
    for (int i = s0; i <= s1; i++) { drop[i] = 1; if (has_result(OP(i)) && OP(i) != oLabel && LEN(i) > 2) gone[W(i)[2]] = 1; if (OP(i) == oLabel) gone[W(i)[1]] = 1; }
    for (int i = m0; i < m1; i++) {
        int d = 0; for (uint32_t k = 1; k < LEN(i); k++) if (is_id(OP(i), k) && W(i)[k] < m->bound && gone[W(i)[k]]) d = 1;
        if (!d) continue;
        if (OP(i) == oStore) drop[i] = 1; else if (has_result(OP(i)) && OP(i) != oCall && OP(i) != oLabel) { drop[i] = 1; gone[W(i)[2]] = 1; } else goto done;
    }
    for (int i = 0; i < m->fn0; i++) if ((OP(i) == oName || OP(i) == oDecorate) && gone[W(i)[1]]) drop[i] = 1;
    for (int i = 0; i < m->n; i++) {
        if (i == m->fn0) put_n(&O, m->decl.w, m->decl.n);
        for (int j = 0; j < nins; j++) if (ins[j].at == i) { put_n(&O, ins[j].v.w, ins[j].v.n); if (ins[j].v.bad) O.bad = 1; }
        if (drop[i]) continue;
        if (OP(i) == oEntryPoint) {   // its interface without the copy
            size_t at = O.n; const uint32_t *x = W(i); uint32_t k = 3; while (k < LEN(i) && !(!(x[k] >> 24) || !(x[k] >> 16 & 0xff) || !(x[k] >> 8 & 0xff) || !(x[k] & 0xff))) k++;
            put_n(&O, x, k + 1); for (k++; k < LEN(i); k++) if (x[k] != m->copy) put(&O, x[k]);
            if (!O.bad) O.w[at] = (uint32_t)(O.n - at) << 16 | oEntryPoint;
            continue;
        }
        put_n(&O, W(i), LEN(i));
    }
    if (O.bad || m->decl.bad) { snprintf(err, errn, "out of memory"); goto done; }
    res = finish(m, &O, out);
done:
    mod_free(m); free(drop); free(cl); free(gone); free(g); if (ins) for (int i = 0; i < MAXV * 33; i++) free(ins[i].v.w); free(ins); free(O.w); return res;
}

uint32_t *vka_spv_mesh_lean(const uint32_t *w, size_t nw, int forms, size_t *out_nw, int *did, char *err, size_t errn) {
    *did = 0; if (errn) err[0] = 0;
    size_t n1 = 0, n2 = 0; uint32_t *a = forms & 2 ? one_probe(w, nw, &n1, err, errn) : NULL, *b = forms & 1 ? direct(a ? a : w, a ? n1 : nw, a ? MAXP : ALONE, &n2, err, errn) : NULL;
    if (a && b) *did = 3; else if (b) *did = 1; else if (a) *did = 2;
    if (b) { free(a); *out_nw = n2; return b; }
    *out_nw = n1; return a;
}
