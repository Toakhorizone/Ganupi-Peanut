// Whether the replay looks ahead for mesh draws, and how large the next arena is (dm/gfx/vk_android/vka_memu_ahead.h)
#include <stdio.h>
#include "../../gfx/vk_android/vka_memu_ahead.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

enum { M = 1 << 18, NA = 6, START = 16 * M };   // M: words in a MiB

// vka_memu.c's arenas without Vulkan (arena_fit): each submission holds its arena for `flight` more, and its ask is read once it is done. ask(s): what submission s asks for;
// mem(s): the largest arena there is memory for at submission s (NULL: any)
typedef struct { uint32_t words, asked, asks; int busy, read; } sarena;
typedef struct { sarena a[NA]; vka_memu_room m; int over, grew, cut, freed, fails; uint32_t least; uint64_t total, total_most; } sim;
static void sim_run(sim *S, int from, int n, int flight, uint32_t lim, uint32_t (*ask)(int), uint32_t (*mem)(int)) {
    for (int s = from; s < from + n; s++) {
        int k = -1;
        for (int i = 0; i < NA; i++) if (S->a[i].busy && --S->a[i].busy == 0) S->a[i].read = 0;
        for (int i = 0; i < NA; i++) if (S->a[i].words && !S->a[i].busy && !S->a[i].read) { S->a[i].read = 1; S->a[i].asked = S->a[i].asks; vka_memu_room_ask(&S->m, S->a[i].words, S->a[i].asked, lim); }
        for (int i = 0; i < NA && k < 0; i++) if (S->a[i].words && !S->a[i].busy) k = i;
        for (int i = 0; i < NA && k < 0; i++) if (!S->a[i].words) k = i;
        CHECK(k >= 0, "an arena for submission %d", s); if (k < 0) return;
        sarena *a = &S->a[k]; uint32_t had = a->words, want = vka_memu_room_want(&S->m, had, a->asked, START, vka_memu_room_lim(&S->m, lim)), got = had; int fails = 0;
        if (want != had) {
            for (uint32_t w = want; w; w = vka_memu_room_less(w, had, START)) { if (!mem || w <= mem(s)) { got = w; break; } fails++; }
            if (got > had) { if (had) S->grew++; } else if (got < had) S->cut++;
            CHECK(got >= had || want < had, "never smaller than it was for want of memory (submission %d: %u -> %u MiB)", s, had / M, got / M);
            vka_memu_room_got(&S->m, had, got);
            if (fails) { S->fails += fails; vka_memu_room_short(&S->m, got ? got : START); }
            a->words = got; a->asked = 0;
        }
        for (int i = 0; i < NA; i++) if (i != k && S->a[i].words && !S->a[i].busy && vka_memu_room_want(&S->m, S->a[i].words, 0, START, UINT32_MAX) < S->a[i].words) {
            vka_memu_room_got(&S->m, S->a[i].words, 0); S->a[i].words = 0; S->a[i].asked = 0; S->freed++; break; }
        if (got) { a->busy = flight; a->asks = ask(s); if (a->asks > got) S->over++; }
        S->total = 0; for (int i = 0; i < NA; i++) S->total += S->a[i].words;
        if (S->total > S->total_most) S->total_most = S->total;
        S->least = UINT32_MAX; for (int i = 0; i < NA; i++) if (S->a[i].words && S->a[i].words < S->least) S->least = S->a[i].words;
    }
}
static uint32_t ask_quiet(int s) { return (8 + s % 5) * M; }                                        // 8 to 12 MiB
static uint32_t ask_doors(int s) { return s / 900 % 2 ? 41 * M : 10 * M; }                          // Ocarina of Time: in a room and outside, in turn
static uint32_t ask_once(int s) { return s == 1000 ? 103 * M : ask_quiet(s); }                      // one heavy submission
static uint32_t ask_views(int s) { return s % 1500 < 20 ? 103 * M : ask_quiet(s); }                 // a heavy view that comes back again and again
static uint32_t ask_climb(int s) { return s < 6000 ? 8 * M + (uint32_t)(s / 60) * M : 108 * M; }    // 1 MiB more a second
static uint32_t ask_noise(int s) { return (uint32_t)(36 + s * 7919 % 13) * M; }                     // 36 to 48 MiB, never the same
static uint32_t ask_wrong(int s) { return s % 400 == 399 ? 770 * M : ask_quiet(s); }                // a wrong count now and then
static uint32_t ask_70(int s) { (void)s; return 70 * M; }
static uint32_t mem_blip(int s) { return s >= 40 && s < 60 ? 0 : UINT32_MAX; }                      // no memory at all for 20 submissions
static uint32_t mem_64(int s) { (void)s; return 64 * M; }

int main(void) {
    CHECK(!vka_memu_look_ahead(1, 0, 0), "no mesh draw recorded yet: no look-ahead");
    CHECK(vka_memu_look_ahead(1, 1, 0), "a mesh draw recorded: look ahead");
    CHECK(vka_memu_look_ahead(1, 0, 1), "DM_VK_MESH_SCAN_ALWAYS=1: look ahead anyway");
    CHECK(!vka_memu_look_ahead(0, 1, 1) && !vka_memu_look_ahead(0, 0, 0), "mesh draws through compute off: never");

    // The size one arena gets
    vka_memu_room m = {0};
    CHECK(vka_memu_room_want(&m, 0, 0, START, 256 * M) == 16 * M, "nothing asked for yet: the start size");
    vka_memu_room_ask(&m, 16 * M, 10 * M, 256 * M);
    CHECK(vka_memu_room_want(&m, 16 * M, 10 * M, START, 256 * M) == 16 * M, "room enough: as it is");
    vka_memu_room_ask(&m, 16 * M, 14 * M, 256 * M);
    CHECK(vka_memu_room_want(&m, 16 * M, 14 * M, START, 256 * M) == 32 * M, "nearly full: larger before it overflows");
    vka_memu_room_ask(&m, 32 * M, 36 * M, 256 * M);
    CHECK(vka_memu_room_want(&m, 32 * M, 36 * M, START, 256 * M) == 48 * M && vka_memu_room_most(&m) == 36 * M, "overflowed: larger, with room");
    CHECK(vka_memu_room_want(&m, 32 * M, 3 * M, START, 256 * M) == 48 * M && vka_memu_room_want(&m, 0, 0, START, 256 * M) == 48 * M, "the other arenas take the most asked for, a new one as well");
    vka_memu_room_ask(&m, 48 * M, 41 * M, 256 * M);
    CHECK(vka_memu_room_want(&m, 48 * M, 41 * M, START, 256 * M) == 64 * M, "41 MiB, the most seen in Ocarina of Time: 64 has the room");
    vka_memu_room_ask(&m, 64 * M, 700 * M, 256 * M);
    CHECK(vka_memu_room_want(&m, 64 * M, 700 * M, START, 256 * M) == 256 * M && vka_memu_room_most(&m) == 41 * M, "past the limit: this one to the limit, the others not");
    CHECK(vka_memu_room_want(&m, 64 * M, 0, START, 256 * M) == 64 * M, "so the next stays");
    CHECK(vka_memu_room_want(&m, 256 * M, 700 * M, START, 256 * M) == 256 * M, "at the limit: no larger");
    CHECK(vka_memu_room_want(&m, 64 * M, 60 * M, START, 32 * M) == 64 * M, "a limit lowered while playing: not smaller at once");
    CHECK(vka_memu_room_want(&m, 0, 0, START, 8 * M) == 8 * M, "a limit under the start size");
    CHECK(vka_memu_room_want(&m, 64 * M, 100 * M, START, 100 * M) == 100 * M, "a limit that is no whole step");
    m = (vka_memu_room){0}; vka_memu_room_ask(&m, 64 * M, 103 * M, 256 * M);
    CHECK(vka_memu_room_want(&m, 64 * M, 103 * M, START, 256 * M) == 144 * M, "103 MiB asked for: 144, not twice 128");

    // The sizes tried when there is no memory: halfway down to the size it has, which stays, or to the start size
    CHECK(vka_memu_room_less(256 * M, 64 * M, START) == 160 * M && vka_memu_room_less(160 * M, 64 * M, START) == 112 * M && vka_memu_room_less(112 * M, 64 * M, START) == 96 * M
          && vka_memu_room_less(96 * M, 64 * M, START) == 80 * M && vka_memu_room_less(80 * M, 64 * M, START) == 0, "from 256 to 64: 160, 112, 96, 80, then as it was");
    CHECK(vka_memu_room_less(48 * M, 0, START) == 32 * M && vka_memu_room_less(32 * M, 0, START) == 16 * M && vka_memu_room_less(16 * M, 0, START) == 0, "a new one down to the start size, then none");
    CHECK(vka_memu_room_less(64 * M, 256 * M, START) == 0 && vka_memu_room_less(8 * M, 0, START) == 0, "nothing smaller than a smaller one");
    for (uint32_t h = 0; h <= 256 * M; h += 8 * M) for (uint32_t w = 16 * M; w <= 256 * M; w += 4 * M) {
        int n = 0; for (uint32_t x = w, y; (y = vka_memu_room_less(x, h, START)); x = y, n++) CHECK(y < x && (h ? y > h : y >= START) && n < 8, "smaller each time, above what it has (%u from %u, %u)", y / M, x / M, h / M); }
    m = (vka_memu_room){0}; vka_memu_room_short(&m, 64 * M);
    CHECK(vka_memu_room_lim(&m, 256 * M) == 64 * M && vka_memu_room_lim(&m, 32 * M) == 32 * M, "after a failed allocation: no more than there was memory for");
    for (int i = 0; i < VKA_MEMU_RETRY; i++) vka_memu_room_ask(&m, 64 * M, 10 * M, 256 * M);
    CHECK(vka_memu_room_lim(&m, 256 * M) == 64 * M, "for that many submissions");
    vka_memu_room_ask(&m, 64 * M, 10 * M, 256 * M);
    CHECK(vka_memu_room_lim(&m, 256 * M) == 256 * M, "then a larger one is tried again");

    // Runs of submissions, three in flight (six at the heavy moments)
    { sim S = {0}; sim_run(&S, 0, 1000, 6, 256 * M, ask_once, NULL); CHECK(S.total == 6u * 16 * M && !S.over, "a quiet scene: six of 16 MiB (%llu)", (unsigned long long)S.total / M);
      sim_run(&S, 1000, 100, 6, 256 * M, ask_once, NULL); CHECK(S.over == 1 && S.total == 6u * 144 * M, "one submission of 103 MiB overflows, all six have room for the next (%d, %llu)", S.over, (unsigned long long)S.total / M);
      sim_run(&S, 1100, 1100, 6, 256 * M, ask_once, NULL); CHECK(S.total <= 6u * 64 * M && S.over == 1, "a thousand quiet submissions later: 64 MiB each at most (%llu)", (unsigned long long)S.total / M); }
    { sim S = {0}; sim_run(&S, 0, 1100, 6, 256 * M, ask_once, NULL); sim_run(&S, 1100, 1100, 2, 256 * M, ask_once, NULL);
      CHECK(S.total <= 6u * 64 * M && S.freed > 0, "with two in flight after it the arenas not taken any more go as well (%llu, %d freed)", (unsigned long long)S.total / M, S.freed); }
    { sim S = {0}; sim_run(&S, 0, 900, 3, 256 * M, ask_doors, NULL); int over0 = S.over; sim_run(&S, 900, 900, 3, 256 * M, ask_doors, NULL); int over1 = S.over, grew1 = S.grew;
      sim_run(&S, 1800, 90000, 3, 256 * M, ask_doors, NULL);
      CHECK(!over0 && over1 <= 4 && S.over == over1 && S.grew == grew1 && !S.cut, "in and out of a room: only the first time outside overflows, the sizes stay after it (%d, %d then %d, %d cut)", over0, over1, S.over, S.cut); }
    { sim S = {0}; sim_run(&S, 0, 90000, 3, 256 * M, ask_views, NULL);
      CHECK(S.over <= 4 * 5, "a heavy view that comes back 60 times: the arenas keep their size after a few (%d overflowed)", S.over); CHECK(S.cut + S.freed <= 6 * 4, "and are not remade each time (%d)", S.cut + S.freed); }
    { sim S = {0}; sim_run(&S, 0, 9000, 6, 256 * M, ask_climb, NULL);
      CHECK(!S.over && S.least == 144 * M, "asks that climb slowly never overflow (%d, the smallest %u MiB)", S.over, S.least / M); CHECK(S.grew <= 6 * 8, "and an arena grows at most once a step (%d times in 9000)", S.grew); }
    { sim S = {0}; sim_run(&S, 0, 100, 3, 256 * M, ask_noise, NULL); int g0 = S.grew; sim_run(&S, 100, 50000, 3, 256 * M, ask_noise, NULL);
      CHECK(S.grew == g0 && !S.cut && !S.freed, "asks that go up and down: no arena remade once they fit (%d, %d, %d)", S.grew - g0, S.cut, S.freed); }
    { sim S = {0}; sim_run(&S, 0, 90000, 3, 256 * M, ask_wrong, NULL);
      CHECK(S.total_most <= 3u * 256 * M && S.grew + S.cut + S.freed <= 40, "225 wrong counts, one every 400 submissions: an arena is not remade for each (%d, at most %llu MiB)", S.grew + S.cut + S.freed, (unsigned long long)S.total_most / M); }
    { sim S = {0}; sim_run(&S, 0, 60, 3, 256 * M, ask_70, mem_blip); int f = S.fails; CHECK(!f && S.least == 96 * M, "sizes settled before the memory went: nothing asked of it (%d)", f); }
    { sim S = {0}; sim_run(&S, 0, 40, 3, 256 * M, ask_quiet, NULL); sim_run(&S, 40, 20, 3, 256 * M, ask_70, mem_blip); int f = S.fails; uint32_t l = S.least;
      sim_run(&S, 60, 200, 3, 256 * M, ask_70, mem_blip); int f1 = S.fails; uint32_t l1 = S.least; sim_run(&S, 260, 200, 3, 256 * M, ask_70, mem_blip);
      CHECK(f > 0 && f <= 6 && l == 16 * M && f1 == f && l1 == 16 * M, "no memory for a moment: a few tries, the arenas stay, no further try for a while (%d then %d)", f, f1);
      CHECK(S.least == 96 * M && S.fails == f, "then they get their size (%u MiB, %d)", S.least / M, S.fails); }
    { sim S = {0}; sim_run(&S, 0, 3000, 3, 256 * M, ask_70, mem_64); CHECK(S.least == 64 * M && S.fails <= 12 * 6, "memory for 64 MiB only: all have that, and it is tried now and then (%u MiB, %d tries)", S.least / M, S.fails); }
    printf("t_android_memuahead: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
