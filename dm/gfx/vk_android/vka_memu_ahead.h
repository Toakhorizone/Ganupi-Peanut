// Mesh draws through compute: whether the replay looks ahead for mesh draws before a draw (vka_exec.c memu_before_draw). Before the game has recorded any mesh draw
// (hle_nvn.c nvn_mesh_recorded) none can be ahead, and the walk only stopped at the next barrier not kept, dispatch or copy: 4 % of the replay thread in Tears of the
// Kingdom, which has none. DM_VK_MESH_SCAN_ALWAYS=1 (live): look ahead anyway, as before. Plain C: dm/host/tests/t_android_memuahead.c
#ifndef VKA_MEMU_AHEAD_H
#define VKA_MEMU_AHEAD_H
#include <stdint.h>
static inline int vka_memu_look_ahead(int memu_on, int mesh_recorded, int always) { return memu_on && (mesh_recorded || always); }

// ---------- The arenas' size (vka_memu.c vka_memu_arena) ----------
// An arena that overflowed has already cost a frame some of its mesh workgroups, and every arena in flight learned that for itself: so the most any of the last submissions asked for
// counts for all of them, and an arena grows while less than a quarter of room is left, in steps of 16 MiB. The most is that of the last 300 to 600 submissions: kept for the run, one
// heavy view (103 MiB asked for) would hold all six arenas at its size for good (864 MiB). An arena larger than those submissions need by two steps or more is made smaller once none
// has changed size for as long, one arena every 30 submissions (each is an allocation on the replay thread), and never under 64 MiB: Ocarina of Time asks for up to 41 MiB, and an
// arena cut to a quiet room would overflow at its door. A size given back that a submission then asks for again quadruples how long the arenas keep theirs
enum { VKA_MEMU_STEP = 4 << 20,        // words: 16 MiB, the sizes' step
       VKA_MEMU_KEEP = 16 << 20,       // words: 64 MiB, the size an arena is not made smaller than (six of them: 384 MiB)
       VKA_MEMU_WIN = 300,             // submissions of one of the two windows the most asked for is kept over ...
       VKA_MEMU_WIN_MAX = 300 * 64,    // ... at most, after sizes given back were asked for again
       VKA_MEMU_GAP = 30,              // submissions between two arenas made smaller
       VKA_MEMU_RETRY = 300 };         // submissions after an allocation failed until a larger one is tried again
typedef struct {
    uint32_t most[2], n, win;   // the most asked for in this window and in the one before it, the submissions in this one, a window's length (0: not started)
    uint32_t still, cut;        // submissions since an arena changed size; the largest size given back that no submission has asked for since
    uint32_t top, top_n;        // the size there was memory for when an allocation failed (0: none failed lately), and the submissions since
} vka_memu_room;

// Once for each submission that is done: have, the words of its arena, asked, what it asked for; lim, the most words an arena may have. An ask past the limit does not count for the
// other arenas (it may be a wrong count, and would make every arena the largest)
static inline void vka_memu_room_ask(vka_memu_room *m, uint32_t have, uint32_t asked, uint32_t lim) {
    if (!m->win) m->win = VKA_MEMU_WIN;
    if (m->still < UINT32_MAX) m->still++;
    if (m->top && ++m->top_n > VKA_MEMU_RETRY) m->top = 0;
    if (++m->n > m->win) { m->most[1] = m->most[0]; m->most[0] = 0; m->n = 1; }
    if (asked <= lim && asked > m->most[0]) m->most[0] = asked;
    if (asked > have && (asked < lim ? asked : lim) <= m->cut) { m->cut = 0; if (m->win < VKA_MEMU_WIN_MAX) m->win *= 4; }   // (given back too soon)
}
static inline uint32_t vka_memu_room_most(const vka_memu_room *m) { return m->most[0] > m->most[1] ? m->most[0] : m->most[1]; }
static inline uint32_t vka_memu_room_lim(const vka_memu_room *m, uint32_t lim) { return m->top && m->top < lim ? m->top : lim; }   // the most words there is memory for as well
// Words an arena of have (0: a new one) should have now: as many, more (the submissions need it) or fewer (they have not for long). asked: what its own last submission asked for;
// start: a new one's at least; lim: vka_memu_room_lim's
static inline uint32_t vka_memu_room_want(const vka_memu_room *m, uint32_t have, uint32_t asked, uint32_t start, uint32_t lim) {
    uint64_t need = (uint64_t)vka_memu_room_most(m) + vka_memu_room_most(m) / 4;
    if (need < asked) need = asked;
    need = (need + VKA_MEMU_STEP - 1) / VKA_MEMU_STEP * VKA_MEMU_STEP;
    if (need < start) need = start;
    if (need > lim) need = lim;
    if (need >= have) return (uint32_t)need;
    uint32_t keep = need > VKA_MEMU_KEEP ? (uint32_t)need : VKA_MEMU_KEEP;
    return have >= keep + 2u * VKA_MEMU_STEP && m->still >= m->win ? keep : have;
}
// An arena of had words has got words now (0: freed)
static inline void vka_memu_room_got(vka_memu_room *m, uint32_t had, uint32_t got) {
    if (got > had) { if (had) m->still = 0; }
    else if (got < had) { if (had > m->cut) m->cut = had; m->still = m->win - VKA_MEMU_GAP; }
}
// There was no memory for want words: the next size to try, halfway down to the size the arena has, which it then keeps (0: no smaller one to try), or, for a new one, to start
static inline uint32_t vka_memu_room_less(uint32_t want, uint32_t had, uint32_t start) {
    uint32_t low = had ? had : start;
    if (want <= low) return 0;
    uint64_t w = ((uint64_t)low + (want - low) / 2 + VKA_MEMU_STEP - 1) / VKA_MEMU_STEP * VKA_MEMU_STEP;
    if (w >= want) w = low;
    return w == had ? 0 : (uint32_t)w;
}
// An allocation failed, and the arena has got words after all: no arena tries more than that for VKA_MEMU_RETRY submissions
static inline void vka_memu_room_short(vka_memu_room *m, uint32_t got) { m->top = got; m->top_n = 0; m->still = 0; }
#endif
