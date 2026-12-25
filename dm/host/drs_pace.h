// GANUPI: the dynamic resolution's steps (DM_DRS, probe.c drs_clamp): which rate the game's controller may store. Pure C; dm/tools/tests/test_drs_pace.py tests it.
//
// The rate is the upscaler's: 1.0 the full size, 2.0 half of it on each side; the game keeps its own list of steps and takes the next larger size for a rate between two.
// Its controller steps by its GPU time alone, a step every 0.2 s. Measured in Donkey Kong Bananza's mine (Lenovo TB323FU, Adreno 840, Turnip, 2026-12-24):
//   - judged by a frame rate averaged over the last second, the steps ran ahead of what they did: at 1080p four sizes in 0.6 s, to 45 % of the target, because the average
//     still held the slow frames from before the first. And 52 fps kept its size, since only 15 % under the cap counted as slow
//   - judged by one window, a hitch as the level opened cost a size at 720p, which holds 60 fps at the full one, and the game's budget kept the smaller one for 30 s
// So:
//   - the frame rate is measured from the last change of size on: DRS_SKIP frames left out (the change itself costs a few slow ones), then windows of DRS_WIN, a frame counted as two of the
//     cap's at most, so one long hitch is one late frame
//   - a smaller size, when the game asks for one, only after DRS_LATE s of windows in a row 5 % under the cap (at 60: 57 fps); time 25 % under it counts twice
//   - a larger size, when the game asks for one, only DRS_WAIT s after the last smaller one, twice as long each time it is taken back within DRS_BACK s
//   - a larger size, tried, when the game asks for nothing and the cap has held for DRS_TRY s; twice as long after each try that is taken back
// How long: with two windows (a second) and a wait of 1 s a player's picture changed between full and 73 % 72 times in 13 minutes (1080p, 2026-12-25), each time some rock broke: the GPU
// took 18 to 21 ms for a moment, no such burst longer than 3 s. A change is seen more than the few late frames of such a burst, so a burst keeps the size, and a smaller size stays a while
#pragma once
enum { DRS_SKIP = 8, DRS_WIN = 30, DRS_LATE = 3, DRS_WAIT = 20, DRS_WAIT_MAX = 160, DRS_TRY = 20, DRS_TRY_MAX = 160, DRS_BACK = 10 };   // frames, frames, s
typedef struct {
    float cur, fps; unsigned n; double sum, last, since, slow;   // the measurement at the rate in use
    double down, up, calm; float wait, tries; int trying;
} drs_pace_t;
static inline void drs_measure(drs_pace_t *s, float cur, int cap, double now) {
    float d = cur - s->cur;
    if (!s->n || d > 0.001f || d < -0.001f) { s->cur = cur; s->fps = -1; s->n = 0; s->slow = 0; s->since = now; }
    double dt = now - s->last, most = 2.0 / cap; s->last = now;
    if (++s->n <= DRS_SKIP) { s->sum = 0; return; }
    s->sum += dt > most ? most : dt;
    if (s->n >= DRS_SKIP + DRS_WIN) {
        s->fps = s->sum > 0 ? (float)(DRS_WIN / s->sum) : -1;
        s->slow = s->fps >= cap * 0.95f ? 0 : s->slow + s->sum * (s->fps < cap * 0.75f ? 2 : 1);
        s->n = DRS_SKIP; s->sum = 0;
    }
}
// One call a frame: the rate in use, the controller's pick, the range chosen (lo the full size's end), the frame rate aimed at, the time in seconds. The rate to store
static inline float drs_step(drs_pace_t *s, float cur, float pick, float lo, float hi, int cap, double now) {
    if (s->wait <= 0) { s->wait = DRS_WAIT; s->tries = DRS_TRY; s->calm = now; s->up = s->down = now - 1000; }
    drs_measure(s, cur, cap, now);
    float out = pick < lo ? lo : pick > hi ? hi : pick;
    if (cur < lo - 0.001f || cur > hi + 0.001f) return out;   // from outside the range: into it at once
    if (s->trying && now - s->up >= DRS_BACK) { s->trying = 0; s->tries = DRS_TRY; }   // a try that held
    if (out > cur + 0.001f) {   // smaller
        if (s->slow < DRS_LATE) out = cur;
        else {
            if (now - s->up < DRS_BACK) {
                s->wait = s->wait * 2 > DRS_WAIT_MAX ? DRS_WAIT_MAX : s->wait * 2; s->calm = now;
                if (s->trying) s->tries = s->tries * 2 > DRS_TRY_MAX ? DRS_TRY_MAX : s->tries * 2;
            }
            s->trying = 0; s->down = now; s->n = 0;
        }
    } else if (out < cur - 0.001f) {   // larger
        if (now - s->down < s->wait) out = cur; else { s->up = now; s->trying = 0; }
    } else if (cur > lo + 0.001f && s->fps >= cap * 0.985f && now - s->since >= s->tries) {   // a try
        out = cur - 0.01f < lo ? lo : cur - 0.01f; s->up = now; s->trying = 1; s->n = 0;
    }
    if (now - s->calm > DRS_WAIT_MAX && s->wait > DRS_WAIT) { s->wait = s->wait / 2 < DRS_WAIT ? DRS_WAIT : s->wait / 2; s->calm = now; }
    return out;
}
