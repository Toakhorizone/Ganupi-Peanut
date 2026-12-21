// GANUPI: the guest block's page protections as this library set them (vka_mem.c "The protection of [lo, hi) page by page"), free of Vulkan so the unit test
// (dm/host/tests/t_android_protmap.c) can run it on threads against the real memory calls and /proc/self/maps.
// Placing and giving back a memory pool needs the protections its range has. /proc/self/maps answers only from its first line on, thousands of lines a read (8 ms on a
// TB323FU with 6,900 lines up to the end of the guest block), and the snapshot of it is stale for a range as soon as anything changed in its 256 KiB blocks: Captain
// Tsubasa 2 maps guest memory for each pool it makes, so each pool read the whole text again. But every change in the guest block is one of this library's own memory
// calls, whose range and new protection are known: they are written down here, one byte a page, and the text is read only for pages whose state is not known.
//   VKPM_NEW   never changed since the table was made: the snapshot's answer holds, whenever it was read (the table is made before the first snapshot)
//   VKPM_HAVE  | the protection bits: the last call's; VKPM_NONE unmapped
//   VKPM_UNK   changed, how is not known (a failed call, a mremap, two calls at the same time): the snapshot answers when it is newer than the change, else the text
// Two calls that overlap in time in one block finish in an order nobody sees, so both leave their pages unknown: each block counts the calls running in it (low 16 bits)
// and those begun (the rest). A call that finds another running, or that another began beside, writes VKPM_UNK; since a later call can only be alone once both ended,
// its known state is written after theirs. All of it is atomics: the dirty tracker makes its calls in the fault handler
#ifndef VKA_PROTMAP_H
#define VKA_PROTMAP_H
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

enum { VKPM_NEW = 0, VKPM_HAVE = 0x10, VKPM_NONE = 0x20, VKPM_UNK = 0x40, VKPM_PG = 12, VKPM_BLK = 18 };
typedef struct { uintptr_t lo, hi; _Atomic uint8_t *pg; _Atomic uint64_t *run; } vkpm_tab;
typedef struct { const vkpm_tab *t; uintptr_t lo, hi; uint64_t seen; int beside; } vkpm_call;

static inline vkpm_tab *vkpm_new(uintptr_t lo, uintptr_t hi) {   // NULL = no memory. The pages are the kernel's zero pages until something changes in them
    vkpm_tab *t = malloc(sizeof *t); if (!t) return NULL;
    t->lo = lo; t->hi = hi;
    t->pg = calloc(((hi - lo) >> VKPM_PG) + 1, 1); t->run = calloc(((hi - lo) >> VKPM_BLK) + 1, sizeof *t->run);
    if (!t->pg || !t->run) { free((void *)t->pg); free((void *)t->run); free(t); return NULL; }
    return t;
}
static inline void vkpm_set(const vkpm_tab *t, uintptr_t lo, uintptr_t hi, uint8_t v) {   // whole pages of [lo, hi), clipped to the table
    if (lo < t->lo) lo = t->lo;
    if (hi > t->hi) hi = t->hi;
    if (lo >= hi) return;
    for (uintptr_t i = (lo - t->lo) >> VKPM_PG, e = (hi - 1 - t->lo) >> VKPM_PG; i <= e; i++) atomic_store_explicit(&t->pg[i], v, memory_order_release);
}
// Before a memory call over [a, a + n); t may be NULL (no table yet)
static inline vkpm_call vkpm_begin(const vkpm_tab *t, uintptr_t a, size_t n) {
    vkpm_call c = {t, a, a + n, 0, 0};
    if (!t) return c;
    if (c.lo < t->lo) c.lo = t->lo;
    if (c.hi > t->hi) c.hi = t->hi;
    if (c.lo >= c.hi) { c.t = NULL; return c; }
    for (uintptr_t b = (c.lo - t->lo) >> VKPM_BLK, e = (c.hi - 1 - t->lo) >> VKPM_BLK; b <= e; b++) {
        uint64_t v = atomic_fetch_add(&t->run[b], (1ull << 16) + 1);
        if (v & 0xffff) c.beside = 1;
        c.seen += (v >> 16) + 1;
    }
    return c;
}
static inline uint64_t vkpm_begun(const vkpm_call *c) {
    uint64_t s = 0;
    for (uintptr_t b = (c->lo - c->t->lo) >> VKPM_BLK, e = (c->hi - 1 - c->t->lo) >> VKPM_BLK; b <= e; b++) s += atomic_load(&c->t->run[b]) >> 16;
    return s;
}
// After it: v = VKPM_HAVE | protection, VKPM_NONE or VKPM_UNK
static inline void vkpm_end(const vkpm_call *c, uint8_t v) {
    if (!c->t) return;
    vkpm_set(c->t, c->lo, c->hi, c->beside ? VKPM_UNK : v);
    // Another call that began meanwhile saw this one running and leaves its pages unknown, but may have written that before the line above did
    if (!c->beside && v != VKPM_UNK && vkpm_begun(c) != c->seen) vkpm_set(c->t, c->lo, c->hi, VKPM_UNK);
    for (uintptr_t b = (c->lo - c->t->lo) >> VKPM_BLK, e = (c->hi - 1 - c->t->lo) >> VKPM_BLK; b <= e; b++) atomic_fetch_sub(&c->t->run[b], 1);
}
static inline uint8_t vkpm_at(const vkpm_tab *t, uintptr_t a) { return atomic_load_explicit(&t->pg[(a - t->lo) >> VKPM_PG], memory_order_acquire); }
static inline int vkpm_busy(const vkpm_tab *t, uintptr_t a) { return (atomic_load(&t->run[(a - t->lo) >> VKPM_BLK]) & 0xffff) != 0; }   // a call runs in a's block
static inline int vkpm_prot(uint8_t s) { return s & VKPM_HAVE ? s & 7 : -1; }   // of a known page; -1 = unmapped
#endif
