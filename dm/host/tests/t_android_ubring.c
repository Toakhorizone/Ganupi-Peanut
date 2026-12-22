// GANUPI: recycled shadows of large uniform ranges (dm/gfx/vk_android/vka_ubring.h, DM_VK_UB_RING): every cell bound holds the range as it was at its draw, a cell the GPU may
// still read is never written, and only the blocks that changed are copied. No GPU: the cells are plain memory, the fences a counter
#include <stdio.h>
#include "../../gfx/vk_android/vka_ubring.h"

static int fails;
#define CHECK(x, ...) do { if (!(x)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)
static ubr U;
static uint8_t *mem;   // UBR_CELLS cells
static uint32_t rs = 12345;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static uint8_t *cell(int c) { return mem + (size_t)c * UBR_CELL; }

// Breath of the Wild's case: 16 bytes at +0x70 between two draws, 218 draws a submission, 2 submissions on the GPU at a time
static void small_updates(void) {
    ubr_init(&U); static uint8_t r[UBR_CELL]; for (int i = 0; i < UBR_CELL; i++) r[i] = (uint8_t)rnd();
    uint64_t late = 0; int most = 0;
    for (uint64_t f = 1; f <= 40; f++) {
        uint64_t done = f > 2 ? f - 2 : 0;
        ubr_key *k = ubr_get(&U, 0x1000, UBR_CELL); ubr_put(k, 0, r, UBR_CELL);   // the pass's read
        for (int i = 0; i < 218; i++) {
            uint32_t v[4] = {rnd(), rnd(), rnd(), rnd()}; memcpy(r + 0x70, v, 16); ubr_put(k, 0x70, r + 0x70, 16);
            int fill, c = ubr_cell_for(&U, k, done, &fill);
            if (c < 0) { ubr_grow(&U, 32); c = ubr_cell_for(&U, k, done, &fill); }
            CHECK(c >= 0, "no cell in frame %llu", (unsigned long long)f); if (c < 0) return;
            if (fill) { uint64_t g = ubr_fill(&U, k, c, cell(c)); if (f > 10) late += g; }
            CHECK(!memcmp(cell(c), r, UBR_CELL), "frame %llu draw %d: cell %d does not hold the range", (unsigned long long)f, i, c);
        }
        ubr_retire(&U, f); if (U.nc > most) most = U.nc;
    }
    CHECK(late == 30ull * 218 * UBR_BLK, "30 frames copied %llu bytes, one block a draw is %llu", (unsigned long long)late, 30ull * 218 * UBR_BLK);
    CHECK(most <= 3 * 218 + 32, "%d cells for 3 submissions of 218", most);
    CHECK(!ubr_quiet(&U, 39) && ubr_quiet(&U, 40), "quiet before or not after the last fence");
}
// Random ranges, updates, submissions and repeats: what each draw bound is kept and compared again when its submission is done
static void random_run(uint32_t seed) {
    rs = seed; ubr_init(&U);
    enum { NR = 11, MAXD = 4000 };   // more ranges than keys
    static uint8_t r[NR][UBR_CELL]; static struct { int c; uint64_t fence, sum, n; } d[MAXD]; int nd = 0;
    uint64_t size[NR]; for (int i = 0; i < NR; i++) { size[i] = i == 0 ? UBR_CELL : 8192 + rnd() % (UBR_CELL - 8192); for (int j = 0; j < UBR_CELL; j++) r[i][j] = (uint8_t)rnd(); }
#define SUM(p, n) ({ uint64_t h_ = 14695981039346656037ull; for (uint64_t i_ = 0; i_ < (n); i_ += 7) h_ = (h_ ^ (p)[i_]) * 1099511628211ull; h_; })
    uint64_t fence = 1, done = 0; int none = 0;
    for (int step = 0; step < 3000; step++) {
        int i = (int)(rnd() % (rnd() % 4 ? 5 : NR)); uint64_t n = size[i];
        ubr_key *had = ubr_find(&U, (uint64_t)i << 20, n), *k = ubr_get(&U, (uint64_t)i << 20, n); CHECK(k, "no key"); if (!k) return;
        uint64_t off = rnd() % n, len = 1 + rnd() % (rnd() % 8 ? 64 : 5000);
        if (rnd() % 3) for (uint64_t p = off; p < off + len && p < n; p++) r[i][p] = (uint8_t)rnd();
        if (!had) ubr_put(k, 0, r[i], n); else { ubr_put(k, off, r[i] + off, off + len > n ? n - off : len); if (off + len > n) ubr_put(k, off, r[i] + off, len > UBR_CELL - off ? UBR_CELL - off : len); }
        int fill, c = ubr_cell_for(&U, k, done, &fill);
        if (c < 0 && U.nc < 256) { ubr_grow(&U, 32); c = ubr_cell_for(&U, k, done, &fill); }
        if (c < 0) none++;
        else {
            for (int j = 0; j < nd; j++) if (fill && d[j].c == c) CHECK(d[j].fence <= done, "step %d: cell %d is written while submission %llu may read it", step, c, (unsigned long long)d[j].fence);
            if (fill) ubr_fill(&U, k, c, cell(c));
            CHECK(!memcmp(cell(c), r[i], n), "seed %u step %d: range %d: cell %d does not hold it", seed, step, i, c);
            if (nd < MAXD) { d[nd].c = c; d[nd].fence = fence; d[nd].n = n; d[nd].sum = SUM(cell(c), n); nd++; }
        }
        if (rnd() % 60 == 0) { ubr_retire(&U, fence); fence++; if (rnd() % 4) {
            uint64_t to = fence - 1 - rnd() % 3; if (to < fence && to > done) {
                for (int j = 0; j < nd;) if (d[j].fence <= to) { CHECK(d[j].sum == SUM(cell(d[j].c), d[j].n), "cell %d changed before submission %llu was done", d[j].c, (unsigned long long)d[j].fence); d[j] = d[--nd]; } else j++;
                done = to; } } }
    }
    CHECK(none < 1500, "%d of 3000 draws found no cell", none);
}
int main(void) {
    mem = malloc((size_t)UBR_CELLS * UBR_CELL); if (!mem) return 1;
    for (int i = 0; i < UBR_CELLS; i++) memset(cell(i), 0xCC, UBR_CELL);
    CHECK(!ubr_get(&U, 0x1000, 0) && !ubr_get(&U, 0x1000, UBR_CELL + 1), "a range no cell holds has a key");
    small_updates();
    for (uint32_t s = 1; s <= 12; s++) random_run(s * 7919);
    ubr_init(&U); free(mem);
    printf(fails ? "t_android_ubring: %d FAILED\n" : "t_android_ubring: ok\n", fails);
    return fails != 0;
}
