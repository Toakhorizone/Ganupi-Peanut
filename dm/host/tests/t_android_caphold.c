// Whether a frame cap holds the game below its own rate (dm/gfx/vk_android/vka_caphold.h; vka_dev.c vka_cap_holds, vka_perf.c span_pct)
#include <stdio.h>
#include "../../gfx/vk_android/vka_caphold.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int64_t per(int fps) { return fps ? 1000000000ll / fps : 0; }   // a cap's period as vka_dev.c takes it
// The periods the game kept, as vka_perf.c vka_perf_frame notes them: 60 presents in a row within 2 %
typedef struct { int64_t cand, least, now; int run; } seen;
static void present(seen *s, int64_t p, int n) {
    while (n--) {
        if (s->cand && p >= s->cand - s->cand / 50 && p <= s->cand + s->cand / 50) s->run++; else { s->cand = p; s->run = 1; }
        if (s->run >= 60) { s->now = s->cand; if (!s->least || s->cand < s->least) s->least = s->cand; }
    }
}
static int held(int cap, const seen *s) { return vka_cap_held(per(cap), s->least, s->now); }
enum { P60 = 16666666, P30 = 33333333, P20 = 50000000, P120 = 8333333 };

int main(void) {
    static const int caps[] = {20, 30, 40, 45};
    { seen s = {0}; CHECK(!held(0, &s) && !held(60, &s), "no cap, or one of 60: nothing held");
      for (int i = 0; i < 4; i++) CHECK(held(caps[i], &s), "a cap of %d in the first frames: held", caps[i]); }
    // Ocarina of Time (0400486024DEC000) with a cap of 30 the player set: its frame step asks for two vsyncs a frame from the first frame on, never for one
    { seen s = {0}; int all = 1; for (int f = 0; f < 5000; f++) { all &= held(30, &s); present(&s, P30, 1); } CHECK(all && s.least == P30, "the frame step's 30: held in every frame");
      CHECK(held(20, &s), "and at 20"); present(&s, P60, 100); CHECK(!held(60, &s) && held(30, &s), "raised to 60: not held; back at 30: held"); }
    // A 60 fps game under the limiter's caps: it keeps asking for one vsync
    { seen s = {0}; present(&s, P60, 500); CHECK(!held(0, &s) && !held(60, &s), "at its own rate: not held"); for (int i = 0; i < 4; i++) CHECK(held(caps[i], &s), "a 60 fps game capped at %d: held", caps[i]); }
    // A 30 fps game: a cap of 45 or 40 is above its rate, one of 30 is its rate, one of 20 below it
    { seen s = {0}; present(&s, P30, 60); CHECK(!held(45, &s) && !held(40, &s) && !held(60, &s) && !held(0, &s), "a 30 fps game capped at 45 or 40: its own rate"); CHECK(held(30, &s) && held(20, &s), "capped at 30 or 20: held"); }
    { seen s = {0}; present(&s, P60, 300); CHECK(held(45, &s), "its logos at 60, capped at 45: held");
      present(&s, P30, 59); CHECK(held(45, &s), "a second at 30: not yet"); present(&s, P30, 1); CHECK(!held(45, &s) && !held(40, &s), "then its own rate, whatever its logos ran at");
      present(&s, P60, 60); CHECK(held(45, &s), "a menu at 60: held again"); }
    { seen s = {0}; present(&s, P30, 300); present(&s, P60, 20); present(&s, P30, 40); CHECK(!held(45, &s), "a few presents at one vsync: no change"); }
    // A game slowed under a cap of 30 for a while is still held by it: its late frames ask for the clocks it needs
    { seen s = {0}; present(&s, P30, 300); present(&s, P20, 300); CHECK(held(30, &s), "at 20 fps under a cap of 30: held"); }
    { seen s = {0}; present(&s, P20, 300); CHECK(!held(30, &s) && held(20, &s), "a game that never went past 20: its own rate"); }
    // Presents on a 120 Hz tick (DM_PRESENT_INTERVAL=display)
    { seen s = {0}; present(&s, P120, 300); CHECK(held(60, &s) && held(30, &s) && held(45, &s) && !held(120, &s), "on a 120 Hz tick: any lower cap holds"); }
    printf("t_android_caphold: %s\n", fails ? "FAIL" : "ok");
    return fails != 0;
}
