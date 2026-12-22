// GANUPI: nvn_dirty.c prep_write, which remembers the ranges over a window of memory, against a plain walk over every range: which pages come out writable, over a random mix of
// ranges added, removed and overlapping, pages protected and writes announced, from two threads' views of the table. And release_pages, which skips writable pages eight at a time
#define _GNU_SOURCE
#include "../../gfx/nvn/nvn_dirty.c"
#include <assert.h>
void dm_fault_hook_register(int (*fn)(void *, int, void *)) { (void)fn; }
void dm_fault_explain_register(void (*fn)(void *)) { (void)fn; }
uint64_t plat_abs_time(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec; }
void plat_timebase(plat_timebase_t *t) { t->numer = t->denom = 1; }
static void (*g_prep)(void *, size_t);
void dm_guest_write_prep_register(void (*fn)(void *, size_t)) { g_prep = fn; }

enum { ARENA = 512, NR = 40, STEPS = 60000 };   // pages, ranges at once
static uint8_t *g_mem; static uint64_t g_seed = 88172645463325252ull;
static uint32_t rnd(uint32_t n) { g_seed ^= g_seed << 13; g_seed ^= g_seed >> 7; g_seed ^= g_seed << 17; return (uint32_t)(g_seed >> 33) % n; }
static uint64_t g_checked, g_released;
static struct { uint8_t *base; size_t len; } g_r[NR];

static void *prep_thread(void *a) { uintptr_t *w = a; g_prep((void *)w[0], (size_t)w[1]); return NULL; }
static void check_prep(uint8_t *p, size_t len, int other) {
    static uint8_t want[4096][ARENA + 1]; int n = atomic_load(&g_nr); uintptr_t a = (uintptr_t)p, e = a + len;
    assert(n <= 4096);
    for (int i = 0; i < n; i++) {   // what the walk over every range did
        range_t *r = rg(i); if (!live_at(i)) continue;
        for (uintptr_t k = 0; k < (r->end - r->base) >> g_shift; k++) {
            uintptr_t pg = r->base + (k << g_shift); want[i][k] = atomic_load(&r->state[k]);
            if (len && pg < e && a < pg + g_pg) { g_released += want[i][k] == PG_PROT; want[i][k] = PG_NONE; }
        }
    }
    if (other) { pthread_t t; uintptr_t w[2] = {a, len}; assert(!pthread_create(&t, NULL, prep_thread, w)); pthread_join(t, NULL); } else g_prep(p, len);
    for (int i = 0; i < n; i++) {
        range_t *r = rg(i); if (!live_at(i)) continue;
        for (uintptr_t k = 0; k < (r->end - r->base) >> g_shift; k++, g_checked++) assert(atomic_load(&r->state[k]) == want[i][k]);
    }
    if (len) { p[0] = 1; p[len - 1] = 1; p[len / 2] = 1; }   // writable in fact: no fault hook is in
}
int main(void) {
    size_t pg = (size_t)sysconf(_SC_PAGESIZE); setenv("DM_DIRTY_BLOCK_KB", "0", 1);   // by the page
    g_mem = mmap(NULL, ARENA * pg, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0); assert(g_mem != MAP_FAILED);
    for (int s = 0; s < STEPS; s++) {
        int k = (int)rnd(NR), op = (int)rnd(20);
        if (op == 0) {   // a range comes or goes; ranges may overlap by a page, as pools that are 4 KiB aligned do on 16 KiB pages
            if (g_r[k].base) { nvn_dirty_remove_range(g_r[k].base); g_r[k].base = NULL; }
            else {
                size_t at = rnd(ARENA - 1), len = 1 + rnd(rnd(4) ? 6 : 200); if (at + len > ARENA) len = ARENA - at;
                uint8_t *b = g_mem + at * pg; int dup = 0; for (int i = 0; i < NR; i++) dup |= g_r[i].base == b;
                if (!dup) { g_r[k].base = b; g_r[k].len = len * pg; nvn_dirty_add_range(b, len * pg); }
            }
        } else if (op < 8) {
            if (g_r[k].base) { size_t o = rnd((uint32_t)(g_r[k].len / pg)) * pg; nvn_dirty_protect(g_r[k].base + o, g_r[k].len - o); }
        } else if (g_prep) {
            size_t at = rnd((uint32_t)(ARENA * pg)), len = rnd(3) ? rnd(3000) : rnd((uint32_t)(300 * pg)); if (at + len > ARENA * pg) len = ARENA * pg - at;
            check_prep(g_mem + at, len, op == 19);
        }
    }
    assert(g_released > 5000);
    printf("dirty prep: %d steps, %llu page states as the walk over every range leaves them, %llu pages released\n", STEPS, (unsigned long long)g_checked, (unsigned long long)g_released);
    return 0;
}
