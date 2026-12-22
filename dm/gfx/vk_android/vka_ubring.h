// GANUPI: recycled shadows of large uniform ranges (vka_draw.c ubo_desc, DM_VK_UB_RING). Pure C, no Vulkan: dm/host/tests/t_android_ubring.c tests it.
//
// A draw whose uniform buffer an inline update is deferred over binds a shadow of it (vka_ub_defer.h), and the next update gives the next draw another one, as the GPU has
// yet to read the first. When the shader indexes the buffer with a value only it knows, the shadow holds the whole range: Breath of the Wild writes 16 bytes at +0x70 of one
// 64 KiB range between two draws, 218 times a frame, and each of them copied all of it (14.3 MB a frame, 9 % of the replay thread).
//
// Here a shadow is a cell that stays the range's for good. The key keeps the range's bytes as the next draw sees them (now) and, per block, the last change that touched it;
// a cell keeps the change it was filled at. Once the GPU is done with a cell it is taken again, and only the blocks changed since are copied into it.
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { UBR_CELL = 65536, UBR_BLK = 256, UBR_NBLK = UBR_CELL / UBR_BLK, UBR_KEYS = 8, UBR_CELLS = 768 };   // (48 MiB at most)
#define UBR_OPEN UINT64_MAX   // a cell's fence while the submission that uses it is recorded

typedef struct { uint64_t ver, fence; int next; } ubr_cell;   // ver: the key's change it was filled at, 0 = nothing of the key in it
typedef struct { int head, tail; } ubr_list;                  // cells, least recently used first (-1: none)
typedef struct {
    uint64_t addr, n;            // the range (n = 0: free key)
    uint64_t ver, epoch, other, seq, used;   // changes so far; what `now` stands for (the update queue's epoch and update number, the count of other writes); last use
    ubr_list l;
    uint32_t nb; uint64_t bver[UBR_NBLK];   // the last change of each block
    uint8_t *now;
} ubr_key;
typedef struct {
    ubr_key k[UBR_KEYS]; ubr_list idle;   // idle: cells of no key
    ubr_cell c[UBR_CELLS]; int nc;        // cells that have memory
    int open[UBR_CELLS], nopen; uint64_t tick;
} ubr;

static inline void ubr_init(ubr *u) {
    u->idle = (ubr_list){-1, -1}; u->nc = u->nopen = 0; u->tick = 0;
    for (int i = 0; i < UBR_KEYS; i++) { free(u->k[i].now); u->k[i] = (ubr_key){.l = {-1, -1}}; }
}
static inline void ubr_push(ubr *u, ubr_list *l, int c) {
    u->c[c].next = -1;
    if (l->tail >= 0) u->c[l->tail].next = c; else l->head = c;
    l->tail = c;
}
static inline int ubr_pop(ubr *u, ubr_list *l) {
    int c = l->head;
    if (c >= 0) { l->head = u->c[c].next; if (l->head < 0) l->tail = -1; }
    return c;
}
// n more cells (they have memory now)
static inline void ubr_grow(ubr *u, int n) {
    for (int i = 0; i < n && u->nc < UBR_CELLS; i++) { int c = u->nc++; u->c[c] = (ubr_cell){0, 0, -1}; ubr_push(u, &u->idle, c); }
}
static inline ubr_key *ubr_find(ubr *u, uint64_t addr, uint64_t n) {
    for (int i = 0; i < UBR_KEYS; i++) if (u->k[i].n == n && u->k[i].addr == addr && n) return &u->k[i];
    return NULL;
}
// The key of a range, a new one when it has none (over the one unused for longest, whose cells go to the idle ones); NULL: a range no cell holds, or no memory
static inline ubr_key *ubr_get(ubr *u, uint64_t addr, uint64_t n) {
    if (!n || n > UBR_CELL) return NULL;
    ubr_key *k = ubr_find(u, addr, n);
    if (!k) {
        k = &u->k[0];
        for (int i = 1; i < UBR_KEYS && k->n; i++) if (!u->k[i].n || u->k[i].used < k->used) k = &u->k[i];
        if (!k->now && !(k->now = (uint8_t *)malloc(UBR_CELL))) return NULL;
        for (int c; (c = ubr_pop(u, &k->l)) >= 0;) ubr_push(u, &u->idle, c);
        k->addr = addr; k->n = n; k->ver = 0; k->nb = (uint32_t)((n + UBR_BLK - 1) / UBR_BLK);
        k->epoch = k->other = k->seq = UINT64_MAX;   // `now` stands for nothing yet: the first ubr_put gives it every block (ver 0)
    }
    k->used = ++u->tick;
    return k;
}
// The range's bytes [off, off + n) are src now: the blocks that differ are taken over, as one change. all: whatever they hold (a new key's first)
static inline void ubr_put(ubr_key *k, uint64_t off, const void *src, uint64_t n) {
    int all = !k->ver, up = 0; const uint8_t *s = (const uint8_t *)src;
    if (off >= k->n) return;
    if (n > k->n - off) n = k->n - off;
    for (uint64_t p = off, e = off + n; p < e;) {
        uint32_t b = (uint32_t)(p / UBR_BLK); uint64_t q = ((uint64_t)b + 1) * UBR_BLK; if (q > e) q = e;
        if (all || memcmp(k->now + p, s + (p - off), (size_t)(q - p))) {
            if (!up) { k->ver++; up = 1; }
            memcpy(k->now + p, s + (p - off), (size_t)(q - p)); k->bver[b] = k->ver;
        }
        p = q;
    }
}
// A cell to bind the range as it is now, UBR_OPEN from here: *fill = 1 when ubr_fill has to bring it up to date. -1: none that the GPU is done with (done: the last fence reached)
static inline int ubr_cell_for(ubr *u, ubr_key *k, uint64_t done, int *fill) {
    int c = k->l.tail;
    if (c >= 0 && u->c[c].ver == k->ver) { *fill = 0; if (u->c[c].fence != UBR_OPEN) { u->c[c].fence = UBR_OPEN; u->open[u->nopen++] = c; } return c; }   // it holds just that, in use or not: only read
    ubr_list *l = &k->l;
    if (l->head < 0 || u->c[l->head].fence > done) {
        l = &u->idle;
        if (l->head < 0 || u->c[l->head].fence > done) return -1;
    }
    c = ubr_pop(u, l); if (l == &u->idle) u->c[c].ver = 0;   // (another key's, or none's)
    ubr_push(u, &k->l, c); u->c[c].fence = UBR_OPEN; u->open[u->nopen++] = c; *fill = 1;
    return c;
}
// Cell c, at dst, brought to the range as it is now; returns the bytes copied
static inline uint64_t ubr_fill(ubr *u, ubr_key *k, int c, void *dst) {
    uint64_t v = u->c[c].ver, got = 0; uint8_t *d = (uint8_t *)dst;
    for (uint32_t b = 0; b < k->nb;) {
        if (k->bver[b] <= v) { b++; continue; }
        uint32_t e = b + 1; while (e < k->nb && k->bver[e] > v) e++;
        uint64_t p = (uint64_t)b * UBR_BLK, q = (uint64_t)e * UBR_BLK; if (q > k->n) q = k->n;
        memcpy(d + p, k->now + p, (size_t)(q - p)); got += q - p; b = e;
    }
    u->c[c].ver = k->ver;
    return got;
}
// The cells taken since the last call belong to the submission of this fence
static inline void ubr_retire(ubr *u, uint64_t fence) {
    for (int i = 0; i < u->nopen; i++) u->c[u->open[i]].fence = fence;
    u->nopen = 0;
}
// Is every cell done with? (Then their memory may go.)
static inline int ubr_quiet(const ubr *u, uint64_t done) {
    for (int i = 0; i < u->nc; i++) if (u->c[i].fence > done) return 0;
    return 1;
}
