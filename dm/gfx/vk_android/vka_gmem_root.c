// Raw global memory loads through one loaded pointer: the pool looked up once a pointer (vka_spv_gmem_root). Plain C, no Vulkan: dm/gfx/tests/test_vk_gmem_root.py.
//
// A guest shader that reads memory at an address it loaded (docs/reference/shaders.md, Global memory at an address loaded from memory) calls a helper for each load: is the
// address in the pool of the last access (six words of the table read), else the 2 MiB chunk's hint, else a 13-step search; then the word or the four words are read. The
// driver inlines every call. Ocarina of Time's rocks interpolate a light probe grid per vertex, 70 such loads, 64 of them at one pointer plus an index: 279 branches and 79
// loops, and Turnip's ir3 spills what lives across them: 110-220 ns a vertex, where the same rock drawn with a shader without them takes 2.
//
// Every one of those addresses is P + offset, P a pointer the shader read once, and what a pointer leads to lies in the pool the pointer is in: an NVN buffer never spans two
// pools. So P is looked up once, right where it is loaded, and each load is the device address of that pool plus the offset from the pool's start, held inside the pool by an
// unsigned minimum: no table read, no branch. A pointer in no pool leads to the table's sink, which reads zeros, as the helper answers 0.
// What differs from the helper: an address outside P's pool reads that pool's last words, where the helper gave another pool's words or 0. A guest shader that does that reads
// past its buffer on the console too.
//
// The loads are where the translator put the shader's code: in main, or, in a task and a mesh shader, in a function main calls. Ocarina of Time's short grass makes 73 in its mesh
// shader. There a pointer's word also passes through a Function variable stored once and loaded again at every use: such a load is the value stored (forward).
#include "vka_gmem_root.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { oExtInstImport = 11, oExtInst = 12, oEntryPoint = 15, oTypeBool = 20, oTypeInt = 21, oTypeVector = 23, oTypeArray = 28, oTypePointer = 32, oTypeFunction = 33, oConstant = 43,
       oFunction = 54, oParameter = 55, oFunctionEnd = 56, oCall = 57, oVariable = 59, oLoad = 61, oStore = 62, oCopyMemory = 63, oAccessChain = 65, oDecorate = 71, oConstruct = 80,
       oExtract = 81, oCopyObject = 83, oConvertUToPtr = 120, oBitcast = 124, oIAdd = 128, oISub = 130, oIMul = 132, oUMulExt = 151, oLogicalOr = 166, oLogicalAnd = 167, oSelect = 169,
       oIEqual = 170, oINotEqual = 171, oULess = 176, oULessEq = 178, oShr = 194, oShl = 196, oOr = 197, oAnd = 199, oPhi = 245, oLoopMerge = 246, oSelectionMerge = 247, oLabel = 248,
       oBranch = 249, oBranchCond = 250, oSwitch = 251, oReturnValue = 254, oTypeFloat = 22 };
enum { scUniform = 2, scPrivate = 6, scFunction = 7, scStorageBuffer = 12, scPhysical = 5349, extUMin = 38, decBinding = 33, decSet = 34, DONT_UNROLL = 2, MEM_ALIGNED = 2 };

typedef struct { uint32_t *w; size_t n, cap; int bad; } vec;
static void put(vec *v, uint32_t x) {
    if (v->n == v->cap) { size_t c = v->cap ? 2 * v->cap : 1024; uint32_t *p = realloc(v->w, c * 4); if (!p) { v->bad = 1; return; } v->w = p; v->cap = c; }
    v->w[v->n++] = x;
}
static void put_n(vec *v, const uint32_t *x, size_t n) { for (size_t i = 0; i < n; i++) put(v, x[i]); }

typedef struct { uint32_t fn, n, out, ret, lo; } helper;   // a load helper: words a call reads; the Private array its words 1.. go to (0: a uvec4 is returned); the return and address types
typedef struct { uint32_t lo, hi, res[4]; int n; size_t at; } root;   // a loaded pointer: its two words, the lookup's four results, its loads, the instruction the lookup follows
typedef struct { size_t at; int h, r; } site;
typedef struct {
    const uint32_t *w; size_t nw, first_fn; uint32_t bound, next, table, tptr, c0, tword, ity, glsl, u32, u64, b, v2, v4;
    size_t *def;        // id -> word index of the instruction that makes it (0: none)
    uint32_t *fwd;      // the id of a Function variable's load -> the value it holds (0: not known); see forward
    vec decl, code;     // new declarations, and the code being written
} ctx;

static uint32_t op_at(const ctx *c, uint32_t id) { return id < c->bound && c->def[id] ? c->w[c->def[id]] & 0xffff : 0; }
static const uint32_t *in_at(const ctx *c, uint32_t id) { return c->w + c->def[id]; }
static int is_int32(const ctx *c, uint32_t t) { return op_at(c, t) == oTypeInt && in_at(c, t)[2] == 32; }
static int is_const(const ctx *c, uint32_t id, uint32_t *v) { if (op_at(c, id) != oConstant || !is_int32(c, in_at(c, id)[1])) return 0; if (v) *v = in_at(c, id)[3]; return 1; }
static int is_word(const ctx *c, uint32_t t) { return is_int32(c, t) || (op_at(c, t) == oTypeFloat && in_at(c, t)[2] == 32); }
static uint32_t strip(const ctx *c, uint32_t id) {
    for (;;) {
        uint32_t op = op_at(c, id);
        if (op == oBitcast || op == oCopyObject) id = in_at(c, id)[3]; else if (op == oLoad && c->fwd[id]) id = c->fwd[id]; else return id;
    }
}
static uint32_t sc_of(const ctx *c, uint32_t ptr) {   // the storage class of the variable a pointer leads into
    while (op_at(c, ptr) == oAccessChain) ptr = in_at(c, ptr)[3];
    return op_at(c, ptr) == oVariable ? in_at(c, ptr)[3] : op_at(c, ptr) == oConvertUToPtr ? scPhysical : ~0u;
}
static int raw_ptr(const ctx *c, uint32_t p) {   // the pointer made from the address, or the first member of a block there
    if (op_at(c, p) == oAccessChain) {
        const uint32_t *x = in_at(c, p); uint32_t v; for (uint32_t k = 4; k < x[0] >> 16; k++) if (!is_const(c, x[k], &v) || v) return 0;
        p = x[3];
    }
    return op_at(c, p) == oConvertUToPtr;
}

// A type (its id in word 1) or a 32-bit constant (type, id, value) with these operands: the module's own, or a new one
static uint32_t find_decl(const uint32_t *w, size_t a, size_t e, uint32_t op, const uint32_t *o, uint32_t n, int constant) {
    for (size_t i = a; i < e; i += w[i] >> 16) {
        if ((w[i] & 0xffff) != op || w[i] >> 16 != n + 2) continue;
        if (constant ? w[i + 1] == o[0] && w[i + 3] == o[1] : !memcmp(w + i + 2, o, n * 4)) return w[i + (constant ? 2 : 1)];
    }
    return 0;
}
static uint32_t decl(ctx *c, uint32_t op, const uint32_t *o, uint32_t n) {
    int k = op == oConstant;
    uint32_t id = find_decl(c->w, 5, c->first_fn, op, o, n, k); if (!id) id = find_decl(c->decl.w, 0, c->decl.n, op, o, n, k); if (id) return id;
    id = c->next++; put(&c->decl, (n + 2) << 16 | op);
    if (k) { put(&c->decl, o[0]); put(&c->decl, id); put(&c->decl, o[1]); } else { put(&c->decl, id); put_n(&c->decl, o, n); }
    return id;
}
#define TYPE(op, ...) decl(c, op, (const uint32_t[]){__VA_ARGS__}, sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
static uint32_t cu(ctx *c, uint32_t v) { return decl(c, oConstant, (const uint32_t[]){c->u32, v}, 2); }
static uint32_t ci(ctx *c, uint32_t v) { return decl(c, oConstant, (const uint32_t[]){c->ity, v}, 2); }

static void emit(ctx *c, uint32_t op, const uint32_t *o, uint32_t n) { put(&c->code, (n + 1) << 16 | op); put_n(&c->code, o, n); }
#define E(op, ...) emit(c, op, (const uint32_t[]){__VA_ARGS__}, sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
static uint32_t value(ctx *c, uint32_t op, uint32_t ty, const uint32_t *o, uint32_t n) { uint32_t r = c->next++; put(&c->code, (n + 3) << 16 | op); put(&c->code, ty); put(&c->code, r); put_n(&c->code, o, n); return r; }
#define V(op, ty, ...) value(c, op, ty, (const uint32_t[]){__VA_ARGS__}, sizeof((const uint32_t[]){__VA_ARGS__}) / 4)
static uint32_t cast(ctx *c, uint32_t v, uint32_t from, uint32_t to) { return from == to ? v : V(oBitcast, to, v); }

static uint32_t table_word(ctx *c, uint32_t entry, uint32_t k) {   // word k of the table's entry (an index of the table's own integer type)
    uint32_t m = V(oIMul, c->ity, entry, ci(c, 8)), at = V(oIAdd, c->ity, m, ci(c, k)), p = V(oAccessChain, c->tptr, c->table, c->c0, at);
    return cast(c, V(oLoad, c->tword, p), c->tword, c->u32);
}
static uint32_t less64(ctx *c, uint32_t ah, uint32_t al, uint32_t bh, uint32_t bl, int eq) {
    uint32_t hi = V(oULess, c->b, ah, bh), same = V(oIEqual, c->b, ah, bh), lo = V(eq ? oULessEq : oULess, c->b, al, bl), both = V(oLogicalAnd, c->b, same, lo);
    return V(oLogicalOr, c->b, hi, both);
}
// The lookup: (low, high) of a pointer -> (the device address of its pool's start: low, high; the low word of the pool's start; the pool's size, ~0 from 4 GiB on), found by the 2 MiB
// chunk's hint, else by the search, as the helper does (vka_gmem.h, vk_android_spv.py loop_pool_search). In no pool: the sink and 16 bytes
static uint32_t lookup_fn(ctx *c) {
    uint32_t fty = TYPE(oTypeFunction, c->v4, c->u32, c->u32), fn = c->next++, lo = c->next++, hi = c->next++, L0 = c->next++, LS = c->next++, LH = c->next++, LB = c->next++, LC = c->next++, LX = c->next++, LM = c->next++;
    uint32_t x0 = c->next++, s0 = c->next++, x1 = c->next++, s1 = c->next++;
    E(oFunction, c->v4, fn, 0, fty); E(oParameter, c->u32, lo); E(oParameter, c->u32, hi); E(oLabel, L0);
    uint32_t up = V(oShl, c->u32, hi, cu(c, 11)), dn = V(oShr, c->u32, lo, cu(c, 21)), chunk = V(oOr, c->u32, up, dn), slot = V(oAnd, c->u32, chunk, cu(c, 8191));
    uint32_t hint = table_word(c, cast(c, slot, c->u32, c->ity), 6), he = V(oAnd, c->u32, hint, cu(c, 8191)), tag = V(oShr, c->u32, hint, cu(c, 13));
    uint32_t a = V(oINotEqual, c->b, he, cu(c, 0)), b = V(oIEqual, c->b, tag, chunk), d = V(oULess, c->b, hi, cu(c, 256)), ab = V(oLogicalAnd, c->b, a, b), ok = V(oLogicalAnd, c->b, ab, d);
    uint32_t hei = cast(c, he, c->u32, c->ity), e3 = table_word(c, hei, 3), e2 = table_word(c, hei, 2), in = less64(c, hi, lo, e3, e2, 0); ok = V(oLogicalAnd, c->b, ok, in);
    E(oSelectionMerge, LM, 0); E(oBranchCond, ok, LM, LS);
    E(oLabel, LS); E(oBranch, LH);
    E(oLabel, LH); E(oPhi, c->ity, x0, ci(c, 0), LS, x1, LC); E(oPhi, c->ity, s0, ci(c, 4096), LS, s1, LC); E(oLoopMerge, LX, LC, DONT_UNROLL); E(oBranch, LB);
    E(oLabel, LB); uint32_t nx = V(oIAdd, c->ity, x0, s0), n1 = table_word(c, nx, 1), n0 = table_word(c, nx, 0), le = less64(c, n1, n0, hi, lo, 1);
    E(oSelect, c->ity, x1, le, nx, x0); E(oShr, c->ity, s1, s0, ci(c, 1)); uint32_t more = V(oINotEqual, c->b, s1, ci(c, 0)); E(oBranch, LC);
    E(oLabel, LC); E(oBranchCond, more, LH, LX);
    E(oLabel, LX); E(oBranch, LM);
    E(oLabel, LM); uint32_t idx = V(oPhi, c->ity, hei, L0, x1, LX), t[6]; for (uint32_t k = 0; k < 6; k++) t[k] = table_word(c, idx, k);
    uint32_t from = less64(c, t[1], t[0], hi, lo, 1), to = less64(c, hi, lo, t[3], t[2], 0), found = V(oLogicalAnd, c->b, from, to), one = cu(c, 1), zero = cu(c, 0);
    uint32_t bl = V(oIAdd, c->u32, t[0], t[4]), cy = V(oULess, c->b, bl, t[0]), cw = V(oSelect, c->u32, cy, one, zero), bh = V(oIAdd, c->u32, t[1], t[5]); bh = V(oIAdd, c->u32, bh, cw);
    uint32_t sl = V(oISub, c->u32, t[2], t[0]), br = V(oULess, c->b, t[2], t[0]), bw = V(oSelect, c->u32, br, one, zero), sh = V(oISub, c->u32, t[3], t[1]); sh = V(oISub, c->u32, sh, bw);
    uint32_t small = V(oIEqual, c->b, sh, zero), size = V(oSelect, c->u32, small, sl, cu(c, ~0u)), k0 = table_word(c, ci(c, 0), 6), k1 = table_word(c, ci(c, 0), 7);
    uint32_t r0 = V(oSelect, c->u32, found, bl, k0), r1 = V(oSelect, c->u32, found, bh, k1), r2 = V(oSelect, c->u32, found, t[0], lo), r3 = V(oSelect, c->u32, found, size, cu(c, 16));
    E(oReturnValue, V(oConstruct, c->v4, r0, r1, r2, r3)); put(&c->code, 1u << 16 | oFunctionEnd);
    return fn;
}

// The function of words [a, e) as a raw load helper of the table: two 32-bit integer parameters (the address: low, high), reads through physical pointers only, nothing written but
// Function and Private variables, nothing called. Two forms: the translator's (one word returned; a 128-bit load's words 1 to 3 in a Private array) and cache_raw_loads'
// (vk_android_build.py: a run of 1 to 4 words returned as a uvec4, the rest constant 0)
static int read_helper(ctx *c, size_t a, size_t e, helper *h) {
    const uint32_t *w = c->w; uint32_t np = 0, pt[2] = {0}, load = 0, nload = 0, ret = w[a + 1], chain = 0, construct = 0, arr = 0, seen = 0; int phys = 0;
    for (size_t i = a; i < e; i += w[i] >> 16) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16;
        if (op == oParameter) { if (np < 2) pt[np] = w[i + 1]; np++; }
        else if (op == oCall || op == oCopyMemory || (op >= 227 && op <= 242)) return 0;
        else if (op == oStore) {
            uint32_t s = sc_of(c, w[i + 1]); if (s != scPrivate && s != scFunction) return 0;
            uint32_t p = w[i + 1], k, v;
            if (s == scPrivate && op_at(c, p) == oAccessChain && op_at(c, in_at(c, in_at(c, in_at(c, p)[3])[1])[3]) == oTypeArray) {   // word k + 1 of the load, or 0
                if (len != 3 || in_at(c, p)[0] >> 16 != 5 || !is_const(c, in_at(c, p)[4], &k) || k > 2 || (arr && arr != in_at(c, p)[3])) return 0;
                arr = in_at(c, p)[3]; uint32_t x = strip(c, w[i + 2]);
                if (is_const(c, x, &v)) { if (v) return 0; }
                else if (op_at(c, x) != oExtract || in_at(c, x)[4] != k + 1 || op_at(c, in_at(c, x)[3]) != oLoad) return 0;
                else seen |= 1u << k;
            }
        }
        else if (op == oConvertUToPtr) phys++;
        else if (op == oLoad && raw_ptr(c, w[i + 3])) { load = i; nload++; }
        else if (op == oAccessChain && w[i + 3] < c->bound && w[i + 3] == c->table) { if (len != 6) return 0; if (!chain) { chain = 1; c->tptr = w[i + 1]; c->c0 = w[i + 4]; } }
        else if (op == oConstruct && w[i + 1] == ret && len == 7 && !construct) construct = i;
    }
    if (np != 2 || !is_int32(c, pt[0]) || !is_int32(c, pt[1]) || pt[0] != pt[1] || !phys || !nload || !chain) return 0;
    *h = (helper){.fn = w[a + 2], .ret = ret, .lo = pt[0]};
    if (is_int32(c, ret)) {
        if (nload != 1) return 0;
        uint32_t lt = w[load + 1];
        if (is_int32(c, lt)) { h->n = 1; return !arr; }
        if (op_at(c, lt) != oTypeVector || in_at(c, lt)[3] != 4 || !is_int32(c, in_at(c, lt)[2]) || !arr || seen != 7) return 0;
        h->n = 4; h->out = arr;
        for (size_t i = a; i < e; i += w[i] >> 16) if ((w[i] & 0xffff) == oReturnValue) {
            uint32_t x = strip(c, w[i + 1]), v;
            if (!(is_const(c, x, &v) && !v) && !(op_at(c, x) == oExtract && in_at(c, x)[3] == w[load + 2] && in_at(c, x)[4] == 0)) return 0;
        }
        return 1;
    }
    if (op_at(c, ret) != oTypeVector || in_at(c, ret)[3] != 4 || !is_int32(c, in_at(c, ret)[2]) || !construct || arr) return 0;
    for (uint32_t k = 0; k < 4; k++) {   // the first block's reads, then zeros
        uint32_t x = strip(c, w[construct + 3 + k]), v;
        if (op_at(c, x) == oLoad && raw_ptr(c, in_at(c, x)[3])) { if (h->n != k) return 0; h->n++; }
        else if (!is_const(c, x, &v) || v) return 0;
    }
    return h->n > 0;
}

// The one term of a sum that is neither a constant, a product or shift, nor the carry of an addition: the word of the loaded pointer. 0: none, or more than one
static int pointer_term(const ctx *c, uint32_t id, int depth, uint32_t *term) {
    id = strip(c, id);
    uint32_t op = op_at(c, id); const uint32_t *x = c->def[id] ? in_at(c, id) : NULL;
    if (op == oIAdd && depth < 8) return pointer_term(c, x[3], depth + 1, term) && pointer_term(c, x[4], depth + 1, term);
    if (op == oConstant || op == oIMul || op == oShl) return 1;
    if (op == oSelect && is_const(c, strip(c, x[4]), NULL) && is_const(c, strip(c, x[5]), NULL)) return 1;
    if (op == oExtract && op_at(c, strip(c, x[3])) == oUMulExt) return 1;
    if (!op || *term) return 0;
    *term = id; return 1;
}

static int is_literal(uint32_t op, uint32_t k) {   // word k of an instruction is a number, not an id (it may look like a variable's: FindUMsb is 75)
    if (op == oExtInst) return k == 4;
    if (op == oExtract) return k >= 4;
    if (op == 79 /* VectorShuffle */ || op == 82 /* CompositeInsert */) return k >= 5;
    return (op == oSwitch && k >= 3 && k & 1) || (op >= 349 && op <= 364 /* the subgroup operations with a group operation */ && k == 4) || op == oLoopMerge || op == oSelectionMerge;
}
// The loads in the function of words [a, e) that give what one store put there: of a Function variable only loaded and stored whole, stored once, the store on every way from the
// function's start to the load (its block dominates the load's, or it stands before it in the same block). Such a value may stand in the load's place. 0: out of memory
static int forward(ctx *c, size_t a, size_t e) {
    enum { MAXB = 4096 };
    const uint32_t *w = c->w; uint32_t nb = 0, cur = 0; int ok = 0;
    for (size_t i = a; i < e; i += w[i] >> 16) nb += (w[i] & 0xffff) == oLabel;
    if (!nb || nb > MAXB) return 1;
    uint32_t nw = (nb + 31) / 32, *blk = calloc(c->bound, sizeof *blk), *nst = calloc(c->bound, sizeof *nst), *sb = calloc(c->bound, sizeof *sb), *dom = malloc((size_t)nb * nw * 4), *in = malloc((size_t)nw * 4), *edge = NULL;   // block + 1 of a label; stores of a variable (~0: used in another way); the store's block
    size_t *sp = calloc(c->bound, sizeof *sp), ne = 0;   // the store; the ways from block to block, two words each
    for (size_t i = a; i < e; i += w[i] >> 16) { uint32_t op = w[i] & 0xffff; ne += op == oBranch ? 1 : op == oBranchCond ? 2 : op == oSwitch ? (w[i] >> 16) / 2 : 0; }
    edge = malloc(ne * 8 + 8);
    if (!blk || !nst || !sb || !dom || !in || !sp || !edge) goto done;
    ok = 1; ne = 0;
    for (size_t i = a; i < e; i += w[i] >> 16) if ((w[i] & 0xffff) == oLabel) blk[w[i + 1]] = ++cur;
    cur = 0;
    for (size_t i = a; i < e; i += w[i] >> 16) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16, first = op == oBranch ? 1 : 2; if (op == oLabel) cur++;
        if (op != oBranch && op != oBranchCond && op != oSwitch) continue;
        for (uint32_t k = first; k < (op == oSwitch ? len : first * 2); k += op == oSwitch ? 2 : 1) { edge[2 * ne] = cur - 1; edge[2 * ne++ + 1] = w[i + k] < c->bound ? blk[w[i + k]] - 1 : ~0u; }
    }
    cur = 0;
    for (size_t i = a; i < e; i += w[i] >> 16) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16; if (op == oLabel) cur++;
        for (uint32_t k = 1; k < len; k++) {
            uint32_t v = w[i + k]; if (op_at(c, v) != oVariable || in_at(c, v)[3] != scFunction || (op == oVariable && k >= 2) || is_literal(op, k)) continue;
            if (op == oStore && k == 1 && len == 3 && in_at(c, v)[0] >> 16 == 4) { if (nst[v] != ~0u) nst[v]++; sb[v] = cur; sp[v] = i; }
            else if (!(op == oLoad && k == 3 && len == 4)) nst[v] = ~0u;
        }
    }
    // Which blocks are on every way to a block: all at first, then what its predecessors have in common, until nothing changes
    memset(dom, 0xff, (size_t)nb * nw * 4); memset(dom, 0, (size_t)nw * 4); dom[0] = 1;
    for (int again = 1; again;) {
        again = 0;
        for (uint32_t b = 1; b < nb; b++) {
            memset(in, 0xff, (size_t)nw * 4);
            for (size_t j = 0; j < ne; j++) if (edge[2 * j + 1] == b) for (uint32_t k = 0; k < nw; k++) in[k] &= dom[(size_t)edge[2 * j] * nw + k];
            in[b / 32] |= 1u << b % 32;
            if (memcmp(in, dom + (size_t)b * nw, (size_t)nw * 4)) { memcpy(dom + (size_t)b * nw, in, (size_t)nw * 4); again = 1; }
        }
    }
    cur = 0;
    for (size_t i = a; i < e; i += w[i] >> 16) {
        if ((w[i] & 0xffff) == oLabel) cur++;
        uint32_t v = (w[i] & 0xffff) == oLoad ? w[i + 3] : 0; if (!v || op_at(c, v) != oVariable || nst[v] != 1) continue;
        if (sb[v] == cur ? sp[v] < i : dom[(size_t)(cur - 1) * nw + (sb[v] - 1) / 32] >> (sb[v] - 1) % 32 & 1) c->fwd[w[i + 2]] = w[sp[v] + 2];
    }
done:
    free(blk); free(nst); free(sb); free(dom); free(in); free(sp); free(edge);
    return ok;
}

uint32_t *vka_spv_gmem_root(const uint32_t *w, size_t nw, uint32_t set, uint32_t binding, int min_calls, size_t *out_nw, int *calls, int *roots, char *err, size_t errn) {
    enum { MAXH = 16, MAXR = 64, MAXS = 4096 };
    ctx cc = {.w = w, .nw = nw}, *c = &cc; helper h[MAXH]; root *r = NULL; site *s = NULL; vec o = {0}, fn = {0}; int nh = 0, nr = 0, ns = 0, used = 0; uint32_t entry = 0; uint8_t *deco = NULL;
    err[0] = 0; *calls = *roots = 0; *out_nw = 0;
#define FAIL(...) do { snprintf(err, errn, __VA_ARGS__); goto done; } while (0)
    if (nw < 5 || w[0] != 0x07230203 || !w[3] || w[3] > 1u << 24) FAIL("not SPIR-V");
    c->bound = c->next = w[3]; c->def = calloc(c->bound, sizeof *c->def); c->fwd = calloc(c->bound, sizeof *c->fwd); deco = calloc(c->bound, 1); r = calloc(MAXR, sizeof *r); s = malloc(MAXS * sizeof *s);
    if (!c->def || !c->fwd || !deco || !r || !s) FAIL("out of memory");
    for (size_t i = 5; i < nw;) {
        uint32_t op = w[i] & 0xffff, len = w[i] >> 16; if (!len || i + len > nw) FAIL("a malformed instruction");
        if (op == oFunction && !c->first_fn) c->first_fn = i;
        if (op == oEntryPoint && len > 3) { if (entry) FAIL("two entry points"); entry = w[i + 2]; }
        if (op == oDecorate && len == 4 && w[i + 1] < c->bound) { if (w[i + 2] == decSet && w[i + 3] == set) deco[w[i + 1]] |= 1; if (w[i + 2] == decBinding && w[i + 3] == binding) deco[w[i + 1]] |= 2; }
        uint32_t id = 0;
        if (op == oExtInstImport || (op >= 19 && op <= 39) || op == oLabel) id = w[i + 1];
        else if (len >= 3 && op != oStore && op != oCopyMemory && op != oDecorate && op != oEntryPoint && op != oBranchCond && op != oLoopMerge && op != oSelectionMerge && op > 40 && !(op >= 71 && op <= 76) && op != 99 &&
                 op != 224 && op != 225 && op != 228 && op != 251 && op != 332) id = w[i + 2];   // [type, result]; the ones without a result left out (names and the like are under 40)
        if (op == oExtInst) id = w[i + 2];
        if (id && id < c->bound && !c->def[id]) c->def[id] = i;
        if (op == oExtInstImport && len >= 5 && !memcmp(w + i + 2, "GLSL.std.450", 12)) c->glsl = id;
        i += len;
    }
    if (!c->first_fn || !entry) goto done;
    for (uint32_t id = 0; id < c->bound; id++) if (deco[id] == 3 && op_at(c, id) == oVariable) c->table = id;
    if (!c->table) goto done;
    for (size_t i = c->first_fn, a = 0; i < nw; i += w[i] >> 16) {
        if ((w[i] & 0xffff) == oFunction) a = i;
        if ((w[i] & 0xffff) != oFunctionEnd) continue;
        if (w[a + 2] != entry && nh < MAXH && read_helper(c, a, i, &h[nh])) nh++;
    }
    if (!nh) goto done;
    { uint32_t sc = in_at(c, c->tptr)[2]; c->tword = in_at(c, c->tptr)[3]; if ((sc != scUniform && sc != scStorageBuffer) || !is_int32(c, c->tword) || !is_const(c, c->c0, NULL)) goto done; c->ity = in_at(c, c->c0)[1]; }
    for (size_t i = c->first_fn, a = 0; i < nw; i += w[i] >> 16) {   // (after the helpers are known: a helper is read as it stands)
        if ((w[i] & 0xffff) == oFunction) { a = i; for (int k = 0; k < nh; k++) if (h[k].fn == w[i + 2]) a = 0; }
        if ((w[i] & 0xffff) == oFunctionEnd && a && !forward(c, a, i)) FAIL("out of memory");
    }
    for (size_t i = c->first_fn; i < nw; i += w[i] >> 16) {
        if ((w[i] & 0xffff) != oCall) continue;
        int k = 0; while (k < nh && h[k].fn != w[i + 3]) k++;
        uint32_t lo = 0, hi = 0; if (k == nh || w[i] >> 16 != 6 || !pointer_term(c, w[i + 4], 0, &lo) || !pointer_term(c, w[i + 5], 0, &hi) || !lo || !hi) continue;
        int j = 0; while (j < nr && (r[j].lo != lo || r[j].hi != hi)) j++;
        if (j == nr) { if (nr == MAXR) continue; r[nr++] = (root){.lo = lo, .hi = hi, .at = c->def[lo] > c->def[hi] ? c->def[lo] : c->def[hi]}; }
        if (ns == MAXS) FAIL("more than %d loads", MAXS);
        s[ns++] = (site){i, k, j}; r[j].n++;
    }
    // A pointer with one load gains nothing and keeps its helper call; the lookups of the others follow the pointer's own load (not a function's parameter: nothing may follow it there)
    for (int j = 0; j < nr; j++) {
        if (r[j].n < 2 || r[j].at < c->first_fn || (w[r[j].at] & 0xffff) == oParameter || !is_word(c, w[c->def[r[j].lo] + 1]) || !is_word(c, w[c->def[r[j].hi] + 1])) r[j].n = 0;
        else { used += r[j].n; ++*roots; }
    }
    if (used < min_calls) { *roots = 0; goto done; }
    c->b = decl(c, oTypeBool, NULL, 0); c->u32 = TYPE(oTypeInt, 32, 0); c->u64 = TYPE(oTypeInt, 64, 0); c->v2 = TYPE(oTypeVector, c->u32, 2); c->v4 = TYPE(oTypeVector, c->u32, 4);
    if (!c->glsl) FAIL("no GLSL.std.450 import");
    uint32_t look = lookup_fn(c); fn = c->code; c->code = (vec){0};
    // the functions: a lookup after each pointer, the loads in their calls' places
    vec body = {0}; int k = 0;
    for (size_t i = c->first_fn; i < nw && !body.bad; i += w[i] >> 16) {
        c->code.n = 0;
        while (k < ns && s[k].at < i) k++;
        if (k < ns && s[k].at == i && r[s[k].r].n) {
            const helper *q = &h[s[k].h]; const uint32_t *R = r[s[k].r].res; uint32_t res = w[i + 2], x[4];
            uint32_t off = V(oISub, c->u32, cast(c, w[i + 4], q->lo, c->u32), R[2]), lim = V(oISub, c->u32, R[3], cu(c, 4 * q->n)); off = V(oExtInst, c->u32, c->glsl, extUMin, off, lim);
            uint32_t al = V(oIAdd, c->u32, R[0], off), cy = V(oULess, c->b, al, off), cw = V(oSelect, c->u32, cy, cu(c, 1), cu(c, 0)), ah = V(oIAdd, c->u32, R[1], cw);
            uint32_t ty = q->n == 1 ? c->u32 : TYPE(oTypeVector, c->u32, q->n), pt = TYPE(oTypePointer, scPhysical, ty), pair = V(oConstruct, c->v2, al, ah), ad = V(oBitcast, c->u64, pair), p = V(oConvertUToPtr, pt, ad);
            uint32_t got = V(oLoad, ty, p, MEM_ALIGNED, 4);
            for (uint32_t j = 0; j < 4; j++) x[j] = j >= q->n ? cu(c, 0) : q->n == 1 ? got : V(oExtract, c->u32, got, j);
            if (q->out) for (uint32_t j = 1; j < 4; j++) { uint32_t pp = TYPE(oTypePointer, scPrivate, c->u32), e = V(oAccessChain, pp, q->out, ci(c, j - 1)); E(oStore, e, x[j]); }
            if (is_int32(c, q->ret)) E(q->ret == c->u32 ? oCopyObject : oBitcast, q->ret, res, x[0]); else E(oConstruct, q->ret, res, x[0], x[1], x[2], x[3]);
            put_n(&body, c->code.w, c->code.n); c->code.n = 0; ++*calls;
        } else put_n(&body, w + i, w[i] >> 16);
        for (int j = 0; j < nr; j++) if (r[j].n && r[j].at == i) {
            if ((w[i] & 0xffff) == oPhi) { size_t p = i + (w[i] >> 16); if ((w[p] & 0xffff) == oPhi) { r[j].at = p; continue; } }   // past the block's other phis (this pointer is met again there)
            uint32_t lo = cast(c, r[j].lo, w[c->def[r[j].lo] + 1], c->u32), hi = cast(c, r[j].hi, w[c->def[r[j].hi] + 1], c->u32), v = V(oCall, c->v4, look, lo, hi);
            for (uint32_t e = 0; e < 4; e++) r[j].res[e] = V(oExtract, c->u32, v, e);
        }
        put_n(&body, c->code.w, c->code.n);
    }
    put_n(&o, w, c->first_fn); put_n(&o, c->decl.w, c->decl.n); put_n(&o, body.w, body.n); put_n(&o, fn.w, fn.n);
    int bad = o.bad || body.bad || fn.bad || c->code.bad || c->decl.bad; free(body.w);
    if (bad) { free(o.w); o.w = NULL; FAIL("out of memory"); }
    o.w[3] = c->next; *out_nw = o.n;
done:
    free(c->def); free(c->fwd); free(deco); free(r); free(s); free(c->decl.w); free(c->code.w); free(fn.w);
    return o.w;
#undef FAIL
}
